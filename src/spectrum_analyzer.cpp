#include "spectrum_analyzer.h"

#include <QtGlobal>
#include <chrono>
#include <cmath>

#include "kiss_fft.h"

SpectrumAnalyzer::SpectrumAnalyzer()
{
    m_cfg = kiss_fft_alloc(N, 0, nullptr, nullptr);
    m_ring.resize(kCap);
    m_ring.fill(0.0f);
    m_window.resize(N);
    for (int i = 0; i < N; ++i)
        m_window[i] = 0.5f * (1.0f - std::cos(2.0f * float(M_PI) * i / (N - 1)));
}

SpectrumAnalyzer::~SpectrumAnalyzer()
{
    kiss_fft_free(m_cfg);
}

qint64 SpectrumAnalyzer::nowUs()
{
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

void SpectrumAnalyzer::reset()
{
    QMutexLocker lk(&m_mutex);
    m_ring.fill(0.0f);
    m_wAbs = 0;
    m_hasMark = false;
    m_smooth.clear();
    m_lvW = 0;
}

void SpectrumAnalyzer::setSampleRate(int hz)
{
    if (hz <= 0)
        return;
    QMutexLocker lk(&m_mutex);
    if (hz == m_sampleRate)
        return;
    m_sampleRate = hz;
    m_ring.fill(0.0f);
    m_wAbs = 0;
    m_hasMark = false;
}

void SpectrumAnalyzer::pushMono(const float *samples, int frameCount, qint64 heardAtUs)
{
    if (!samples || frameCount <= 0)
        return;
    QMutexLocker lk(&m_mutex);
    m_markAbs = m_wAbs;
    m_markUs = heardAtUs;
    m_hasMark = true;
    for (int f = 0; f < frameCount; ++f)
        m_ring[int((m_wAbs + quint64(f)) & quint64(kCap - 1))] = samples[f];
    m_wAbs += quint64(frameCount);
}

void SpectrumAnalyzer::pushLevels(float rmsL, float rmsR, qint64 heardAtUs)
{
    QMutexLocker lk(&m_mutex);
    m_lv[m_lvW % kLv] = Level{heardAtUs, rmsL, rmsR};
    ++m_lvW;
}

void SpectrumAnalyzer::levels(float &l, float &r)
{
    l = r = 0.0f;
    const qint64 now = nowUs() - m_offsetUs.load();
    QMutexLocker lk(&m_mutex);
    // khối MỚI NHẤT đã bắt đầu kêu (us <= now); quá 300 ms không có -> im
    const int n = qMin(m_lvW, kLv);
    qint64 best = -1;
    for (int k = 1; k <= n; ++k) {
        const Level &v = m_lv[(m_lvW - k) % kLv];
        if (v.us <= now && v.us > best) {
            best = v.us;
            l = v.l;
            r = v.r;
            break; // ghi theo thứ tự thời gian -> khối đầu tiên thoả là mới nhất
        }
    }
    if (best < 0 || now - best > 300000)
        l = r = 0.0f;
}

QVector<float> SpectrumAnalyzer::bars(int nBars)
{
    QVector<float> in(N, 0.0f);
    double sr = 48000;
    {
        QMutexLocker lk(&m_mutex);
        sr = m_sampleRate > 0 ? m_sampleRate : 48000;
        if (m_hasMark && m_wAbs > 0) {
            // mẫu đang kêu ĐÚNG LÚC NÀY (đã trừ bù lệch người dùng chỉnh)
            const qint64 dtUs = nowUs() - m_markUs - m_offsetUs.load();
            const qint64 target = qint64(m_markAbs) + qint64(double(dtUs) * sr / 1e6);
            const qint64 newest = qint64(m_wAbs);
            const qint64 oldest = qMax<qint64>(0, newest - kCap);
            // Card ngừng kéo mẫu (pause hệ thống / rút card) lâu hơn 1/4 giây -> coi như im.
            if (target - newest <= qint64(sr / 4)) {
                qint64 s = target - N / 2; // tâm cửa sổ = bây giờ
                s = qMin(s, newest - N);
                // KHÔNG kéo s lên 'oldest': phần trước mẫu cũ nhất là im lặng (mới mở
                // app), còn kéo lên thì sẽ vẽ trước đoạn nhạc CHƯA kêu.
                for (int i = 0; i < N; ++i) {
                    const qint64 a = s + i;
                    if (a >= oldest && a < newest)
                        in[i] = m_ring[int(quint64(a) & quint64(kCap - 1))];
                }
            }
        }
    }

    // cửa sổ Hann
    QVector<kiss_fft_cpx> cin(N), cout(N);
    for (int i = 0; i < N; ++i) {
        cin[i].r = in[i] * m_window[i];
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
        // lên tức thì, xuống nhanh hơn bản cũ (0.82 -> 0.70 mỗi khung ~33 ms)
        s = target > s ? target : (s * 0.70f + target * 0.30f);
        out[b] = s;
    }
    return out;
}
