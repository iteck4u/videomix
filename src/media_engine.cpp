#include "media_engine.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QThread>
#include <QTimer>

#include <cmath>
#include <cstring>
#include <thread>

#include <vlc/vlc.h>

#ifndef HAITU_VLC_PLUGIN_PATH
#define HAITU_VLC_PLUGIN_PATH ""
#endif

namespace {
QByteArray resolvePluginPath()
{
    const QString beside = QCoreApplication::applicationDirPath() + "/plugins";
    if (QFileInfo::exists(beside))
        return QDir::toNativeSeparators(beside).toUtf8();
    const QString dev = QString::fromUtf8(HAITU_VLC_PLUGIN_PATH);
    if (!dev.isEmpty() && QFileInfo::exists(dev))
        return QDir::toNativeSeparators(dev).toUtf8();
    return QByteArray();
}
} // namespace

struct MediaEngine::VideoSink
{
    MediaEngine *eng = nullptr;
    std::atomic<bool> live{true}; // chỉ đổi thành false khi đang giữ eng->m_frameMutex
    bool lockedEng = false;       // cbLock vừa khoá mutex của engine (thread video)
    unsigned w = 0, h = 0;
    QImage dummy;                 // nơi player đã bị bỏ ghi khung vào
};

libvlc_instance_t *MediaEngine::sharedInstance(QString *errorOut)
{
    static libvlc_instance_t *s_vlc = nullptr;
    static QString s_error;
    static bool s_tried = false;

    if (!s_tried) {
        s_tried = true;
        const QByteArray pluginPath = resolvePluginPath();
        if (pluginPath.isEmpty()) {
            s_error = QStringLiteral("Không tìm thấy thư mục plugins của VLC — libVLC sẽ không phát được media.");
        } else {
            qputenv("VLC_PLUGIN_PATH", pluginPath);
            const char *args[] = {"--no-video-title-show", "--no-osd", "--quiet", "--no-snapshot-preview"};
            s_vlc = libvlc_new(int(sizeof(args) / sizeof(args[0])), args);
            if (!s_vlc)
                s_error = QStringLiteral("libvlc_new() thất bại — thiếu thư viện libVLC (libvlc/libvlccore) hoặc plugins hỏng.");
        }
    }
    if (errorOut)
        *errorOut = s_error;
    return s_vlc;
}

MediaEngine::MediaEngine(QObject *parent, libvlc_instance_t *sharedVlc)
    : QObject(parent)
{
    if (sharedVlc) {
        m_vlc = sharedVlc;
    } else {
        QString err;
        m_vlc = sharedInstance(&err);
        if (!m_vlc) {
            fail(err.isEmpty() ? QStringLiteral("Không khởi tạo được libVLC.") : err);
            return;
        }
    }

    m_player = createPlayer();
    if (!m_player) {
        fail(QStringLiteral("libvlc_media_player_new() thất bại."));
        return;
    }

    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(120);
    connect(m_pollTimer, &QTimer::timeout, this, &MediaEngine::poll);
}

MediaEngine::~MediaEngine()
{
    teardownAudioTap();
    if (m_player && m_isCapture) {
        // Nguồn capture: đừng để đóng app bị treo vì dshow.
        retirePlayerAsync();
    }
    if (m_player) {
        libvlc_media_player_stop(m_player);
        libvlc_media_player_release(m_player);
    }
    delete m_sink;
    if (m_vlc && m_ownsVlc)
        libvlc_release(m_vlc);
}

// ------------------------------------------------------------- callbacks -----

