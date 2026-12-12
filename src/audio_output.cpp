#include "audio_output.h"

#include "spectrum_analyzer.h"

#include <QCoreApplication>
#include <QAudioSink>
#include <QDateTime>
#include <QElapsedTimer>

#include <cmath>
#include <cstring>

#include <vlc/vlc.h>

namespace {
// Lúc BẮT ĐẦU một đoạn (sau tua, đổi bài, pause, hụt dữ liệu): canh chính xác.
constexpr qint64 kStartEarlyUs = 2000;   // khối tới sớm hơn 2 ms -> chèn im lặng chờ đúng giờ
constexpr qint64 kStartLateUs = 80000;   // trễ hơn 80 ms -> bỏ bớt cho kịp
// Đang phát liền mạch: chỉ sửa khi lệch rất nhiều, tránh chèn/bỏ mẫu vì sai số đo nhỏ.
// Trôi đồng hồ đã có bộ bù mượt lo, nên chỉ còn bắt các cú nhảy thật (VLC đổi giờ...).
constexpr qint64 kLockedTolUs = 250000;
// Bộ bù trôi: P + I trên lệch đã lọc. 20 ms lệch -> đọc nhanh/chậm 0,1 %.
constexpr double kCtlTauS = 1.0;     // lọc nhiễu đo (đệm card kéo theo cục)
constexpr double kCtlKp = 0.05;      // 1/s
constexpr double kCtlKi = 0.0025;    // 1/s^2
constexpr double kCtlMaxI = 0.004;   // trôi tối đa coi là thật: 4000 phần triệu
constexpr double kCtlMaxDev = 0.005; // bước đọc tối đa lệch 0,5 % (~9 cent, không nghe ra)
constexpr int kMaxEvents = 256;

inline float clamp1(float v) { return v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v); }
} // namespace

// ============================================================== PcmBridge ====

PcmBridge::PcmBridge(SpectrumAnalyzer *spec) : m_spec(spec)
{
    configure(48000);
}

void PcmBridge::configure(int rate)
{
    if (rate <= 0)
        rate = 48000;
    {
        QMutexLocker lk(&m_mutex);
        m_rate.store(rate);
        m_cap = quint64(rate) * 5; // 5 giây: VLC không bao giờ đưa trước quá ~3 giây
        m_ring.fill(0, int(m_cap * 2));
        m_wAbs = m_rAbs = 0;
        m_chunks.clear();
        m_paused = false;
        m_fadeOutLeft = 0;
        m_tailLeft = 0;
        m_fadeInPos = 0;
        m_locked = false;
        m_frac = 0.0;
        m_step = 1.0;
        m_errUs = 0.0;
        m_iTerm = 0.0;
        m_histOk = false;
        m_draining = false;
        m_driftPpm.store(0);
        m_drained.wakeAll();
    }
    if (m_spec)
        m_spec->setSampleRate(rate);
}

void PcmBridge::push(const qint16 *lr, int frames, qint64 ptsUs)
{
    if (!lr || frames <= 0)
        return;
    QMutexLocker lk(&m_mutex);
    if (m_cap == 0)
        return;
    const quint64 freeFrames = m_cap - (m_wAbs - m_rAbs);
    if (quint64(frames) > freeFrames)
        frames = int(freeFrames); // card không kéo (rút ra / lỗi): bỏ phần tràn, không chặn VLC
    if (frames <= 0)
        return;
    m_draining = false;
    m_chunks.push_back({m_wAbs, ptsUs});
    qint16 *ring = m_ring.data();
    for (int f = 0; f < frames; ++f) {
        const quint64 idx = ((m_wAbs + quint64(f)) % m_cap) * 2;
        ring[idx] = lr[f * 2];
        ring[idx + 1] = lr[f * 2 + 1];
    }
    m_wAbs += quint64(frames);
}

void PcmBridge::cutLocked()
{
    // Cắt ngang sóng đang kêu nghe như 'bụp': giữ lại tối đa 5 ms mẫu cũ, phát
    // ngay với âm lượng giảm dần về 0, bỏ phần còn lại.
    const quint64 avail = m_wAbs - m_rAbs;
    const quint64 declick = quint64(qMax(1, m_rate.load() / 200));
    const quint64 keep = (m_paused || m_tailLeft > 0) ? 0 : qMin(avail, declick);
    m_wAbs = m_rAbs + keep;
    m_tailLeft = int(keep);
    m_fadeOutLeft = int(keep);
    m_chunks.clear();
    m_locked = false;
    m_fadeInPos = 0;
    m_frac = 0.0;
    m_histOk = false;
    m_draining = false;
    m_drained.wakeAll();
}

