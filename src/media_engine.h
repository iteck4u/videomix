// Bọc libVLC cho 1 luồng video-audio. Render bằng CALLBACK: libVLC decode ra
// buffer RV32, ta bọc thành QImage; widget Qt tự vẽ (cho phép chồng alpha để
// crossfade, và làm fit/zoom/pan/blackout bằng QPainter).
#pragma once

#include <QImage>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QPair>
#include <QSize>
#include <QString>

#include <atomic>
#include <cstdint>

struct libvlc_instance_t;
struct libvlc_media_player_t;
class QTimer;

class MediaEngine : public QObject
{
    Q_OBJECT
public:
    explicit MediaEngine(QObject *parent = nullptr, libvlc_instance_t *sharedVlc = nullptr);
    ~MediaEngine() override;

    static libvlc_instance_t *sharedInstance(QString *errorOut = nullptr);
    // Đo độ dài file (ms), -1 nếu không đo được. CHẶN tới timeoutMs -> chỉ gọi ở thread nền.
    static qint64 probeDurationMs(const QString &filePath, int timeoutMs = 4000);

    bool isValid() const { return m_vlc != nullptr; }
    QString lastError() const { return m_lastError; }
    libvlc_instance_t *instance() const { return m_vlc; }
    libvlc_media_player_t *player() const { return m_player; }

    void open(const QString &filePath);
    void open(const QString &filePath, qint64 startMs);
    // Nguồn sống DirectShow (card thu hình USB/UVC). videoDev/audioDev = FriendlyName
    // (audioDev rỗng -> :dshow-adev=none). Nhả thiết bị sạch khi stop().
    void openCapture(const QString &videoDev, const QString &audioDev);
    // Mở cho khung XEM TRƯỚC: player chính phát audio ra loa BÌNH THƯỜNG nhưng bắt
    // đầu ở âm lượng 0 (mute). Một player phân tích ẩn (m_meterMp, :no-video, audio
    // đi qua callback -> KHÔNG ra loa) chạy song song để phát signal audioLevel().
    void openPreview(const QString &filePath, qint64 startMs);
    void setPreviewAudible(bool on); // true = nghe được (libvlc_audio_set_volume trên player đang chạy)
    void play();
    void pause();
    void togglePause();
    void stop();
    void setVolume(int percent); // 0..100
    // Chỉ phát tiếng (thêm :no-video khi mở): dùng cho chế độ ÂM THANH để file
    // video bỏ vào playlist không giải mã hình / không bật cửa sổ VLC riêng.
    void setAudioOnly(bool on) { m_audioOnly = on; }
    // Không giải mã/phát tiếng (thêm :no-audio khi mở): dùng cho thumbnailer.
    void setNoAudio(bool on) { m_noAudio = on; }
    void seek(qint64 ms);

    // --- Chọn card âm thanh (audio output device) qua libVLC ---
    // Liệt kê thiết bị của module aout đang dùng (mmdevice trên Windows). Rỗng nếu
    // API fail hoặc chưa có player.
    QList<QPair<QByteArray, QString>> outputDevices() const; // {id libVLC, nhãn}
    // "" -> quay về thiết bị mặc định hệ thống. Áp ngay lên player (kể cả đang phát).
    void setOutputDevice(const QByteArray &vlcDeviceId);

    qint64 time() const;
    qint64 length() const;
    bool isPlaying() const;
    bool hasFrame() const { return m_haveFrame; }
    double fps() const;
    QString currentPath() const { return m_currentPath; }

    // Khung hình mới nhất. Gọi giữa lockFrame()/unlockFrame(); nội dung bị ghi đè
    // ở khung sau nên phải copy nếu giữ lại.
    const QImage &currentFrame() const { return *m_bufRead; }
    void lockFrame() { m_frameMutex.lock(); }
    void unlockFrame() { m_frameMutex.unlock(); }
    QSize frameSize() const { return {int(m_vw), int(m_vh)}; }

signals:
    void errorOccurred(const QString &message);
    void playingChanged(bool playing);
    void positionChanged(qint64 timeMs, qint64 lengthMs);
    void endReached();
    void frameReady();
    void audioLevel(float peak01); // 0..1, dùng cho thanh mức âm thanh (chỉ chế độ preview)

private:
    void poll();
    void fail(const QString &message);
    void teardownAudioTap(); // dừng + nhả m_meterMp

    // --- callback âm thanh của libVLC (chạy trên thread audio) — player phân tích ẩn ---
    // Chỉ đo mức đỉnh vào m_audioPeak; KHÔNG copy/đẩy PCM đi đâu (mẫu bị bỏ).
    static void cbAudioPlay(void *opaque, const void *samples, unsigned count, int64_t pts);

    // --- callback tĩnh của libVLC (chạy trên thread video) ---
    static void *cbLock(void *opaque, void **planes);
    static void cbUnlock(void *opaque, void *picture, void *const *planes);
    static void cbDisplay(void *opaque, void *picture);
    static unsigned cbSetup(void **opaque, char *chroma, unsigned *width, unsigned *height,
                            unsigned *pitches, unsigned *lines);
    static void cbCleanup(void *opaque);

    // Player hiện tại nối vào engine qua 1 "sink" riêng. Khi bỏ player cũ (nguồn
    // capture), sink bị đánh dấu chết: callback của player cũ ghi vào buffer giả,
    // không đụng khung của engine nữa -> có thể stop/release player cũ ở thread nền.
    struct VideoSink;
    libvlc_media_player_t *createPlayer();
    // Bỏ player hiện tại: stop + release ở THREAD NỀN (dshow của vài thiết bị ảo như
    // NDI Webcam có thể treo trong stop nhiều giây hoặc mãi) rồi tạo player mới.
    void retirePlayerAsync();
    VideoSink *m_sink = nullptr;
    QByteArray m_outDevId;      // nhớ card âm thanh để áp lại cho player mới
    bool m_outDevSet = false;

    libvlc_instance_t *m_vlc = nullptr;
    libvlc_media_player_t *m_player = nullptr;
    QTimer *m_pollTimer = nullptr;
    QString m_lastError;
    bool m_ownsVlc = false;
    bool m_lastPlaying = false;
    bool m_endEmitted = false;
    qint64 m_pendingStartMs = -1;
    int m_volPct = 100;
    bool m_volReapplied = false;
    bool m_audioOnly = false;
    bool m_noAudio = false;
    bool m_isCapture = false;   // nguồn dshow -> stop() phải nhả media hẳn
    int m_capNoFrameTicks = 0;  // đếm nhịp poll không có hình (bắt lỗi "màn đen im lặng")
    QString m_currentPath;

    // Chế độ preview: player chính ra loa (mute bằng volume=0); player ẩn đo mức.
    bool m_previewMode = false;
    bool m_audible = false;
    int m_previewVolPct = 85; // âm lượng khi unmute preview
    std::atomic<float> m_audioPeak{0.0f};
    libvlc_media_player_t *m_meterMp = nullptr; // player phân tích ẩn (:no-video)

    // Double-buffer khung hình
    QImage m_frame0, m_frame1;
    QImage *m_bufWrite = &m_frame0;
    QImage *m_bufRead = &m_frame1;
    QMutex m_frameMutex;
    unsigned m_vw = 0, m_vh = 0;
    bool m_haveFrame = false;
};