unsigned MediaEngine::cbSetup(void **opaque, char *chroma, unsigned *width, unsigned *height,
                              unsigned *pitches, unsigned *lines)
{
    auto *sink = static_cast<VideoSink *>(*opaque);
    std::memcpy(chroma, "RV32", 4);
    sink->w = *width;
    sink->h = *height;
    pitches[0] = *width * 4;
    lines[0] = *height;

    MediaEngine *self = sink->eng;
    QMutexLocker lk(&self->m_frameMutex);
    if (!sink->live.load())
        return 1;
    self->m_vw = *width;
    self->m_vh = *height;
    self->m_frame0 = QImage(int(*width), int(*height), QImage::Format_RGB32);
    self->m_frame1 = QImage(int(*width), int(*height), QImage::Format_RGB32);
    self->m_frame0.fill(Qt::black);
    self->m_frame1.fill(Qt::black);
    self->m_bufWrite = &self->m_frame0;
    self->m_bufRead = &self->m_frame1;
    return 1;
}

void MediaEngine::cbCleanup(void *opaque)
{
    auto *sink = static_cast<VideoSink *>(opaque);
    if (!sink->live.load())
        return;
    MediaEngine *self = sink->eng;
    QMutexLocker lk(&self->m_frameMutex);
    if (sink->live.load())
        self->m_vw = self->m_vh = 0;
}

void *MediaEngine::cbLock(void *opaque, void **planes)
{
    auto *sink = static_cast<VideoSink *>(opaque);
    sink->lockedEng = false;
    if (sink->live.load()) {
        MediaEngine *self = sink->eng;
        self->m_frameMutex.lock();
        if (sink->live.load()) {
            sink->lockedEng = true;
            planes[0] = self->m_bufWrite->bits();
            return nullptr;
        }
        self->m_frameMutex.unlock();
    }
    // Player đã bị bỏ: ghi vào buffer giả cho tới khi nó dừng hẳn.
    if (sink->dummy.width() != int(sink->w) || sink->dummy.height() != int(sink->h))
        sink->dummy = QImage(int(qMax<unsigned>(1u, sink->w)), int(qMax<unsigned>(1u, sink->h)), QImage::Format_RGB32);
    planes[0] = sink->dummy.bits();
    return nullptr;
}

void MediaEngine::cbUnlock(void *opaque, void * /*picture*/, void *const * /*planes*/)
{
    auto *sink = static_cast<VideoSink *>(opaque);
    if (!sink->lockedEng)
        return;
    sink->lockedEng = false;
    MediaEngine *self = sink->eng;
    std::swap(self->m_bufRead, self->m_bufWrite);
    self->m_haveFrame = true;
    self->m_frameMutex.unlock();
}

void MediaEngine::cbDisplay(void *opaque, void * /*picture*/)
{
    auto *sink = static_cast<VideoSink *>(opaque);
    if (sink->live.load())
        QMetaObject::invokeMethod(sink->eng, "frameReady", Qt::QueuedConnection);
}

libvlc_media_player_t *MediaEngine::createPlayer()
{
    libvlc_media_player_t *mp = libvlc_media_player_new(m_vlc);
    if (!mp)
        return nullptr;
    m_sink = new VideoSink;
    m_sink->eng = this;
    libvlc_video_set_format_callbacks(mp, cbSetup, cbCleanup);
    libvlc_video_set_callbacks(mp, cbLock, cbUnlock, cbDisplay, m_sink);
    if (m_outDevSet)
        libvlc_audio_output_device_set(mp, nullptr, m_outDevId.isEmpty() ? nullptr : m_outDevId.constData());
    libvlc_audio_set_volume(mp, m_volPct);
    return mp;
}

void MediaEngine::retirePlayerAsync()
{
    if (!m_player)
        return;
    libvlc_media_player_t *old = m_player;
    VideoSink *oldSink = m_sink;
    {
        // Sau khối này callback của player cũ không chạm vào khung của engine nữa.
        QMutexLocker lk(&m_frameMutex);
        if (oldSink)
            oldSink->live.store(false);
        m_vw = m_vh = 0;
        m_haveFrame = false;
    }
    m_player = nullptr;
    m_sink = nullptr;

    std::thread([old, oldSink] {
        libvlc_media_player_stop(old);
        libvlc_media_player_release(old); // sau release không còn callback nào nữa
        delete oldSink;
    }).detach();

    m_player = createPlayer();
    if (!m_player)
        fail(QStringLiteral("libvlc_media_player_new() thất bại khi tạo lại player."));
}