void PcmBridge::flush()
{
    QMutexLocker lk(&m_mutex);
    cutLocked();
}

void PcmBridge::clear()
{
    QMutexLocker lk(&m_mutex);
    cutLocked();
    m_paused = false;
}

void PcmBridge::pause(qint64 dateUs)
{
    QMutexLocker lk(&m_mutex);
    if (m_paused)
        return;
    m_paused = true;
    m_pauseDate = dateUs;
    m_fadeOutLeft = qMax(1, m_rate.load() / 200); // 5 ms
}

void PcmBridge::resume(qint64 dateUs)
{
    QMutexLocker lk(&m_mutex);
    if (!m_paused)
        return;
    // Mẫu còn trong bộ đệm mang pts của "trước khi pause": dời đúng bằng thời gian
    // đã pause, như VLC làm với đồng hồ của nó -> phát tiếp liền, không mất đoạn nào.
    const qint64 shift = dateUs - m_pauseDate;
    if (shift > 0)
        for (Chunk &c : m_chunks)
            c.pts += shift;
    m_paused = false;
    m_fadeOutLeft = 0;
    m_locked = false;
    m_fadeInPos = 0;
    m_frac = 0.0;
}

void PcmBridge::drain()
{
    QMutexLocker lk(&m_mutex);
    m_draining = true;
    const int rate = qMax(1, m_rate.load());
    const qint64 pendingMs = qint64(m_wAbs - m_rAbs) * 1000 / rate;
    const qint64 limitMs = qMin<qint64>(6000, pendingMs + 1500);
    QElapsedTimer t;
    t.start();
    while (m_wAbs > m_rAbs && !m_abort.load() && t.elapsed() < limitMs)
        m_drained.wait(&m_mutex, 50);
}

void PcmBridge::setAbort(bool on)
{
    m_abort.store(on);
    if (on) {
        QMutexLocker lk(&m_mutex);
        m_drained.wakeAll();
    }
}

void PcmBridge::setGain(float g, bool immediate)
{
    m_gainTarget.store(g);
    if (immediate) {
        QMutexLocker lk(&m_mutex);
        m_gainCur = g;
    }
}

qint64 PcmBridge::headPtsLocked()
{
    while (m_chunks.size() > 1 && m_chunks[1].start <= m_rAbs)
        m_chunks.pop_front();
    if (m_chunks.empty())
        return 0;
    const Chunk &c = m_chunks.front();
    const qint64 off = m_rAbs > c.start ? qint64(m_rAbs - c.start) : 0;
    return c.pts + off * 1000000 / qMax(1, m_rate.load());
}

void PcmBridge::logLocked(EventKind k, qint64 valueUs)
{
    if (m_events.size() >= kMaxEvents)
        m_events.remove(0, m_events.size() - kMaxEvents + 1);
    const int rate = qMax(1, m_rate.load());
    m_events.push_back({QDateTime::currentMSecsSinceEpoch(), k, valueUs,
                        int(qint64(m_wAbs - m_rAbs) * 1000 / rate)});
}

QVector<PcmBridge::Event> PcmBridge::takeEvents()
{
    QMutexLocker lk(&m_mutex);
    QVector<Event> e;
    e.swap(m_events);
    return e;
}

void PcmBridge::ctlUpdateLocked(qint64 dUs, int frames, int rate)
{
    const double dt = double(frames) / double(rate);
    m_errUs += qMin(1.0, dt / kCtlTauS) * (double(dUs) - m_errUs);
    const double e = m_errUs / 1e6;
    m_iTerm = qBound(-kCtlMaxI, m_iTerm + kCtlKi * e * dt, kCtlMaxI);
    m_step = 1.0 - qBound(-kCtlMaxDev, kCtlKp * e + m_iTerm, kCtlMaxDev);
    m_driftPpm.store(int(std::lround(m_iTerm * 1e6)));
}

