#include "audio_engine.h"

#include "media_engine.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMediaDevices>
#include <QStandardPaths>
#include <QTimer>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <avrt.h>
#endif

#include <cstring>

#include <vlc/vlc.h>

AudioEngine::AudioEngine(QObject *parent) : QObject(parent)
{
    m_main = new MediaEngine(this);
    m_main->setAudioOnly(true);
    connect(m_main, &MediaEngine::positionChanged, this, &AudioEngine::positionChanged);
    connect(m_main, &MediaEngine::playingChanged, this, &AudioEngine::playingChanged);
    connect(m_main, &MediaEngine::endReached, this, &AudioEngine::endReached);
    connect(m_main, &MediaEngine::errorOccurred, this, &AudioEngine::errorOccurred);

    // VLC chỉ GIẢI MÃ: mọi mẫu đi qua callback (module amem), KHÔNG tự ra loa nữa.
    // amem của VLC 3 chỉ nhận "S16N"; tần số + số kênh do cbSetup quyết (= của card).
    if (libvlc_media_player_t *mp = m_main->player()) {
        libvlc_audio_set_callbacks(mp, &AudioEngine::cbPlay, &AudioEngine::cbPause, &AudioEngine::cbResume,
                                   &AudioEngine::cbFlush, &AudioEngine::cbDrain, this);
        // Có callback âm lượng thì VLC KHÔNG tự nhân âm lượng nữa -> app giữ toàn quyền.
        libvlc_audio_set_volume_callback(mp, &AudioEngine::cbVolume);
        libvlc_audio_set_format_callbacks(mp, &AudioEngine::cbSetup, nullptr);
    }

    // Thread ra loa riêng, ưu tiên cao: UI bận (video nặng, YouTube) không làm rè tiếng.
    m_outThread.setObjectName(QStringLiteral("HTE audio out"));
    m_outThread.start(QThread::TimeCriticalPriority);
    m_out = new AudioOutput(&m_bridge);
    m_out->moveToThread(&m_outThread);
#ifdef Q_OS_WIN
    // Đăng ký luồng ra loa với bộ lập lịch âm thanh của Windows (MMCSS "Pro Audio"):
    // máy bận / yếu vẫn được chạy đúng nhịp như các app nhạc chuyên dụng.
    QMetaObject::invokeMethod(m_out, []() {
        DWORD idx = 0;
        if (HANDLE h = AvSetMmThreadCharacteristicsW(L"Pro Audio", &idx))
            AvSetMmThreadPriority(h, AVRT_PRIORITY_HIGH);
    }, Qt::QueuedConnection);
#endif
    connect(m_out, &AudioOutput::deviceFailed, this, &AudioEngine::onDeviceFailed, Qt::QueuedConnection);

    m_devices = new QMediaDevices(this);
    connect(m_devices, &QMediaDevices::audioOutputsChanged, this, &AudioEngine::onOutputsChanged);
    // KHÔNG mở card lúc khởi động: chỉ mở khi trang Âm thanh được dùng (warmUp()/open()).
    // Ai chỉ dùng trang Video thì phần âm thanh 0.8 không chạy gì cả.

    m_rampClock.start();
    m_fadeTimer = new QTimer(this);
    m_fadeTimer->setInterval(30); // gain được nội suy trên TỪNG MẪU giữa 2 nhịp -> fade mượt
    connect(m_fadeTimer, &QTimer::timeout, this, &AudioEngine::applyFadeVolume);

    m_logTimer = new QTimer(this);
    m_logTimer->setInterval(2000);
    connect(m_logTimer, &QTimer::timeout, this, &AudioEngine::flushLog);
    m_logTimer->start();
}

QString AudioEngine::logPath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    return dir + QStringLiteral("/audio-log.txt");
}

