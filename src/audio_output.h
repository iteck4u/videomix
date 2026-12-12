// Đường ra loa của trang ÂM THANH (bản 0.8): libVLC chỉ GIẢI MÃ (audio callback,
// PCM S16 stereo), app tự đưa tiếng ra card bằng QAudioSink và lấy phổ tần ngay
// tại chỗ đưa ra -> phổ và tiếng là MỘT luồng, không còn player phân tích thứ hai.
//
//   VLC (thread giải mã) --push(pts)--> PcmBridge (ring) --pull--> QAudioSink (thread riêng)
//                                              |
//                                              +--> SpectrumAnalyzer (mẫu + giờ sẽ nghe thấy)
//
// libVLC 3 (module amem) KHÔNG tự canh giờ phát (time_get = NULL): mỗi khối có pts =
// "giờ phải phát" theo libvlc_clock(). PcmBridge::pull() vì vậy tự canh: khối tới sớm
// -> chèn im lặng, khối trễ nhiều -> bỏ bớt cho kịp. Nhờ đó libvlc_media_player_get_time()
// (dùng cho vị trí, fade, out-point) khớp với tiếng đang nghe như khi VLC tự phát.
#pragma once

#include <QAudioDevice>
#include <QAudioFormat>
#include <QIODevice>
#include <QMutex>
#include <QObject>
#include <QVector>
#include <QWaitCondition>

#include <atomic>
#include <deque>

class QAudioSink;
class SpectrumAnalyzer;

// Bộ đệm dùng chung giữa 3 thread: VLC (đẩy vào), thread ra loa (rút ra), UI (điều khiển).
class PcmBridge
{
public:
    explicit PcmBridge(SpectrumAnalyzer *spec);

    // Đặt tần số mẫu (= tần số card). Xoá sạch bộ đệm.
    void configure(int rate);
    int rate() const { return m_rate.load(); }

    // ---- thread VLC ----
    void push(const qint16 *lr, int frames, qint64 ptsUs); // stereo S16 xen kẽ
    void flush();                    // tua / đổi media: bỏ mọi mẫu đang chờ
    void pause(qint64 dateUs);
    void resume(qint64 dateUs);
    void drain();                    // hết bài: CHỜ phát xong mẫu còn lại (có giới hạn)

    // ---- thread UI ----
    void setAbort(bool on);          // true: drain() thoát ngay (trước khi stop/đổi media)
    void setGain(float g, bool immediate = false); // âm lượng hiệu dụng 0..1.5
    void clear();                    // như flush + bỏ trạng thái pause

    // ---- thread ra loa ----
    // Lấp `frames` khung stereo float vào out. targetPtsUs = giờ libvlc_clock() mà
    // khung đầu sẽ tới card; heardAtUs = giờ (đồng hồ của SpectrumAnalyzer) khung đầu
    // thực sự kêu, để phổ khớp tiếng.
    void pull(float *out, int frames, qint64 targetPtsUs, qint64 heardAtUs);

    // ---- nhật ký (thread UI lấy ra định kỳ) ----
    enum class EventKind { Underrun, ResyncEarly, ResyncLate };
    struct Event
    {
        qint64 wallMs;   // QDateTime::currentMSecsSinceEpoch()
        EventKind kind;
        qint64 valueUs;  // lệch (µs) lúc nhảy; 0 với Underrun
        int fillMs;      // còn bao nhiêu ms trong bộ đệm lúc đó
    };
    QVector<Event> takeEvents();
    // Card chạy nhanh(+)/chậm(-) hơn đồng hồ máy bao nhiêu phần triệu (ước lượng
    // của bộ bù trôi). Dùng cho nhật ký.
    int driftPpm() const { return m_driftPpm.load(); }

private:
    struct Chunk
    {
        quint64 start; // chỉ số khung tuyệt đối của mẫu đầu khối
        qint64 pts;    // libvlc_clock() µs
    };
    qint64 headPtsLocked();

