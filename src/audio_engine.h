// Phát 1 bài nhạc bằng libVLC (đường phát thật + chọn Card âm thanh qua API
// libVLC), kèm 1 player phân tích ẩn dùng audio callback để lấy PCM vẽ phổ tần.
// Fade in/out + âm lượng hiệu dụng tính theo Track.
#pragma once

#include "track.h"
#include "spectrum_analyzer.h"

#include <QByteArray>
#include <QObject>
#include <QPair>
#include <QVector>

struct libvlc_media_player_t;
class MediaEngine;
class QTimer;

class AudioEngine : public QObject
{
    Q_OBJECT
public:
    explicit AudioEngine(QObject *parent = nullptr);
    ~AudioEngine() override;

    void open(const Track &track, qint64 startMs);
    void play();
    void pause();
    void togglePause();
    void stop();
    void seek(qint64 ms);

    void setMasterVolume(int percent);        // 0..150 (âm lượng chung)
    void setActiveTrack(const Track &t) { m_track = t; }
    void setOutputDevice(const QByteArray &vlcDeviceId);
    QVector<QPair<QByteArray, QString>> outputDevices() const; // {id, nhãn}

    qint64 time() const;
    qint64 length() const;
    bool isPlaying() const;
    qint64 dbgFadeInMs() const { return m_track.fadeInMs; }   // TẠM: soi fade hiệu dụng engine nhận
    qint64 dbgFadeOutMs() const { return m_track.fadeOutMs; }
    SpectrumAnalyzer *analyzer() { return &m_spec; }

signals:
    void positionChanged(qint64 timeMs, qint64 lengthMs);
    void playingChanged(bool playing);
    void endReached();
    void errorOccurred(const QString &message);

private:
    static void cbPlay(void *opaque, const void *samples, unsigned count, qint64 pts);
    void applyFadeVolume();
    void startAnalysis(qint64 ms); // (re)nạp media cho player phân tích phổ tần

    MediaEngine *m_main = nullptr;
    libvlc_media_player_t *m_analysis = nullptr;
    SpectrumAnalyzer m_spec;
    QTimer *m_fadeTimer = nullptr;
    Track m_track;
    int m_master = 100;
};