void AudioEngine::writeLog(const QString &line)
{
    const QString path = logPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (QFileInfo(path).size() > 512 * 1024) { // giữ gọn: đổi sang .old, viết file mới
        QFile::remove(path + QStringLiteral(".old"));
        QFile::rename(path, path + QStringLiteral(".old"));
    }
    QFile f(path);
    if (!f.open(QIODevice::Append | QIODevice::Text))
        return;
    f.write((QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) + QStringLiteral("  ")
             + line + QLatin1Char('\n')).toUtf8());
}

void AudioEngine::flushLog()
{
    if (m_testNoOutput)
        return;
    const auto events = m_bridge.takeEvents();
    const QString song = m_track.name.isEmpty() ? QFileInfo(m_track.filePath).fileName() : m_track.name;
    for (const PcmBridge::Event &e : events) {
        QString what;
        switch (e.kind) {
        case PcmBridge::EventKind::Underrun:
            what = QStringLiteral("HỤT TIẾNG: VLC đưa mẫu không kịp (máy bận / đọc file chậm)");
            break;
        case PcmBridge::EventKind::ResyncEarly:
            what = QStringLiteral("NHẢY CANH GIỜ: mẫu tới sớm %1 ms").arg(e.valueUs / 1000);
            break;
        case PcmBridge::EventKind::ResyncLate:
            what = QStringLiteral("NHẢY CANH GIỜ: mẫu tới trễ %1 ms").arg(-e.valueUs / 1000);
            break;
        }
        writeLog(QStringLiteral("%1, đệm còn %2 ms, bài: %3, card: %4, trôi %5 phần triệu, lúc %6")
                     .arg(what)
                     .arg(e.fillMs)
                     .arg(song, m_activeName)
                     .arg(m_bridge.driftPpm())
                     .arg(QDateTime::fromMSecsSinceEpoch(e.wallMs).toString(QStringLiteral("HH:mm:ss.zzz"))));
    }
    // Độ trôi đồng hồ card: ghi 5 phút một lần khi đang phát (để biết card có lệch nhiều không)
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_haveMedia && isPlaying() && now - m_lastDriftLogMs > 5 * 60 * 1000) {
        if (m_lastDriftLogMs > 0)
            writeLog(QStringLiteral("Đang phát \"%1\" trên \"%2\": đồng hồ card lệch %3 phần triệu (đã bù)")
                         .arg(song, m_activeName)
                         .arg(m_bridge.driftPpm()));
        m_lastDriftLogMs = now;
    }
}

AudioEngine::~AudioEngine()
{
    if (m_fadeTimer)
        m_fadeTimer->stop();
    // Dừng VLC TRƯỚC (callback trỏ vào m_bridge), rồi mới dỡ đường ra loa.
    m_bridge.setAbort(true);
    delete m_main;
    m_main = nullptr;
    if (m_out) {
        if (m_outThread.isRunning())
            QMetaObject::invokeMethod(m_out, [this]() { delete m_out; }, Qt::BlockingQueuedConnection);
        else
            delete m_out;
        m_out = nullptr;
    }
    m_outThread.quit();
    m_outThread.wait();
}

// ------------------------------------------------------------- callbacks -----

void AudioEngine::cbPlay(void *opaque, const void *samples, unsigned count, int64_t pts)
{
    static_cast<AudioEngine *>(opaque)->m_bridge.push(static_cast<const qint16 *>(samples), int(count), pts);
}

void AudioEngine::cbPause(void *opaque, int64_t pts)
{
    static_cast<AudioEngine *>(opaque)->m_bridge.pause(pts);
}

void AudioEngine::cbResume(void *opaque, int64_t pts)
{
    static_cast<AudioEngine *>(opaque)->m_bridge.resume(pts);
}

void AudioEngine::cbFlush(void *opaque, int64_t /*pts: amem của VLC 3 không truyền giá trị này*/)
{
    static_cast<AudioEngine *>(opaque)->m_bridge.flush();
}

