// Phổ tần cho trang Âm thanh. Bản 0.8: nhận ĐÚNG các mẫu đang đưa ra card (mono,
// trước âm lượng) kèm GIỜ chúng sẽ kêu. Khi vẽ, lấy cửa sổ FFT có TÂM tại "mẫu đang
// kêu lúc này" (trừ thêm độ lệch người dùng chỉnh) -> phổ khớp tiếng, không trôi.
// pushMono() chạy trên thread ra loa, bars() trên thread UI -> có khoá.
#pragma once

#include <QMutex>
#include <QVector>

#include <atomic>

typedef struct kiss_fft_state *kiss_fft_cfg;

class SpectrumAnalyzer
{
public:
    SpectrumAnalyzer();
    ~SpectrumAnalyzer();

    // Đồng hồ đơn điệu (µs) dùng chung giữa nơi đẩy mẫu và nơi vẽ.
    static qint64 nowUs();

    // heardAtUs = giờ (theo nowUs) mà mẫu đầu tiên của khối sẽ kêu ở loa.
    void pushMono(const float *samples, int frameCount, qint64 heardAtUs);
    // Mức to TRÁI/PHẢI (RMS 0..1, SAU âm lượng = đúng cái đang nghe) của 1 khối,
    // cho kiểu "Đồng hồ VU". Cùng thread với pushMono.
    void pushLevels(float rmsL, float rmsR, qint64 heardAtUs);
    // Mức đang kêu lúc này (đã trừ bù lệch). Không có tiếng gần đây -> 0.
    void levels(float &l, float &r);
    void reset();
    void setSampleRate(int hz); // = tần số card; đổi tần số thì xoá lịch sử
    // Bù lệch thêm (ms): >0 = phổ chậm lại (loa Bluetooth / card có độ trễ lớn).
    void setOffsetMs(int ms) { m_offsetUs.store(qint64(ms) * 1000); }

    // Trả nBars giá trị 0..1: chia dải theo thang LOG tần số (Hz), nén dB, làm mượt.
    // Gọi trên thread UI.
    QVector<float> bars(int nBars);

    // Dải tần hiển thị — widget dùng CHUNG để đặt nhãn Hz cho khớp cột.
    static constexpr double kFMin = 30.0;
    static constexpr double kFMax = 20000.0;

private:
    static constexpr int N = 2048;       // ~43 ms @48k (đủ cho mắt, nhẹ một nửa); tâm cửa sổ đặt đúng "bây giờ"
    static constexpr int kCap = 1 << 17; // ~2,7 s lịch sử @48k (đủ cho bù lệch tới ±1 s)
    kiss_fft_cfg m_cfg = nullptr;
    QVector<float> m_ring; // kCap mẫu mono mới nhất
    quint64 m_wAbs = 0;    // tổng số mẫu đã nhận
    quint64 m_markAbs = 0; // mốc: mẫu số m_markAbs kêu lúc m_markUs
    qint64 m_markUs = 0;
    bool m_hasMark = false;
    int m_sampleRate = 48000;
    std::atomic<qint64> m_offsetUs{0};
    QMutex m_mutex;
    QVector<float> m_smooth; // trạng thái làm mượt theo thời gian
    QVector<float> m_window; // cửa sổ Hann tính sẵn

    struct Level { qint64 us; float l, r; };
    static constexpr int kLv = 128; // ~ vài giây khối gần nhất
    Level m_lv[kLv] = {};
    int m_lvW = 0; // số khối đã ghi (vòng)
};