void PcmBridge::pull(float *out, int frames, qint64 targetPtsUs, qint64 heardAtUs)
{
    if (!out || frames <= 0)
        return;
    if (m_mono.size() < frames)
        m_mono.resize(frames);
    float *mono = m_mono.data();
    int produced = 0;

    {
        QMutexLocker lk(&m_mutex);
        const int rate = qMax(1, m_rate.load());
        const int declick = qMax(1, rate / 200); // 5 ms
        const float gStart = m_gainCur;
        const float gTarget = m_gainTarget.load();
        const float gStep = (gTarget - gStart) / float(frames);
        const qint16 *ring = m_ring.constData();

        auto silence = [&](int n) {
            for (int i = 0; i < n; ++i) {
                out[(produced + i) * 2] = 0.0f;
                out[(produced + i) * 2 + 1] = 0.0f;
                mono[produced + i] = 0.0f;
            }
            produced += n;
        };
        // fadeOut: true = đang pause, phát nốt vài ms còn lại với âm lượng giảm về 0
        auto copy = [&](int n, bool fadeOut) {
            for (int i = 0; i < n; ++i) {
                const quint64 idx = (m_rAbs % m_cap) * 2;
                const float l = ring[idx] / 32768.0f;
                const float r = ring[idx + 1] / 32768.0f;
                mono[produced] = (l + r) * 0.5f; // phổ lấy TRƯỚC âm lượng (như bản cũ)
                float g = gStart + gStep * float(produced + 1);
                if (m_fadeInPos >= 0) {
                    g *= float(m_fadeInPos) / float(declick);
                    if (++m_fadeInPos >= declick)
                        m_fadeInPos = -1;
                }
                if (fadeOut) {
                    g *= float(m_fadeOutLeft) / float(declick);
                    --m_fadeOutLeft;
                }
                out[produced * 2] = clamp1(l * g);
                out[produced * 2 + 1] = clamp1(r * g);
                ++m_rAbs;
                ++produced;
            }
            if (n > 0) {
                m_frac = 0.0;
                m_histOk = true;
            }
        };
        // Phát liền mạch, đọc với bước m_step (gần 1) + nội suy Hermite 4 điểm.
        // Dừng khi đủ khung hoặc còn < 3 mẫu phía trước.
        auto copyRes = [&](int maxOut) {
            const int end = produced + maxOut;
            while (produced < end && m_wAbs - m_rAbs >= 3) {
                const quint64 i1 = m_rAbs % m_cap;
                const quint64 i0 = m_histOk ? (m_rAbs + m_cap - 1) % m_cap : i1;
                const quint64 i2 = (m_rAbs + 1) % m_cap;
                const quint64 i3 = (m_rAbs + 2) % m_cap;
                const float t = float(m_frac);
                auto herm = [t](float y0, float y1, float y2, float y3) {
                    const float c1 = 0.5f * (y2 - y0);
                    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
                    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                    return ((c3 * t + c2) * t + c1) * t + y1;
                };
                const float l = herm(ring[i0 * 2], ring[i1 * 2], ring[i2 * 2], ring[i3 * 2]) / 32768.0f;
                const float r = herm(ring[i0 * 2 + 1], ring[i1 * 2 + 1], ring[i2 * 2 + 1], ring[i3 * 2 + 1]) / 32768.0f;
                mono[produced] = (l + r) * 0.5f;
                float g = gStart + gStep * float(produced + 1);
                if (m_fadeInPos >= 0) {
                    g *= float(m_fadeInPos) / float(declick);
                    if (++m_fadeInPos >= declick)
                        m_fadeInPos = -1;
                }
                out[produced * 2] = clamp1(l * g);
                out[produced * 2 + 1] = clamp1(r * g);
                ++produced;
                m_frac += m_step;
                while (m_frac >= 1.0) {
                    m_frac -= 1.0;
                    ++m_rAbs;
                    m_histOk = true;
                }
            }
        };
        bool ctlDone = false;

        if (m_paused) {
            const qint64 avail = qint64(m_wAbs - m_rAbs);
            const int n = int(qMin<qint64>(frames, qMin<qint64>(m_fadeOutLeft, avail)));
            if (n > 0)
                copy(n, true);
            silence(frames - produced);
        } else {
            while (produced < frames) {
                const int rest = frames - produced;
                const qint64 avail = qint64(m_wAbs - m_rAbs);
                if (m_tailLeft > 0) { // đuôi 5 ms của đoạn vừa bị cắt: phát ngay, nhỏ dần
                    const int n = int(qMin<qint64>(qMin<qint64>(rest, m_tailLeft), avail));
                    m_fadeInPos = -1; // đuôi chỉ nhỏ dần, không vuốt vào
                    if (n > 0)
                        copy(n, true);
                    m_tailLeft = n > 0 ? m_tailLeft - n : 0;
                    m_fadeInPos = 0;
                    continue;
                }
                if (avail <= 0) { // hết dữ liệu (dừng, chờ VLC, hoặc hụt)
                    if (m_locked && !m_draining)
                        logLocked(EventKind::Underrun, 0);
                    silence(rest);
                    m_locked = false;
                    m_fadeInPos = 0;
                    break;
                }
                const qint64 tgt = targetPtsUs + qint64(produced) * 1000000 / rate;
                const qint64 d = headPtsLocked() - tgt; // >0: tới sớm, <0: trễ
                const qint64 early = m_locked ? kLockedTolUs : kStartEarlyUs;
                const qint64 late = m_locked ? kLockedTolUs : kStartLateUs;
                if (m_locked && (d > early || d < -late)) {
                    logLocked(d > 0 ? EventKind::ResyncEarly : EventKind::ResyncLate, d);
                    // đang phát liền mà phải chèn im / bỏ bớt: vuốt nhỏ 5 ms trước rồi
                    // mới sửa, không cắt ngang sóng
                    m_tailLeft = m_fadeOutLeft = int(qMin<qint64>(declick, avail));
                    m_locked = false;
                    continue;
                }
                if (d > early) {
                    const int n = int(qBound<qint64>(qint64(1), d * rate / 1000000, qint64(rest)));
                    silence(n);
                    m_locked = false;
                    m_fadeInPos = 0;
                    continue;
                }
                if (d < -late) {
                    const qint64 skip = qBound<qint64>(qint64(1), (-d) * rate / 1000000, avail);
                    m_rAbs += quint64(skip);
                    m_locked = false;
                    m_fadeInPos = 0;
                    continue;
                }
                if (!m_locked)
                    m_errUs = double(d); // bắt đầu đoạn mới: lấy lệch hiện tại làm gốc
                m_locked = true;
                if (!ctlDone) {
                    ctlUpdateLocked(d, frames, rate);
                    ctlDone = true;
                }
                if (avail >= 4)
                    copyRes(rest);
                else
                    copy(int(qMin<qint64>(rest, avail)), false);
            }
        }
        m_gainCur = gTarget;
        m_drained.wakeAll();
    }

    if (m_spec) {
        m_spec->pushMono(mono, frames, heardAtUs);
        // mức to L/R sau âm lượng cho "Đồng hồ VU" (rẻ: 1 vòng cộng)
        double sl = 0.0, sr = 0.0;
        for (int i = 0; i < frames; ++i) {
            sl += double(out[i * 2]) * out[i * 2];
            sr += double(out[i * 2 + 1]) * out[i * 2 + 1];
        }
        m_spec->pushLevels(float(std::sqrt(sl / frames)), float(std::sqrt(sr / frames)), heardAtUs);
    }
}