void AudioEngine::cbDrain(void *opaque)
{
    // Hết bài: chờ phát nốt phần còn trong bộ đệm rồi VLC mới báo Ended -> không cụt đuôi.
    static_cast<AudioEngine *>(opaque)->m_bridge.drain();
}

void AudioEngine::cbVolume(void *, float, bool)
{
    // Bỏ qua: âm lượng do applyFadeVolume() tính, nhân trên từng mẫu ở PcmBridge.
}

int AudioEngine::cbSetup(void **opaque, char *format, unsigned *rate, unsigned *channels)
{
    auto *self = static_cast<AudioEngine *>(*opaque);
    std::memcpy(format, "S16N", 4); // amem (VLC 3.0.x) chỉ nhận S16N
    const int r = self->m_vlcRate.load();
    *rate = unsigned(r > 0 ? r : 48000); // VLC tự đổi tần số file -> tần số card (resampler của VLC)
    *channels = 2;
    return 0;
}

// --------------------------------------------------------------- control -----

void AudioEngine::startMedia(qint64 startMs)
{
    // Dừng hẳn luồng cũ (drain đang chờ thì thoát ngay), xoá mẫu cũ, rồi mới mở.
    m_bridge.setAbort(true);
    if (m_main->player())
        libvlc_media_player_stop(m_main->player());
    m_bridge.clear();
    m_bridge.setAbort(false);
    m_reopenPending = false;
    m_main->open(m_track.filePath, startMs);
    applyFadeVolume();
    m_fadeTimer->start();
}

void AudioEngine::open(const Track &track, qint64 startMs)
{
    m_track = track;
    m_spec.reset();
    // Bài có fade-in: bắt đầu ở 0 (tránh 'bụp' to khung đầu); không thì vào thẳng mức đặt.
    const double base = (m_master / 100.0) * (m_track.volume / 100.0);
    const double v = qBound(0.0, base * extraGain(), 1.5);
    m_bridge.setGain(m_track.fadeInMs > 0 ? 0.0f : float(v * v * v), true);
    m_haveMedia = true;
    warmUp();
    if (m_outBusy) {
        // Card đang mở (lần đầu dùng): chờ biết tần số của card rồi mới cho VLC giải
        // mã, khỏi phải mở lại bài. Tối đa 1,5 giây rồi phát luôn.
        m_deferStart = true;
        m_deferStartMs = startMs;
        QTimer::singleShot(1500, this, [this]() {
            if (m_deferStart) {
                m_deferStart = false;
                startMedia(m_deferStartMs);
            }
        });
        return;
    }
    m_deferStart = false;
    startMedia(startMs);
}

void AudioEngine::warmUp()
{
    if (m_outActive || m_testNoOutput)
        return;
    m_outActive = true;
    requestOutput(resolveDevice(nullptr), QString());
}

void AudioEngine::play()
{
    if (m_reopenPending) {
        startMedia(m_reopenMs);
        return;
    }
    m_main->play();
    m_fadeTimer->start();
}

void AudioEngine::pause()
{
    m_main->pause();
}

void AudioEngine::togglePause()
{
    if (m_reopenPending) {
        startMedia(m_reopenMs);
        return;
    }
    m_main->togglePause();
}

void AudioEngine::stop()
{
    m_bridge.setAbort(true);
    m_main->stop();
    m_bridge.clear();
    m_bridge.setAbort(false);
    m_fadeTimer->stop();
    m_spec.reset();
    m_haveMedia = false;
    m_reopenPending = false;
    m_deferStart = false;
}

void AudioEngine::seek(qint64 ms)
{
    if (m_deferStart) {
        m_deferStartMs = qMax<qint64>(0, ms);
        emit positionChanged(m_deferStartMs, length());
        return;
    }
    if (m_reopenPending) {
        m_reopenMs = qMax<qint64>(0, ms);
        emit positionChanged(m_reopenMs, length());
        return;
    }
    m_main->seek(ms); // VLC gọi cbFlush -> bỏ mẫu cũ trong bộ đệm
}

