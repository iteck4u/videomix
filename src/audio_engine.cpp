#include "audio_engine.h"

#include "media_engine.h"

#include <QDir>
#include <QTimer>

#include <vlc/vlc.h>

AudioEngine::AudioEngine(QObject *parent) : QObject(parent)
{
    m_main = new MediaEngine(this);
    m_main->setAudioOnly(true);
    connect(m_main, &MediaEngine::positionChanged, this, &AudioEngine::positionChanged);
    // Giữ player phân tích phổ tần bám theo đồng hồ của player chính: nếu nó
    // kết thúc sớm / lệch nhiều thì nạp lại hoặc kéo về đúng vị trí -> phổ không
    // bị đứng giữa bài.
    connect(m_main, &MediaEngine::positionChanged, this, [this](qint64 t, qint64) {
        if (!m_analysis || !m_main->isPlaying())
            return;
        const libvlc_state_t st = libvlc_media_player_get_state(m_analysis);
        if (st == libvlc_Ended || st == libvlc_Stopped || st == libvlc_Error) {
            startAnalysis(t);
            return;
        }
        const qint64 at = libvlc_media_player_get_time(m_analysis);
        if (at >= 0 && qAbs(at - t) > 500)
            libvlc_media_player_set_time(m_analysis, t);
    });
    connect(m_main, &MediaEngine::playingChanged, this, &AudioEngine::playingChanged);
    connect(m_main, &MediaEngine::endReached, this, &AudioEngine::endReached);
    connect(m_main, &MediaEngine::errorOccurred, this, &AudioEngine::errorOccurred);

    if (m_main->instance()) {
        m_analysis = libvlc_media_player_new(m_main->instance());
        if (m_analysis) {
            libvlc_audio_set_format(m_analysis, "S16N", 44100, 2);
            m_spec.setSampleRate(44100); // phải khớp tần số ép ở dòng trên
            libvlc_audio_set_callbacks(m_analysis, cbPlay, nullptr, nullptr, nullptr, nullptr, this);
        }
    }

    m_fadeTimer = new QTimer(this);
    m_fadeTimer->setInterval(60);
    connect(m_fadeTimer, &QTimer::timeout, this, &AudioEngine::applyFadeVolume);
}

AudioEngine::~AudioEngine()
{
    if (m_analysis) {
        libvlc_media_player_stop(m_analysis);
        libvlc_media_player_release(m_analysis);
    }
}

void AudioEngine::cbPlay(void *opaque, const void *samples, unsigned count, qint64 /*pts*/)
{
    auto *self = static_cast<AudioEngine *>(opaque);
    self->m_spec.pushInterleavedS16(static_cast<const qint16 *>(samples), int(count), 2);
}

void AudioEngine::open(const Track &track, qint64 startMs)
{
    m_track = track;
    m_spec.reset();

    // Bài có fade-in: mở ở 0, fade timer sẽ kéo lên (tránh 'bụp' to khung đầu).
    m_main->setVolume(m_track.fadeInMs > 0 ? 0 : m_master);
    m_main->open(track.filePath, startMs);
    applyFadeVolume();
    m_fadeTimer->start();

    startAnalysis(startMs);
}

void AudioEngine::startAnalysis(qint64 ms)
{
    if (!m_analysis)
        return;
    libvlc_media_t *media = libvlc_media_new_path(
        m_main->instance(),
        QDir::toNativeSeparators(m_track.filePath).toUtf8().constData());
    if (!media)
        return;
    // Player phân tích không có video callback -> nếu file là VIDEO, VLC sẽ tự
    // bật cửa sổ "Direct3D11 output" riêng. Tắt hẳn luồng hình.
    libvlc_media_add_option(media, ":no-video");
    libvlc_media_player_set_media(m_analysis, media);
    libvlc_media_release(media);
    libvlc_media_player_play(m_analysis);
    if (ms > 0)
        libvlc_media_player_set_time(m_analysis, ms);
}

void AudioEngine::play()
{
    m_main->play();
    if (m_analysis)
        libvlc_media_player_set_pause(m_analysis, 0);
    m_fadeTimer->start();
}

void AudioEngine::pause()
{
    m_main->pause();
    if (m_analysis)
        libvlc_media_player_set_pause(m_analysis, 1);
}

void AudioEngine::togglePause()
{
    m_main->togglePause();
    if (m_analysis)
        libvlc_media_player_pause(m_analysis);
}

void AudioEngine::stop()
{
    m_main->stop();
    if (m_analysis)
        libvlc_media_player_stop(m_analysis);
    m_fadeTimer->stop();
    m_spec.reset();
}

void AudioEngine::seek(qint64 ms)
{
    m_main->seek(ms);
    if (m_analysis)
        libvlc_media_player_set_time(m_analysis, ms);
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
    const qint64 t = m_main->time();
    const qint64 len = m_main->length();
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
    const int vol = int(qBound(0.0, base * mult, 1.5) * 100);
    if (m_main->player())
        libvlc_audio_set_volume(m_main->player(), vol);
}

void AudioEngine::setOutputDevice(const QByteArray &vlcDeviceId)
{
    if (m_main->player())
        libvlc_audio_output_device_set(m_main->player(), nullptr,
                                       vlcDeviceId.isEmpty() ? nullptr : vlcDeviceId.constData());
}

QVector<QPair<QByteArray, QString>> AudioEngine::outputDevices() const
{
    QVector<QPair<QByteArray, QString>> list;
    if (!m_main->player())
        return list;
    libvlc_audio_output_device_t *head = libvlc_audio_output_device_enum(m_main->player());
    for (libvlc_audio_output_device_t *d = head; d; d = d->p_next) {
        list.append({QByteArray(d->psz_device ? d->psz_device : ""),
                     QString::fromUtf8(d->psz_description ? d->psz_description : d->psz_device)});
    }
    if (head)
        libvlc_audio_output_device_list_release(head);
    return list;
}

qint64 AudioEngine::time() const { return m_main->time(); }
qint64 AudioEngine::length() const { return m_main->length(); }
bool AudioEngine::isPlaying() const { return m_main->isPlaying(); }
