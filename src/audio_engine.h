// Phát 1 bài nhạc cho trang ÂM THANH (bản 0.8: MỘT trình phát).
// libVLC chỉ giải mã (audio callback -> PCM), app tự đưa tiếng ra card bằng
// QAudioSink trên thread riêng và lấy phổ tần NGAY từ mẫu đưa ra card. Âm lượng,
// fade tính trong app trên từng mẫu. Xem docs/AUDIO_ENGINE_RESEARCH.md.
#pragma once

#include "audio_output.h"
#include "spectrum_analyzer.h"
#include "track.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QPair>
#include <QThread>
#include <QVector>

#include <atomic>
#include <cstdint>

class MediaEngine;
class QMediaDevices;
class QTimer;

class AudioEngine : public QObject
{
    Q_OBJECT
    friend struct AudioSelfTestAccess; // --selftest-audio (audio_selftest.cpp)
public:
    explicit AudioEngine(QObject *parent = nullptr);
    ~AudioEngine() override;

    void open(const Track &track, qint64 startMs);
    void play();
    void pause();
    void togglePause();
    void stop();
    void seek(qint64 ms);
    // Lặp bài: mở lại bài đang phát từ ms (dừng hẳn rồi mở lại). Dùng khi hết bài,
    // vì lúc VLC đã tới cuối file thì seek()+play() không phát lại được.
    void restartAt(qint64 ms);

    void warmUp();                            // mở card (gọi khi vào trang Âm thanh)
    void setMasterVolume(int percent);        // 0..150 (âm lượng chung)
    void setActiveTrack(const Track &t) { m_track = t; }

    // --- Điều khiển một chạm (nhân thêm vào âm lượng, tính trên từng mẫu như fade) ---
    // MC nói: hạ nhạc về `level` (0..1, cùng thang với thanh Âm lượng: 0.5 = như kéo
    // âm lượng về một nửa) trong rampMs; tắt thì lên lại mức cũ trong rampMs.
    // Giữ nguyên qua các lần đổi bài cho tới khi tắt.
    void setDuck(bool on, double level, int rampMs);
    bool isDucked() const { return m_duckOn; }
    // Mức nhân "của người dùng": Fade out một chạm, chuyển bài mượt, nhảy điệp khúc.
    // 1 = bình thường. Đường lên/xuống tính theo đồng hồ -> sau đúng `ms` là tới đích.
    void rampUserGain(double target, int ms);
    void setUserGain(double v) { rampUserGain(v, 0); }

    // --- Card âm thanh (danh sách lấy từ Qt, không còn từ VLC) ---
    // id rỗng = "Mặc định hệ thống" (tự theo card mặc định khi hệ thống đổi).
    // nameHint: tên card đã lưu, để hiện "(không thấy)" khi card chưa cắm.
    void setOutputDevice(const QByteArray &deviceId, const QString &nameHint = QString());
    QVector<QPair<QByteArray, QString>> outputDevices() const; // {id, nhãn}, mục đầu = mặc định
    QByteArray wantedDevice() const { return m_wantedId; }
    QString wantedDeviceName() const { return m_wantedName; }
    bool wantedDevicePresent() const;
    QString activeDeviceName() const { return m_activeName; }
    void setSpectrumOffsetMs(int ms) { m_spec.setOffsetMs(ms); }

    qint64 time() const;
    qint64 length() const;
    bool isPlaying() const;
    qint64 dbgFadeInMs() const { return m_track.fadeInMs; }   // TẠM: soi fade hiệu dụng engine nhận
    qint64 dbgFadeOutMs() const { return m_track.fadeOutMs; }
    SpectrumAnalyzer *analyzer() { return &m_spec; }
    // File nhật ký âm thanh: mỗi lần hụt tiếng / phải nhảy canh giờ, độ trôi đồng hồ card.
    static QString logPath();

signals:
    void positionChanged(qint64 timeMs, qint64 lengthMs);
    void playingChanged(bool playing);
    void endReached();
    void errorOccurred(const QString &message);
    void devicesChanged();               // danh sách card đổi (cắm / rút)
    void notice(const QString &message); // báo người dùng (tự đổi card...)

private:
    // --- callback libVLC (thread giải mã của VLC) ---
    static void cbPlay(void *opaque, const void *samples, unsigned count, int64_t pts);
    static void cbPause(void *opaque, int64_t pts);
    static void cbResume(void *opaque, int64_t pts);
    static void cbFlush(void *opaque, int64_t pts);
    static void cbDrain(void *opaque);
    static void cbVolume(void *opaque, float volume, bool mute);
    static int cbSetup(void **opaque, char *format, unsigned *rate, unsigned *channels);

    void applyFadeVolume();
    struct GainRamp
    {
        double from = 1.0;
        double to = 1.0;
        qint64 startMs = 0;
        int durMs = 0;
        double value(qint64 nowMs) const;
    };
    double extraGain() const; // MC nói x mức của người dùng (0..1)
    QAudioDevice resolveDevice(bool *fellBack) const;
    void requestOutput(const QAudioDevice &dev, const QString &noteOnSuccess);
    void onOutputOpened(int gen, const QAudioDevice &dev, const QAudioFormat &fmt, const QString &err,
                        const QString &noteOnSuccess);
    void onOutputsChanged();
    void onDeviceFailed(const QString &message);
    void reopenAtCurrentTime();
    void startMedia(qint64 startMs);

    SpectrumAnalyzer m_spec;           // phải khai báo TRƯỚC m_bridge
    PcmBridge m_bridge{&m_spec};
    MediaEngine *m_main = nullptr;
    QThread m_outThread;
    AudioOutput *m_out = nullptr;      // sống trên m_outThread
    QMediaDevices *m_devices = nullptr;
    QByteArray m_wantedId;             // card người dùng chọn ("" = mặc định)
    QString m_wantedName;
    QByteArray m_activeId;             // card đang thật sự phát
    QString m_activeName;
    bool m_outOk = false;
    bool m_outActive = false;          // trang Âm thanh đã được dùng -> giữ card mở
    bool m_outBusy = false;            // đang chờ thread ra loa mở card
    bool m_testNoOutput = false;       // --selftest-audio: không mở card thật
    int m_openGen = 0;
    bool m_deferStart = false;         // open() chờ card mở xong mới cho VLC chạy
    qint64 m_deferStartMs = 0;
    int m_failStreak = 0;
    std::atomic<int> m_vlcRate{48000}; // tần số VLC phải giải mã ra (= tần số card)

    bool m_haveMedia = false;          // đã open() và chưa stop()
    bool m_reopenPending = false;      // đổi card khác tần số lúc đang pause
    qint64 m_reopenMs = 0;

    QTimer *m_fadeTimer = nullptr;
    QTimer *m_logTimer = nullptr;
    void flushLog();
    void writeLog(const QString &line);
    qint64 m_lastDriftLogMs = 0;
    Track m_track;
    int m_master = 100;
    QElapsedTimer m_rampClock;
    GainRamp m_duck;
    GainRamp m_user;
    bool m_duckOn = false;
};