void AudioEngine::restartAt(qint64 ms)
{
    if (!m_haveMedia)
        return;
    // Hết bài (VLC đang xả bộ đệm cuối hoặc đã Ended): seek bị VLC bỏ qua nên bài
    // đứng im. Mở lại từ đầu (in-point) thì chắc chắn phát lại.
    m_deferStart = false;
    m_spec.reset();
    const double base = (m_master / 100.0) * (m_track.volume / 100.0);
    const double v = qBound(0.0, base * extraGain(), 1.5);
    m_bridge.setGain(m_track.fadeInMs > 0 ? 0.0f : float(v * v * v), true);
    startMedia(qMax<qint64>(0, ms));
}

void AudioEngine::setMasterVolume(int percent)
{
    m_master = qBound(0, percent, 150);
    applyFadeVolume();
}

double AudioEngine::GainRamp::value(qint64 nowMs) const
{
    if (durMs <= 0 || nowMs >= startMs + durMs)
        return to;
    if (nowMs <= startMs)
        return from;
    const double x = double(nowMs - startMs) / durMs;
    const double k = x * x * (3.0 - 2.0 * x); // đầu/cuối êm, không gãy tiếng
    return from + (to - from) * k;
}

double AudioEngine::extraGain() const
{
    const qint64 now = m_rampClock.elapsed();
    return qBound(0.0, m_duck.value(now), 1.0) * qBound(0.0, m_user.value(now), 1.0);
}

void AudioEngine::setDuck(bool on, double level, int rampMs)
{
    const qint64 now = m_rampClock.elapsed();
    m_duckOn = on;
    m_duck.from = m_duck.value(now); // bấm giữa chừng: đi tiếp từ mức đang nghe
    m_duck.to = on ? qBound(0.0, level, 1.0) : 1.0;
    m_duck.startMs = now;
    m_duck.durMs = qMax(0, rampMs);
    applyFadeVolume();
}

void AudioEngine::rampUserGain(double target, int ms)
{
    const qint64 now = m_rampClock.elapsed();
    m_user.from = m_user.value(now);
    m_user.to = qBound(0.0, target, 1.0);
    m_user.startMs = now;
    m_user.durMs = qMax(0, ms);
    applyFadeVolume();
}

void AudioEngine::applyFadeVolume()
{
    // âm lượng gốc = chung * riêng-bài
    const double base = (m_master / 100.0) * (m_track.volume / 100.0);
    double mult = 1.0;

    const qint64 inP = m_track.inPointMs > 0 ? m_track.inPointMs : 0;
    const qint64 t = time();
    const qint64 len = length();
    const qint64 outP = m_track.outPointMs >= 0 ? m_track.outPointMs : len;
    const qint64 elapsed = t - inP;
    const qint64 span = outP - inP;

    if (m_track.fadeInMs > 0 && elapsed < 0)
        mult = 0.0; // chưa tới in-point (libVLC chưa seek xong) -> im
    else if (m_track.fadeInMs > 0 && elapsed >= 0 && elapsed < m_track.fadeInMs)
        mult = qMin(mult, double(elapsed) / m_track.fadeInMs);
    if (m_track.fadeOutMs > 0 && span > 0) {
        const qint64 remain = span - elapsed;
        if (remain < m_track.fadeOutMs)
            mult = qMin(mult, qMax(0.0, double(remain) / m_track.fadeOutMs));
    }
    // GIỮ ĐÚNG đường cong âm lượng của bản cũ: VLC (mmdevice trên Windows, auhal trên
    // Mac) lấy mức^3 làm biên độ. >100% trên Windows được khuếch đại thêm; trên Mac
    // auhal chặn ở 1.0 -> giữ nguyên như vậy để show cũ không đổi độ to.
    const double v = qBound(0.0, base * mult * extraGain(), 1.5);
    double amp = v * v * v;
#ifdef Q_OS_MACOS
    amp = qMin(amp, 1.0);
#endif
    m_bridge.setGain(float(amp));
}