// ============================================================ BridgeSource ===

BridgeSource::BridgeSource(PcmBridge *bridge, QObject *parent) : QIODevice(parent), m_bridge(bridge) {}

void BridgeSource::setFormat(const QAudioFormat &f, qint64 sinkBufferBytes)
{
    m_fmt = f;
    m_sinkBytes = sinkBufferBytes;
}

qint64 BridgeSource::bytesAvailable() const
{
    // Luồng "vô tận": luôn có dữ liệu (thiếu thì là im lặng) -> card không bao giờ
    // rơi vào Idle/underrun vì nguồn báo hết.
    return (qint64(1) << 24) + QIODevice::bytesAvailable();
}

qint64 BridgeSource::readData(char *data, qint64 maxlen)
{
    const int bpf = m_fmt.bytesPerFrame();
    const int rate = m_fmt.sampleRate();
    if (bpf <= 0 || rate <= 0)
        return 0;
    const int frames = int(maxlen / bpf);
    if (frames <= 0)
        return 0;

    // Phần đã nằm trong đệm của card nhưng chưa kêu: khung đầu của lần đọc này sẽ
    // kêu sau chừng ấy thời gian.
    const qint64 queuedBytes = qMax<qint64>(0, m_sinkBytes - qint64(frames) * bpf);
    const qint64 queuedUs = queuedBytes / bpf * 1000000 / rate;

    if (m_tmp.size() < frames * 2)
        m_tmp.resize(frames * 2);
    m_bridge->pull(m_tmp.data(), frames, libvlc_clock() + queuedUs, SpectrumAnalyzer::nowUs() + queuedUs);

    // stereo float -> định dạng của card
    const float *src = m_tmp.constData();
    const int ch = m_fmt.channelCount();
    const QAudioFormat::SampleFormat sf = m_fmt.sampleFormat();
    const int bps = m_fmt.bytesPerSample();
    char *p = data;
    for (int f = 0; f < frames; ++f) {
        const float l = src[f * 2], r = src[f * 2 + 1];
        for (int c = 0; c < ch; ++c) {
            const float v = ch == 1 ? (l + r) * 0.5f : (c == 0 ? l : (c == 1 ? r : 0.0f));
            switch (sf) {
            case QAudioFormat::UInt8: {
                const quint8 s = quint8(qBound(0, int(std::lround(v * 127.0f)) + 128, 255));
                std::memcpy(p, &s, 1);
                break;
            }
            case QAudioFormat::Int16: {
                const qint16 s = qint16(qBound(-32768, int(std::lround(v * 32767.0f)), 32767));
                std::memcpy(p, &s, 2);
                break;
            }
            case QAudioFormat::Int32: {
                const qint32 s = qint32(qBound(-2147483647.0, std::round(double(v) * 2147483647.0), 2147483647.0));
                std::memcpy(p, &s, 4);
                break;
            }
            case QAudioFormat::Float:
                std::memcpy(p, &v, 4);
                break;
            default:
                std::memset(p, 0, size_t(bps));
                break;
            }
            p += bps;
        }
    }
    return qint64(frames) * bpf;
}