qint64 MediaEngine::probeDurationMs(const QString &filePath, int timeoutMs)
{
    libvlc_instance_t *vlc = sharedInstance();
    if (!vlc)
        return -1;
    libvlc_media_t *m = libvlc_media_new_path(vlc, QDir::toNativeSeparators(filePath).toUtf8().constData());
    if (!m)
        return -1;
    qint64 d = -1;
    if (libvlc_media_parse_with_options(m, libvlc_media_parse_local, timeoutMs) == 0) {
        QElapsedTimer t;
        t.start();
        // 0 = chưa xong; 1 skipped, 2 failed, 3 timeout, 4 done
        while (libvlc_media_get_parsed_status(m) == 0 && t.elapsed() < timeoutMs + 500)
            QThread::msleep(20);
        d = qint64(libvlc_media_get_duration(m));
    }
    libvlc_media_release(m);
    return d > 0 ? d : -1;
}

qint64 MediaEngine::probeDurationMs(const QString &filePath, int timeoutMs)
{
    libvlc_instance_t *vlc = sharedInstance();
    if (!vlc)
        return -1;
    libvlc_media_t *m = libvlc_media_new_path(vlc, QDir::toNativeSeparators(filePath).toUtf8().constData());
    if (!m)
        return -1;
    qint64 d = -1;
    if (libvlc_media_parse_with_options(m, libvlc_media_parse_local, timeoutMs) == 0) {
        QElapsedTimer t;
        t.start();
        // 0 = chưa xong; 1 skipped, 2 failed, 3 timeout, 4 done
        while (libvlc_media_get_parsed_status(m) == 0 && t.elapsed() < timeoutMs + 500)
            QThread::msleep(20);
        d = qint64(libvlc_media_get_duration(m));
    }
    libvlc_media_release(m);
    return d > 0 ? d : -1;
}

void MediaEngine::open(const QString &filePath) { open(filePath, -1); }

void MediaEngine::open(const QString &filePath, qint64 startMs)
{
    if (m_player && m_isCapture) {
        // Đang giữ thiết bị dshow: thay media trên player đó cũng phải stop dshow
        // (có thể treo) -> bỏ player cũ ở thread nền, mở trên player mới.
        retirePlayerAsync();
        m_isCapture = false;
    }
    if (!m_player) {
        fail(QStringLiteral("Media engine chưa khởi tạo được, không thể mở file."));
        return;
    }
    const QFileInfo fi(filePath);
    if (!fi.exists()) {
        fail(QStringLiteral("Không tìm thấy file: %1").arg(filePath));
        return;
    }

    libvlc_media_t *media =
        libvlc_media_new_path(m_vlc, QDir::toNativeSeparators(fi.absoluteFilePath()).toUtf8().constData());
    if (!media) {
        fail(QStringLiteral("libvlc_media_new_path() thất bại cho: %1").arg(filePath));
        return;
    }
    // libVLC mặc định TỰ kết thúc ảnh tĩnh sau 10s (--image-duration=10) rồi báo
    // Ended — cue ảnh vì vậy bị coi như "hết" và tự next/loop/stop sau đúng 10s dù
    // không ai đặt vậy. Ép vô hạn ở đây (option này bị bỏ qua với media không phải
    // ảnh nên áp dụng chung, khỏi phải biết cue.type ở lớp này).
    libvlc_media_add_option(media, ":image-duration=-1");
    // Bắt đầu THẲNG ở in-point (không phát vài khung đầu rồi mới nhảy).
    if (startMs > 0)
        libvlc_media_add_option(
            media, QStringLiteral(":start-time=%1").arg(startMs / 1000.0, 0, 'f', 3).toUtf8().constData());
    if (m_audioOnly)
        libvlc_media_add_option(media, ":no-video");
    if (m_noAudio) {
        libvlc_media_add_option(media, ":no-audio");
        libvlc_media_add_option(media, ":no-spu");
    }
    libvlc_media_player_set_media(m_player, media);
    libvlc_media_release(media);
    m_currentPath = fi.absoluteFilePath();

    m_isCapture = false;
    m_capNoFrameTicks = 0;
    m_endEmitted = false;
    m_haveFrame = false;
    m_volReapplied = false;
    m_pendingStartMs = -1; // đã dùng :start-time ở trên
    if (libvlc_media_player_play(m_player) != 0) {
        fail(QStringLiteral("Không phát được: %1 (codec không hỗ trợ hoặc file hỏng).").arg(fi.fileName()));
        return;
    }
    m_pollTimer->start();
}