qint64 AudioEngine::time() const
{
    if (m_deferStart)
        return m_deferStartMs;
    return m_reopenPending ? m_reopenMs : m_main->time();
}
qint64 AudioEngine::length() const { return m_main->length(); }
bool AudioEngine::isPlaying() const { return m_main->isPlaying(); }

// ------------------------------------------------------------ card âm thanh --

QVector<QPair<QByteArray, QString>> AudioEngine::outputDevices() const
{
    QVector<QPair<QByteArray, QString>> list;
    const QAudioDevice def = QMediaDevices::defaultAudioOutput();
    list.append({QByteArray(), def.isNull() ? QCoreApplication::translate("AudioEngine", "Mặc định hệ thống")
                                            : QCoreApplication::translate("AudioEngine", "Mặc định hệ thống (%1)").arg(def.description())});
    for (const QAudioDevice &d : QMediaDevices::audioOutputs())
        list.append({d.id(), d.description()});
    return list;
}

bool AudioEngine::wantedDevicePresent() const
{
    if (m_wantedId.isEmpty())
        return true;
    for (const QAudioDevice &d : QMediaDevices::audioOutputs())
        if (d.id() == m_wantedId)
            return true;
    return false;
}

QAudioDevice AudioEngine::resolveDevice(bool *fellBack) const
{
    if (fellBack)
        *fellBack = false;
    if (!m_wantedId.isEmpty()) {
        const QList<QAudioDevice> outs = QMediaDevices::audioOutputs();
        for (const QAudioDevice &d : outs)
            if (d.id() == m_wantedId)
                return d;
        // id đổi (vd. cài đặt cũ lưu id của VLC) -> thử khớp theo tên card
        if (!m_wantedName.isEmpty())
            for (const QAudioDevice &d : outs)
                if (d.description() == m_wantedName)
                    return d;
        if (fellBack)
            *fellBack = true;
    }
    return QMediaDevices::defaultAudioOutput();
}

void AudioEngine::setOutputDevice(const QByteArray &deviceId, const QString &nameHint)
{
    m_wantedId = deviceId;
    m_wantedName = deviceId.isEmpty() ? QString() : nameHint;
    m_failStreak = 0;
    bool fellBack = false;
    const QAudioDevice d = resolveDevice(&fellBack);
    if (!deviceId.isEmpty() && !fellBack) {
        m_wantedId = d.id(); // khớp theo tên -> nhớ id mới
        m_wantedName = d.description();
    }
    if (fellBack)
        emit notice(QCoreApplication::translate("AudioEngine", "Không thấy card \"%1\" — tạm phát qua card mặc định. Cắm lại thì app tự chuyển về.")
                        .arg(m_wantedName.isEmpty() ? QString::fromUtf8(m_wantedId) : m_wantedName));
    if (!m_outActive) // chưa dùng trang Âm thanh: chỉ nhớ lựa chọn
        return;
    if (m_outOk && d.id() == m_activeId)
        return;
    requestOutput(d, QString());
}