    SpectrumAnalyzer *m_spec;
    mutable QMutex m_mutex;
    QWaitCondition m_drained;
    std::atomic<int> m_rate{48000};
    QVector<qint16> m_ring;  // stereo xen kẽ, dung lượng m_cap khung
    quint64 m_cap = 0;
    quint64 m_wAbs = 0, m_rAbs = 0;
    std::deque<Chunk> m_chunks;
    bool m_paused = false;
    qint64 m_pauseDate = 0;
    int m_tailLeft = 0;      // sau tua/dừng: phát nốt <=5 ms mẫu cũ có vuốt nhỏ dần (không 'bụp')
    void cutLocked();
    int m_fadeOutLeft = 0;   // khung còn lại để fade-out khi pause (chống "tách")
    int m_fadeInPos = -1;    // >=0: đang fade-in sau khoảng lặng
    bool m_locked = false;   // đang phát liền mạch đúng giờ (chỉ sửa khi lệch rất nhiều)
    std::atomic<bool> m_abort{false};
    std::atomic<float> m_gainTarget{1.0f};
    float m_gainCur = 1.0f;
    QVector<float> m_mono;   // bản mono trước âm lượng, đưa cho phổ

    // Bù trôi đồng hồ card <-> đồng hồ máy (VLC đưa mẫu theo đồng hồ máy, card đọc
    // theo thạch anh riêng; lệch 100-300 phần triệu là thường -> bài 30 phút trôi
    // vài trăm ms). Đọc mẫu với bước 1 +- rất nhỏ (nội suy Hermite 4 điểm) để kéo
    // lệch về 0 từ từ, không bao giờ phải chèn im / bỏ mẫu vì trôi.
    void ctlUpdateLocked(qint64 dUs, int frames, int rate);
    void logLocked(EventKind k, qint64 valueUs);
    double m_frac = 0.0;     // phần lẻ vị trí đọc (0..1) giữa m_rAbs và m_rAbs+1
    double m_step = 1.0;     // số mẫu nguồn đọc cho mỗi mẫu ra
    double m_errUs = 0.0;    // lệch đã lọc (µs), >0 = mẫu tới sớm
    double m_iTerm = 0.0;    // phần tích phân = độ trôi ước lượng (giữ qua các bài)
    bool m_histOk = false;   // có mẫu trước m_rAbs (cho nội suy)
    bool m_draining = false; // VLC đã báo hết bài: hết mẫu sau đó không phải "hụt"
    std::atomic<int> m_driftPpm{0};
    QVector<Event> m_events;
};

// QIODevice mà QAudioSink kéo dữ liệu (pull mode). Chạy trên thread ra loa.
class BridgeSource : public QIODevice
{
    Q_OBJECT
public:
    BridgeSource(PcmBridge *bridge, QObject *parent = nullptr);
    void setFormat(const QAudioFormat &f, qint64 sinkBufferBytes);
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override;

protected:
    qint64 readData(char *data, qint64 maxlen) override;
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    PcmBridge *m_bridge;
    QAudioFormat m_fmt;
    qint64 m_sinkBytes = 0;
    QVector<float> m_tmp;
};

// Giữ QAudioSink. Sống trên thread riêng (ưu tiên cao) để UI bận vẽ video nặng không
// làm rè tiếng.
class AudioOutput : public QObject
{
    Q_OBJECT
public:
    static constexpr int kSinkBufferMs = 120; // đệm của card: dài hơn = khó rè, pause trễ hơn

    explicit AudioOutput(PcmBridge *bridge, QObject *parent = nullptr);
    ~AudioOutput() override;

    // Gọi TRÊN thread của object này. Trả về định dạng đã mở (invalid nếu lỗi).
    QAudioFormat openDevice(const QAudioDevice &dev, QString *errorOut);
    void closeDevice();

signals:
    void deviceFailed(const QString &message); // card báo lỗi giữa chừng (rút ra...)

private:
    PcmBridge *m_bridge;
    QAudioSink *m_sink = nullptr;
    BridgeSource *m_src = nullptr;
    QString m_name;
};