void MediaEngine::cbAudioPlay(void *opaque, const void *samples, unsigned count, int64_t /*pts*/)
{
    auto *self = static_cast<MediaEngine *>(opaque);
    const auto *s = static_cast<const qint16 *>(samples);
    const int n = int(count) * 2; // luôn yêu cầu stereo cho player phân tích
    // peak nhanh trên buffer (không cần RMS chính xác cho 1 thanh mức).
    // Mẫu chỉ dùng để đo — KHÔNG copy đi đâu, KHÔNG phát ra loa.
    int mx = 0;
    for (int i = 0; i < n; ++i) {
        const int a = s[i] < 0 ? -s[i] : s[i];
        if (a > mx)
            mx = a;
    }
    self->m_audioPeak.store(float(mx) / 32768.0f, std::memory_order_relaxed);
}

void MediaEngine::teardownAudioTap()
{
    m_audible = false;
    if (m_meterMp) {
        libvlc_media_player_stop(m_meterMp);
        libvlc_audio_set_callbacks(m_meterMp, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        libvlc_media_player_set_media(m_meterMp, nullptr);
        libvlc_media_player_release(m_meterMp);
        m_meterMp = nullptr;
    }
    m_previewMode = false;
    m_audioPeak.store(0.0f, std::memory_order_relaxed);
}

void MediaEngine::openPreview(const QString &filePath, qint64 startMs)
{
    if (m_player && m_isCapture) {
        // Đang giữ thiết bị dshow: thay media trên player đó cũng phải stop dshow
        // (có thể treo) -> bỏ player cũ ở thread nền, mở trên player mới.
        retirePlayerAsync();
        m_isCapture = false;
    }
    if (!m_player) {
        fail(QStringLiteral("Media engine chưa khởi tạo được."));
        return;
    }
    const QFileInfo fi(filePath);
    if (!fi.exists()) {
        fail(QStringLiteral("Không tìm thấy file: %1").arg(filePath));
        return;
    }

    teardownAudioTap();
    m_previewMode = true;
    m_audible = false;

    const QByteArray nativePath = QDir::toNativeSeparators(fi.absoluteFilePath()).toUtf8();

    // --- Player CHÍNH: phát bình thường (video callback + audio ra loa như mọi
    // engine khác). Bắt đầu ở âm lượng 0; nút 🔊 gọi setPreviewAudible() để chỉnh
    // volume NGAY TRÊN player đang chạy — không bao giờ đóng/mở lại player. ---
    libvlc_media_t *media = libvlc_media_new_path(m_vlc, nativePath.constData());
    if (!media) {
        fail(QStringLiteral("libvlc_media_new_path() thất bại cho: %1").arg(filePath));
        return;
    }
    libvlc_media_add_option(media, ":image-duration=-1"); // xem cùng lý do ở open()
    if (m_audioOnly)
        libvlc_media_add_option(media, ":no-video");
    libvlc_media_player_set_media(m_player, media);
    libvlc_media_release(media);
    m_currentPath = fi.absoluteFilePath();

    m_isCapture = false;
    m_endEmitted = false;
    m_haveFrame = false;
    m_volReapplied = true; // volume preview do poll()/setPreviewAudible() quản, không đụng m_volPct
    m_pendingStartMs = startMs;
    if (libvlc_media_player_play(m_player) != 0) {
        fail(QStringLiteral("Không phát được xem trước: %1").arg(fi.fileName()));
        return;
    }
    libvlc_audio_set_volume(m_player, 0); // MUTE mặc định
    m_pollTimer->start();

    // --- Player PHÂN TÍCH ẩn: :no-video, audio đi qua callback nên KHÔNG ra loa.
    // Chỉ để nuôi thanh mức âm thanh. Hỏng thì bỏ qua, KHÔNG làm hỏng xem trước. ---
    m_meterMp = libvlc_media_player_new(m_vlc);
    if (m_meterMp) {
        libvlc_media_t *mm = libvlc_media_new_path(m_vlc, nativePath.constData());
        if (mm) {
            libvlc_media_add_option(mm, ":no-video");
            libvlc_media_player_set_media(m_meterMp, mm);
            libvlc_media_release(mm);
            libvlc_audio_set_format(m_meterMp, "S16N", 44100, 2);
            libvlc_audio_set_callbacks(m_meterMp, &MediaEngine::cbAudioPlay, nullptr, nullptr, nullptr,
                                       nullptr, this);
            if (libvlc_media_player_play(m_meterMp) == 0) {
                if (startMs > 0)
                    libvlc_media_player_set_time(m_meterMp, libvlc_time_t(startMs));
            } else {
                libvlc_media_player_release(m_meterMp);
                m_meterMp = nullptr;
            }
        } else {
            libvlc_media_player_release(m_meterMp);
            m_meterMp = nullptr;
        }
    }
}

void MediaEngine::setPreviewAudible(bool on)
{
    // Chỉ chỉnh âm lượng trên player ĐANG CHẠY — không đụng vòng đời player, nên
    // thao tác này KHÔNG BAO GIỜ phát errorOccurred / làm đơ hình xem trước.
    m_audible = on;
    if (m_player)
        libvlc_audio_set_volume(m_player, on ? m_previewVolPct : 0);
}

void MediaEngine::openCapture(const QString &videoDev, const QString &audioDev)
{
    if (m_player && m_isCapture) {
        // Đang giữ thiết bị dshow: thay media trên player đó cũng phải stop dshow
        // (có thể treo) -> bỏ player cũ ở thread nền, mở trên player mới.
        retirePlayerAsync();
        m_isCapture = false;
    }
    if (!m_player) {
        fail(QStringLiteral("Media engine chưa khởi tạo được, không thể mở thiết bị."));
        return;
    }
    if (videoDev.isEmpty()) {
        fail(QStringLiteral("Chưa chọn thiết bị thu hình."));
        return;
    }

    // MRL "dshow://" + option chọn thiết bị. Giá trị option nhận nguyên chuỗi
    // sau dấu '=' (kể cả khoảng trắng) nên KHÔNG cần escape tên thiết bị.
    libvlc_media_t *media = libvlc_media_new_location(m_vlc, "dshow://");
    if (!media) {
        fail(QStringLiteral("libvlc_media_new_location() thất bại cho dshow://."));
        return;
    }
    libvlc_media_add_option(media, (":dshow-vdev=" + videoDev.toUtf8()).constData());
    libvlc_media_add_option(
        media, (":dshow-adev=" + (audioDev.isEmpty() ? QByteArray("none") : audioDev.toUtf8())).constData());
    libvlc_media_add_option(media, ":live-caching=120"); // độ trễ thấp cho nguồn sống
    libvlc_media_player_set_media(m_player, media);
    libvlc_media_release(media);

    m_currentPath = QStringLiteral("dshow:// %1").arg(videoDev);
    m_isCapture = true;
    m_capNoFrameTicks = 0;
    m_endEmitted = false;
    m_haveFrame = false;
    m_volReapplied = false;
    m_pendingStartMs = -1;

    if (libvlc_media_player_play(m_player) != 0) {
        m_isCapture = false;
        fail(QStringLiteral("Không mở được thiết bị capture \"%1\" — có thể đang bị ứng dụng khác chiếm, "
                            "vừa bị rút ra, hoặc sai tên do đổi driver.")
                 .arg(videoDev));
        return;
    }
    m_pollTimer->start();
}

void MediaEngine::play()
{
    if (m_player)
        libvlc_media_player_play(m_player);
}

void MediaEngine::pause()
{
    if (m_player)
        libvlc_media_player_set_pause(m_player, 1);
}

void MediaEngine::togglePause()
{
    if (m_player)
        libvlc_media_player_pause(m_player);
}

void MediaEngine::stop()
{
    if (m_player && m_isCapture) {
        // dshow (nhất là thiết bị ảo như NDI Webcam) có thể treo trong stop -> dừng
        // ở thread nền và dùng player mới, giao diện không bị "Not Responding".
        retirePlayerAsync();
    } else if (m_player) {
        libvlc_media_player_stop(m_player);
        if (m_previewMode) {
            // Nhả media hẳn: thiết bị dshow là exclusive; còn khung xem trước thì
            // để engine riêng KHÔNG giữ demuxer/decoder chạy ngầm sau khi đóng ✕.
            libvlc_media_player_set_media(m_player, nullptr);
        }
    }
    m_isCapture = false;
    m_capNoFrameTicks = 0;
    if (m_previewMode)
        teardownAudioTap();
    if (m_pollTimer)
        m_pollTimer->stop();
    m_haveFrame = false;
    if (m_lastPlaying) {
        m_lastPlaying = false;
        emit playingChanged(false);
    }
    emit positionChanged(0, 0);
}

void MediaEngine::setVolume(int percent)
{
    m_volPct = qBound(0, percent, 200);
    if (m_player)
        libvlc_audio_set_volume(m_player, m_volPct);
}

void MediaEngine::seek(qint64 ms)
{
    if (!m_player)
        return;
    // BUG 2 (Lặp cue video chỉ chạy 1 lần rồi đứng im) — 2 phần:
    // (1) Nếu player đã ở state Ended (đua với VideoStage::onLivePosition()
    // cố seek về đầu để lặp trước khi libVLC tự báo Ended), CHỈ
    // libvlc_media_player_set_time() KHÔNG tự "hồi sinh" input thread đã
    // dừng — phải gọi play() lại thì mới thực sự phát tiếp (đã kiểm chứng
    // thật: thiếu play() khiến player đứng yên ở Ended dù time() đã đổi).
    const bool wasEnded = libvlc_media_player_get_state(m_player) == libvlc_Ended;
    libvlc_media_player_set_time(m_player, libvlc_time_t(qMax<qint64>(0, ms)));
    if (wasEnded)
        libvlc_media_player_play(m_player);
    // (2) poll() dừng HẲN m_pollTimer ngay khi bắt gặp Ended lần đầu — nếu
    // không khởi động lại, app KHÔNG BAO GIỜ poll lại player này nữa, mất
    // hẳn positionChanged/endReached về sau dù (1) đã làm nó phát tiếp thật.
    // seek() luôn ngụ ý "vẫn cần tiếp tục theo dõi" -> đảm bảo poll tiếp tục.
    m_endEmitted = false;
    if (m_pollTimer && !m_pollTimer->isActive())
        m_pollTimer->start();
}

QList<QPair<QByteArray, QString>> MediaEngine::outputDevices() const
{
    QList<QPair<QByteArray, QString>> list;
    if (!m_player)
        return list;
    libvlc_audio_output_device_t *head = libvlc_audio_output_device_enum(m_player);
    for (libvlc_audio_output_device_t *d = head; d; d = d->p_next)
        list.append({QByteArray(d->psz_device ? d->psz_device : ""),
                     QString::fromUtf8(d->psz_description ? d->psz_description : d->psz_device)});
    if (head)
        libvlc_audio_output_device_list_release(head);
    return list;
}

void MediaEngine::setOutputDevice(const QByteArray &vlcDeviceId)
{
    m_outDevId = vlcDeviceId;
    m_outDevSet = true;
    if (m_player)
        libvlc_audio_output_device_set(m_player, nullptr,
                                       vlcDeviceId.isEmpty() ? nullptr : vlcDeviceId.constData());
}

qint64 MediaEngine::time() const
{
    return m_player ? qint64(libvlc_media_player_get_time(m_player)) : 0;
}

qint64 MediaEngine::length() const
{
    return m_player ? qint64(libvlc_media_player_get_length(m_player)) : 0;
}

bool MediaEngine::isPlaying() const
{
    return m_player && libvlc_media_player_is_playing(m_player);
}

double MediaEngine::fps() const
{
    return m_player ? double(libvlc_media_player_get_fps(m_player)) : 0.0;
}

void MediaEngine::poll()
{
    if (!m_player)
        return;

    const bool playing = libvlc_media_player_is_playing(m_player);
    if (playing != m_lastPlaying) {
        m_lastPlaying = playing;
        emit playingChanged(playing);
    }

    if (m_pendingStartMs >= 0 && libvlc_media_player_is_seekable(m_player)) {
        libvlc_media_player_set_time(m_player, libvlc_time_t(m_pendingStartMs));
        m_pendingStartMs = -1;
    }

    // libVLC hay reset âm lượng về mặc định khi nạp media mới -> áp lại 1 lần khi đã phát.
    if (!m_volReapplied && playing) {
        libvlc_audio_set_volume(m_player, m_volPct);
        m_volReapplied = true;
    }

    emit positionChanged(time(), length());

    if (m_previewMode) {
        // Ép âm lượng theo trạng thái mute mỗi nhịp (libVLC hay reset volume khi
        // nạp/seek media) — bảo đảm 🔇/🔊 luôn đúng, không cần mở lại player.
        libvlc_audio_set_volume(m_player, m_audible ? m_previewVolPct : 0);

        // đọc peak tức thời rồi để nó tự rơi khi im tiếng / tạm dừng
        const float p = m_audioPeak.load(std::memory_order_relaxed);
        emit audioLevel(p);
        m_audioPeak.store(p * 0.55f, std::memory_order_relaxed);

        // giữ player phân tích bám theo player chính (chỉ để đo mức — lệch thì kéo về)
        if (m_meterMp) {
            const qint64 d = qint64(libvlc_media_player_get_time(m_meterMp))
                             - qint64(libvlc_media_player_get_time(m_player));
            if (d < -1200 || d > 1200) {
                const qint64 t = qMax<qint64>(0, qint64(libvlc_media_player_get_time(m_player)));
                libvlc_media_player_set_time(m_meterMp, libvlc_time_t(t));
            }
        }
    }

    const libvlc_state_t st = libvlc_media_player_get_state(m_player);

    // Nguồn capture: nếu ~6s vẫn chưa có khung hình nào và không phải state Error
    // -> coi như hỏng (rút dây / sai định dạng) và báo lỗi rõ, đừng để màn đen im lặng.
    if (m_isCapture && !m_endEmitted && st != libvlc_Error) {
        if (!m_haveFrame && ++m_capNoFrameTicks > 50) {
            m_endEmitted = true;
            m_pollTimer->stop();
            retirePlayerAsync(); // KHÔNG stop dshow trên thread giao diện (NDI Webcam treo ở đây)
            m_isCapture = false;
            fail(QStringLiteral("Thiết bị capture không trả về hình sau 6 giây — kiểm tra dây/đầu vào, "
                                "hoặc thiết bị đang bị ứng dụng khác chiếm."));
            emit endReached();
            return;
        }
        if (m_haveFrame)
            m_capNoFrameTicks = 0;
    }

    if ((st == libvlc_Ended || st == libvlc_Error) && !m_endEmitted) {
        m_endEmitted = true;
        m_pollTimer->stop();
        if (st == libvlc_Error)
            fail(QStringLiteral("libVLC báo lỗi khi phát (trạng thái Error)."));
        emit endReached();
    }
}

void MediaEngine::fail(const QString &message)
{
    m_lastError = message;
    emit errorOccurred(message);
}