// ============================================================= AudioOutput ===

AudioOutput::AudioOutput(PcmBridge *bridge, QObject *parent) : QObject(parent), m_bridge(bridge) {}

AudioOutput::~AudioOutput()
{
    closeDevice();
}

void AudioOutput::closeDevice()
{
    if (m_sink) {
        disconnect(m_sink, nullptr, this, nullptr);
        m_sink->stop();
        delete m_sink;
        m_sink = nullptr;
    }
    if (m_src) {
        m_src->close();
        delete m_src;
        m_src = nullptr;
    }
}

QAudioFormat AudioOutput::openDevice(const QAudioDevice &dev, QString *errorOut)
{
    closeDevice();
    if (dev.isNull()) {
        if (errorOut)
            *errorOut = QCoreApplication::translate("AudioOutput", "Máy không có card âm thanh nào để phát.");
        return {};
    }
    m_name = dev.description();

    const QAudioFormat pref = dev.preferredFormat();
    int rate = pref.sampleRate();
    if (rate < 8000 || rate > 192000)
        rate = 48000;
    auto mk = [rate](int ch, QAudioFormat::SampleFormat sf) {
        QAudioFormat f;
        f.setSampleRate(rate);
        f.setChannelCount(ch);
        f.setSampleFormat(sf);
        return f;
    };
    // Ưu tiên stereo ở tần số GỐC của card (không để hệ điều hành đổi tần số lần nữa).
    QList<QAudioFormat> cand{mk(2, QAudioFormat::Int16), mk(2, QAudioFormat::Float), mk(2, QAudioFormat::Int32)};
    if (pref.channelCount() > 0 && pref.channelCount() != 2)
        cand << mk(pref.channelCount(), QAudioFormat::Float) << mk(pref.channelCount(), QAudioFormat::Int16);
    cand << pref;
    QAudioFormat fmt;
    for (const QAudioFormat &f : cand)
        if (f.isValid() && dev.isFormatSupported(f)) {
            fmt = f;
            break;
        }
    if (!fmt.isValid())
        fmt = pref;
    if (!fmt.isValid() || fmt.sampleRate() <= 0) {
        if (errorOut)
            *errorOut = QCoreApplication::translate("AudioOutput", "Card \"%1\" không báo định dạng phát được.").arg(m_name);
        return {};
    }

    if (m_bridge->rate() != fmt.sampleRate())
        m_bridge->configure(fmt.sampleRate());

    m_sink = new QAudioSink(dev, fmt, this);
    m_sink->setBufferSize(fmt.bytesForDuration(qint64(kSinkBufferMs) * 1000));
    m_src = new BridgeSource(m_bridge, this);
    m_src->setFormat(fmt, fmt.bytesForDuration(qint64(kSinkBufferMs) * 1000));
    m_src->open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    connect(m_sink, &QAudioSink::stateChanged, this, [this](QtAudio::State st) {
        if (st == QtAudio::StoppedState && m_sink && m_sink->error() != QtAudio::NoError)
            emit deviceFailed(QCoreApplication::translate("AudioOutput", "Card \"%1\" ngừng phát (lỗi %2).")
                                  .arg(m_name)
                                  .arg(int(m_sink->error())));
    });
    m_sink->start(m_src);
    if (m_sink->error() != QtAudio::NoError || m_sink->state() == QtAudio::StoppedState) {
        if (errorOut)
            *errorOut = QCoreApplication::translate("AudioOutput", "Không mở được card \"%1\" (đang bị app khác giữ hoặc vừa rút ra).")
                            .arg(m_name);
        closeDevice();
        return {};
    }
    m_src->setFormat(fmt, m_sink->bufferSize()); // kích thước đệm THẬT sau start()
    return fmt;
}
