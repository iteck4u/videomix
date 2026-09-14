// Nhận PCM S16 (interleaved) từ luồng audio, giữ N mẫu gần nhất, và tính phổ tần
// bằng KissFFT khi UI cần vẽ. Push chạy trên thread audio -> có khoá.
#pragma once

#include <QMutex>
#include <QVector>

typedef struct kiss_fft_state *kiss_fft_cfg;

class SpectrumAnalyzer
{
public:
    SpectrumAnalyzer();
    ~SpectrumAnalyzer();

    void pushInterleavedS16(const qint16 *samples, int frameCount, int channels);
    void reset();
    void setSampleRate(int hz); // để map bin FFT -> Hz đúng (mặc định 44100, khớp AudioEngine)

    // Trả nBars giá trị 0..1: chia dải theo thang LOG tần số (Hz), nén dB, làm mượt.
    // Gọi trên thread UI.
    QVector<float> bars(int nBars);

    // Dải tần hiển thị — widget dùng CHUNG để đặt nhãn Hz cho khớp cột.
    static constexpr double kFMin = 30.0;
    static constexpr double kFMax = 20000.0;

private:
    static constexpr int N = 4096; // ~93ms @44.1k -> đủ phân giải dải trầm cho thang log
    kiss_fft_cfg m_cfg = nullptr;
    QVector<float> m_ring;   // N mẫu mono mới nhất
    int m_writePos = 0;
    bool m_filled = false;
    int m_sampleRate = 44100;
    QMutex m_mutex;
    QVector<float> m_smooth; // trạng thái làm mượt theo thời gian
};
