#include "spectrum_analyzer.h"

#include <QtGlobal>
#include <cmath>

#include "kiss_fft.h"

SpectrumAnalyzer::SpectrumAnalyzer()
{
    m_cfg = kiss_fft_alloc(N, 0, nullptr, nullptr);
    m_ring.resize(N);
    m_ring.fill(0.0f);
}

SpectrumAnalyzer::~SpectrumAnalyzer()
{
    kiss_fft_free(m_cfg);
}

void SpectrumAnalyzer::reset()
{
    QMutexLocker lk(&m_mutex);
    m_ring.fill(0.0f);
    m_writePos = 0;
    m_filled = false;
    m_smooth.clear();
}

void SpectrumAnalyzer::setSampleRate(int hz)
{
    if (hz > 0)
        m_sampleRate = hz;
}

void SpectrumAnalyzer::pushInterleavedS16(const qint16 *samples, int frameCount, int channels)
{
    if (!samples || frameCount <= 0 || channels <= 0)
        return;
    QMutexLocker lk(&m_mutex);
    for (int f = 0; f < frameCount; ++f) {
        // trộn về mono
        int acc = 0;
        for (int c = 0; c < channels; ++c)
            acc += samples[f * channels + c];
        m_ring[m_writePos] = float(acc) / (channels * 32768.0f);
        if (++m_writePos >= N) {
            m_writePos = 0;
            m_filled = true;
        }
    }
}

QVector<float> SpectrumAnalyzer::bars(int nBars)
{
    QVector<float> in(N);
    {
        QMutexLocker lk(&m_mutex);
        // đọc ring theo thứ tự thời gian (bắt đầu từ writePos)
        for (int i = 0; i < N; ++i)
            in[i] = m_ring[(m_writePos + i) % N];
    }

    // cửa sổ Hann
    QVector<kiss_fft_cpx> cin(N), cout(N);
    for (int i = 0; i < N; ++i) {
        const float w = 0.5f * (1.0f - std::cos(2.0f * float(M_PI) * i / (N - 1)));
        cin[i].r = in[i] * w;
        cin[i].i = 0.0f;
    }
    kiss_fft(m_cfg, cin.data(), cout.data());

    // biên độ nửa phổ đầu, CHUẨN HOÁ theo N -> ~biên độ sóng sin (0..1 khi full-scale)
    const int half = N / 2;
    QVector<float> mag(half);
    const float norm = 2.0f / float(N);
    for (int i = 0; i < half; ++i)
        mag[i] = std::sqrt(cout[i].r * cout[i].r + cout[i].i * cout[i].i) * norm;

    // Chia dải theo thang LOG TẦN SỐ thực (Hz), không theo chỉ số bin. Mỗi bar =
    // 1 khoảng [f0,f1) tăng theo cấp số nhân từ kFMin tới kFMax (hoặc Nyquist).
    const double sr = m_sampleRate > 0 ? m_sampleRate : 44100;
    const double fMax = qMin(kFMax, sr * 0.5);
    const double fMin = qMin(kFMin, fMax * 0.5);
    const double ratio = fMax / fMin;
    const double binPerHz = double(N) / sr;

    QVector<float> out(nBars, 0.0f);
    for (int b = 0; b < nBars; ++b) {
        const double f0 = fMin * std::pow(ratio, double(b) / nBars);
        const double f1 = fMin * std::pow(ratio, double(b + 1) / nBars);
        const double bin0 = f0 * binPerHz;
        const double bin1 = f1 * binPerHz;

        float m = 0.0f;
        if (bin1 - bin0 >= 1.0) {
            // dải rộng >= 1 bin -> lấy đỉnh trong khoảng
            int lo = qBound(1, int(std::floor(bin0)), half - 1);
            int hi = qBound(lo + 1, int(std::ceil(bin1)), half);
            for (int i = lo; i < hi; ++i)
                m = qMax(m, mag[i]);
        } else {
            // dải hẹp hơn 1 bin (thường ở dải trầm) -> NỘI SUY tuyến tính, không
            // để nhiều bar dồn về cùng 1 bin gây "phẳng lì" ở các cột đầu.
            const double c = (bin0 + bin1) * 0.5;
            const int i0 = qBound(1, int(std::floor(c)), half - 2);
            const float frac = float(c - i0);
            m = mag[i0] * (1.0f - frac) + mag[i0 + 1] * frac;
        }

        // nén dB: -60 dB -> 0, 0 dB -> 1
        float db = 20.0f * std::log10(m + 1e-6f);
        float v = (db + 60.0f) / 60.0f;
        // nâng nhẹ dải cao cho cân mắt (bù năng lượng nhạc dồn ở dải thấp)
        v *= 0.9f + 0.5f * float(b) / float(qMax(1, nBars - 1));
        out[b] = qBound(0.0f, v, 1.0f);
    }

    // làm mượt theo thời gian (giảm giật)
    if (m_smooth.size() != nBars)
        m_smooth = out;
    for (int b = 0; b < nBars; ++b) {
        const float target = out[b];
        float &s = m_smooth[b];
        s = target > s ? target : (s * 0.82f + target * 0.18f);
        out[b] = s;
    }
    return out;
}