// Mở card trên thread ra loa và KHÔNG chờ: giao diện (và trang Video) không bao giờ
// bị treo vì Windows/macOS mở card chậm hay kẹt. Kết quả về qua onOutputOpened().
void AudioEngine::requestOutput(const QAudioDevice &dev, const QString &noteOnSuccess)
{
    if (!m_out || m_testNoOutput || !m_outThread.isRunning())
        return;
    const int gen = ++m_openGen;
    m_outBusy = true;
    m_outOk = false;
    AudioOutput *out = m_out;
    // AudioEngine còn sống suốt lúc lambda chạy: destructor chờ thread ra loa xử lý
    // xong hàng đợi (xoá m_out bằng BlockingQueued). Lệnh gửi ngược về 'this' bị Qt
    // tự bỏ nếu AudioEngine đã bị xoá.
    QMetaObject::invokeMethod(out, [this, out, dev, gen, noteOnSuccess]() {
        QString err;
        const QAudioFormat fmt = out->openDevice(dev, &err);
        QMetaObject::invokeMethod(this, [this, dev, gen, fmt, err, noteOnSuccess]() {
            onOutputOpened(gen, dev, fmt, err, noteOnSuccess);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void AudioEngine::onOutputOpened(int gen, const QAudioDevice &dev, const QAudioFormat &fmt, const QString &err,
                                 const QString &noteOnSuccess)
{
    if (gen != m_openGen)
        return; // đã có yêu cầu mới hơn
    m_outBusy = false;
    const int oldRate = m_vlcRate.load();
    if (!fmt.isValid()) {
        m_outOk = false;
        m_activeId.clear();
        m_activeName.clear();
        emit notice(err.isEmpty() ? QCoreApplication::translate("AudioEngine", "Không mở được card âm thanh.") : err);
    } else {
        m_outOk = true;
        m_activeId = dev.id();
        m_activeName = dev.description();
        m_vlcRate.store(fmt.sampleRate());
        if (!noteOnSuccess.isEmpty())
            emit notice(noteOnSuccess);
    }
    emit devicesChanged();
    if (m_deferStart) {
        m_deferStart = false;
        startMedia(m_deferStartMs);
        return;
    }
    // Card mới khác tần số: VLC phải giải mã lại ở tần số mới -> mở lại đúng vị trí.
    if (m_outOk && fmt.sampleRate() != oldRate && m_haveMedia)
        reopenAtCurrentTime();
}

void AudioEngine::reopenAtCurrentTime()
{
    if (!m_haveMedia)
        return;
    const qint64 t = qMax<qint64>(0, m_main->time());
    if (m_main->isPlaying()) {
        startMedia(t);
    } else {
        // Đang pause: chưa mở lại (sẽ kêu ngay). Mở lại khi bấm phát tiếp.
        m_reopenPending = true;
        m_reopenMs = t;
    }
}

void AudioEngine::onOutputsChanged()
{
    emit devicesChanged();
    if (!m_outActive || m_testNoOutput)
        return; // chưa dùng trang Âm thanh: không đụng tới card
    bool fellBack = false;
    const QAudioDevice d = resolveDevice(&fellBack);
    if (d.isNull()) {
        if (m_outOk)
            emit notice(QCoreApplication::translate("AudioEngine", "Không còn card âm thanh nào — tiếng sẽ im cho tới khi cắm card."));
        return;
    }
    if (m_outBusy || (m_outOk && d.id() == m_activeId))
        return;
    const bool wasOk = m_outOk;
    m_failStreak = 0;
    QString note;
    if (fellBack)
        note = QCoreApplication::translate("AudioEngine", "Card \"%1\" bị rút — đang phát qua \"%2\". Cắm lại thì app tự chuyển về.")
                   .arg(m_wantedName, d.description());
    else if (!m_wantedId.isEmpty())
        note = QCoreApplication::translate("AudioEngine", "Card \"%1\" đã cắm lại — phát qua card này.").arg(d.description());
    else if (wasOk)
        note = QCoreApplication::translate("AudioEngine", "Card mặc định của hệ thống đổi sang \"%1\".").arg(d.description());
    requestOutput(d, note);
}

void AudioEngine::onDeviceFailed(const QString &message)
{
    m_outOk = false;
    emit notice(message);
    if (++m_failStreak > 3) {
        emit errorOccurred(QCoreApplication::translate("AudioEngine", "Card âm thanh lỗi liên tục — hãy kiểm tra card rồi chọn lại ở ô Card âm thanh."));
        return;
    }
    // Thử mở lại (card vừa rút thì resolveDevice() trả card mặc định).
    QTimer::singleShot(600 * m_failStreak, this, [this]() {
        if (m_outOk || m_outBusy)
            return; // audioOutputsChanged đã xử lý
        requestOutput(resolveDevice(nullptr), QString());
    });
}
