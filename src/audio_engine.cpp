#include "audio_engine.h"

#include "media_engine.h"

#include <QMediaDevices>
#include <QTimer>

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
    connect(m_out, &AudioOutput::deviceFailed, this, &AudioEngine::onDeviceFailed, Qt::QueuedConnection);

    m_devices = new QMediaDevices(this);
    connect(m_devices, &QMediaDevices::audioOutputsChanged, this, &AudioEngine::onOutputsChanged);
    switchOutput(QMediaDevices::defaultAudioOutput());

    m_fadeTimer = new QTimer(this);
    m_fadeTimer->setInterval(30); // gain được nội suy trên TỪNG MẪU giữa 2 nhịp -> fade mượt
    connect(m_fadeTimer, &QTimer::timeout, this, &AudioEngine::applyFadeVolume);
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
    const double v = qBound(0.0, base, 1.5);
    m_bridge.setGain(m_track.fadeInMs > 0 ? 0.0f : float(v * v * v), true);
    m_haveMedia = true;
    startMedia(startMs);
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
}

void AudioEngine::seek(qint64 ms)
{
    if (m_reopenPending) {
        m_reopenMs = qMax<qint64>(0, ms);
        emit positionChanged(m_reopenMs, length());
        return;
    }
    m_main->seek(ms); // VLC gọi cbFlush -> bỏ mẫu cũ trong bộ đệm
}

void AudioEngine::setMasterVolume(int percent)
{
    m_master = qBound(0, percent, 150);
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
    const double v = qBound(0.0, base * mult, 1.5);
    double amp = v * v * v;
#ifdef Q_OS_MACOS
    amp = qMin(amp, 1.0);
#endif
    m_bridge.setGain(float(amp));
}

qint64 AudioEngine::time() const { return m_reopenPending ? m_reopenMs : m_main->time(); }
qint64 AudioEngine::length() const { return m_main->length(); }
bool AudioEngine::isPlaying() const { return m_main->isPlaying(); }

// ------------------------------------------------------------ card âm thanh --

QVector<QPair<QByteArray, QString>> AudioEngine::outputDevices() const
{
    QVector<QPair<QByteArray, QString>> list;
    const QAudioDevice def = QMediaDevices::defaultAudioOutput();
    list.append({QByteArray(), def.isNull() ? QStringLiteral("Mặc định hệ thống")
                                            : QStringLiteral("Mặc định hệ thống (%1)").arg(def.description())});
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
        emit notice(QStringLiteral("Không thấy card \"%1\" — tạm phát qua card mặc định. Cắm lại thì app tự chuyển về.")
                        .arg(m_wantedName.isEmpty() ? QString::fromUtf8(m_wantedId) : m_wantedName));
    if (m_outOk && d.id() == m_activeId)
        return;
    switchOutput(d);
}

bool AudioEngine::switchOutput(const QAudioDevice &dev)
{
    if (!m_out)
        return false;
    const int oldRate = m_vlcRate.load();
    QString err;
    QAudioFormat fmt;
    if (m_outThread.isRunning())
        QMetaObject::invokeMethod(m_out, [&]() { fmt = m_out->openDevice(dev, &err); }, Qt::BlockingQueuedConnection);
    if (!fmt.isValid()) {
        m_outOk = false;
        m_activeId.clear();
        m_activeName.clear();
        emit notice(err.isEmpty() ? QStringLiteral("Không mở được card âm thanh.") : err);
        return false;
    }
    m_outOk = true;
    m_activeId = dev.id();
    m_activeName = dev.description();
    m_vlcRate.store(fmt.sampleRate());
    // Card mới khác tần số: VLC phải giải mã lại ở tần số mới -> mở lại đúng vị trí.
    if (fmt.sampleRate() != oldRate && m_haveMedia)
        reopenAtCurrentTime();
    return true;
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
    bool fellBack = false;
    const QAudioDevice d = resolveDevice(&fellBack);
    if (d.isNull()) {
        if (m_outOk)
            emit notice(QStringLiteral("Không còn card âm thanh nào — tiếng sẽ im cho tới khi cắm card."));
        return;
    }
    if (m_outOk && d.id() == m_activeId)
        return;
    const bool wasOk = m_outOk;
    m_failStreak = 0;
    if (!switchOutput(d))
        return;
    if (fellBack)
        emit notice(QStringLiteral("Card \"%1\" bị rút — đang phát qua \"%2\". Cắm lại thì app tự chuyển về.")
                        .arg(m_wantedName, d.description()));
    else if (!m_wantedId.isEmpty())
        emit notice(QStringLiteral("Card \"%1\" đã cắm lại — phát qua card này.").arg(d.description()));
    else if (wasOk)
        emit notice(QStringLiteral("Card mặc định của hệ thống đổi sang \"%1\".").arg(d.description()));
}

void AudioEngine::onDeviceFailed(const QString &message)
{
    m_outOk = false;
    emit notice(message);
    if (++m_failStreak > 3) {
        emit errorOccurred(QStringLiteral("Card âm thanh lỗi liên tục — hãy kiểm tra card rồi chọn lại ở ô Card âm thanh."));
        return;
    }
    // Thử mở lại (card vừa rút thì resolveDevice() trả card mặc định).
    QTimer::singleShot(600 * m_failStreak, this, [this]() {
        if (m_outOk)
            return; // audioOutputsChanged đã xử lý
        bool fellBack = false;
        const QAudioDevice d = resolveDevice(&fellBack);
        if (!switchOutput(d) && !d.isNull() && d.id() != QMediaDevices::defaultAudioOutput().id())
            switchOutput(QMediaDevices::defaultAudioOutput());
    });
}
