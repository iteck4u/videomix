// Xem audio_selftest.h. Ba nhóm:
//  A. PcmBridge: canh giờ (tới sớm / trễ), pause-tiếp tục không mất đoạn, âm lượng,
//     chờ hết bài, tua.
//  B. Phổ: không vẽ trước đoạn chưa kêu, vẽ đúng tần số khi đã kêu.
//  C. Cả đường thật: VLC giải mã file WAV -> PcmBridge -> "card giả" kéo mẫu theo
//     đồng hồ thật. Kiểm độ dài tiếng, tần số, khoảng hở, pause, tua, âm lượng,
//     báo hết bài sau khi đã phát xong đuôi, mở/dừng liên tục không treo.
#include "audio_selftest.h"

#include "audio_engine.h"
#include "audio_output.h"
#include "spectrum_analyzer.h"
#include "track.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QMediaDevices>
#include <QMetaObject>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include <vlc/vlc.h>

#ifndef HTE_APP_DISPLAY_NAME
#define HTE_APP_DISPLAY_NAME "HTE ProPlayer"
#endif
#ifndef HTE_APP_VERSION
#define HTE_APP_VERSION "0.0.0-dev"
#endif

struct AudioSelfTestAccess
{
    static PcmBridge &bridge(AudioEngine &e) { return e.m_bridge; }
    // Bỏ card thật (nếu máy có): chỉ "card giả" của bài test được kéo mẫu.
    static void detachOutput(AudioEngine &e, int rate)
    {
        if (e.m_devices)
            QObject::disconnect(e.m_devices, nullptr, &e, nullptr);
        if (e.m_out && e.m_outThread.isRunning()) {
            AudioOutput *out = e.m_out;
            QMetaObject::invokeMethod(out, [out]() { out->closeDevice(); }, Qt::BlockingQueuedConnection);
        }
        e.m_outOk = false;
        e.m_testNoOutput = true;
        e.m_outBusy = false;
        e.m_vlcRate.store(rate);
        e.m_bridge.configure(rate);
    }
};

namespace {

constexpr int kRate = 48000;
constexpr double kPi = 3.14159265358979323846;

struct Report
{
    QStringList lines;
    int fails = 0;
    void check(bool ok, const QString &name, const QString &detail)
    {
        lines << QStringLiteral("%1  %2  (%3)").arg(ok ? "OK  " : "LOI ", name, detail);
        if (!ok)
            ++fails;
    }
    void note(const QString &s) { lines << QStringLiteral("      %1").arg(s); }
};

qint64 fakeT0() { return qint64(1) << 40; }

std::vector<qint16> stereoRamp(int frames, int startValue = 0)
{
    std::vector<qint16> v(size_t(frames) * 2);
    for (int f = 0; f < frames; ++f)
        v[size_t(f) * 2] = v[size_t(f) * 2 + 1] = qint16((startValue + f) % 30000);
    return v;
}

std::vector<qint16> stereoConst(int frames, qint16 value)
{
    return std::vector<qint16>(size_t(frames) * 2, value);
}

// kéo 'frames' khung, target pts = t; trả kênh trái đã nhân 32768
std::vector<float> pullL(PcmBridge &b, int frames, qint64 targetPts)
{
    std::vector<float> st(size_t(frames) * 2);
    b.pull(st.data(), frames, targetPts, SpectrumAnalyzer::nowUs());
    std::vector<float> l(static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i)
        l[size_t(i)] = st[size_t(i) * 2] * 32768.0f;
    return l;
}

int firstNonZero(const std::vector<float> &v, float thr = 0.5f)
{
    for (size_t i = 0; i < v.size(); ++i)
        if (std::fabs(v[i]) > thr)
            return int(i);
    return -1;
}

// ------------------------------------------------------------------ A ------
void testBridge(Report &r)
{
    SpectrumAnalyzer spec;
    PcmBridge b(&spec);
    b.configure(kRate);
    b.setGain(1.0f, true);
    const qint64 T0 = fakeT0();

    { // A1 tới sớm 100 ms: phải im đúng 100 ms rồi mới kêu
        b.configure(kRate); // làm sạch hẳn (clear() giữ lại 5 ms đuôi để vuốt)
        auto d = stereoConst(4800, 16000);
        b.push(d.data(), 4800, T0 + 100000);
        std::vector<float> all;
        for (int i = 0; i < 20; ++i) {
            auto l = pullL(b, 480, T0 + qint64(i) * 10000);
            all.insert(all.end(), l.begin(), l.end());
        }
        const int on = firstNonZero(all);
        r.check(on >= 4800 && on <= 4800 + 48, "A1 khoi den som 100 ms -> keu dung gio",
                QStringLiteral("bat dau o mau %1, can 4800").arg(on));
    }
    { // A2 trễ 100 ms (quá 80 ms): bỏ đúng 100 ms đầu cho kịp
        b.configure(kRate); // làm sạch hẳn (clear() giữ lại 5 ms đuôi để vuốt)
        auto d = stereoRamp(14400);
        b.push(d.data(), 14400, T0 - 100000);
        auto l = pullL(b, 960, T0);
        const float v = l[600]; // qua 5 ms vuốt vào
        r.check(std::fabs(v - (4800 + 600)) <= 3, "A2 khoi tre 100 ms -> bo dung 100 ms",
                QStringLiteral("mau 600 = %1, can %2").arg(double(v)).arg(4800 + 600));
    }
    { // A3 trễ ít (40 ms) lúc bắt đầu: không bỏ gì
        b.configure(kRate); // làm sạch hẳn (clear() giữ lại 5 ms đuôi để vuốt)
        auto d = stereoRamp(4800);
        b.push(d.data(), 4800, T0 - 40000);
        auto l = pullL(b, 960, T0);
        r.check(std::fabs(l[600] - 600) <= 3, "A3 tre 40 ms -> khong cat",
                QStringLiteral("mau 600 = %1").arg(double(l[600])));
    }
    { // A4 pause 500 ms rồi tiếp: không mất đoạn, không lặp đoạn
        b.configure(kRate); // làm sạch hẳn (clear() giữ lại 5 ms đuôi để vuốt)
        auto d = stereoRamp(24000);
        b.push(d.data(), 24000, T0);
        auto a = pullL(b, 4800, T0); // 100 ms
        const float lastBefore = a.back();
        b.pause(T0 + 100000);
        auto p = pullL(b, 4800, T0 + 100000);
        bool silentAfterFade = true;
        for (int i = 300; i < 4800; ++i)
            if (std::fabs(p[size_t(i)]) > 0.5f)
                silentAfterFade = false;
        r.check(silentAfterFade, "A4a pause -> im sau 5 ms vuot", QStringLiteral("cuoi doan truoc = %1").arg(double(lastBefore)));
        b.resume(T0 + 600000);
        auto c = pullL(b, 4800, T0 + 600000);
        // trước pause đã lấy 4800, lúc pause lấy thêm 240 mẫu (5 ms vuốt) -> tiếp từ
        // mẫu 5040. Mẫu đó đúng giờ ở +605 ms (đã dời 500 ms) nên im thêm 240 mẫu.
        const float expect = 5040 + (1000 - 240);
        r.check(std::fabs(c[1000] - expect) <= 3, "A4b tiep tuc -> lien mach",
                QStringLiteral("mau 1000 = %1, can %2").arg(double(c[1000])).arg(double(expect)));
    }
    { // A5 âm lượng: chuyển dần, không nhảy bậc
        b.configure(kRate); // làm sạch hẳn (clear() giữ lại 5 ms đuôi để vuốt)
        b.setGain(0.0f, true);
        auto d = stereoConst(4800, 16384);
        b.push(d.data(), 4800, T0);
        b.setGain(1.0f);
        auto l = pullL(b, 960, T0);
        bool mono = true;
        for (int i = 300; i < 960; ++i)
            if (l[size_t(i)] + 0.01f < l[size_t(i) - 1])
                mono = false;
        r.check(l[10] < 500 && std::fabs(l[959] - 16384) < 100 && mono, "A5 am luong 0 -> 100% muot",
                QStringLiteral("dau %1, cuoi %2").arg(double(l[10])).arg(double(l[959])));
        b.setGain(1.0f, true);
    }
    { // A6 hết bài: drain() chờ tới khi card kéo hết
        b.configure(kRate); // làm sạch hẳn (clear() giữ lại 5 ms đuôi để vuốt)
        auto d = stereoConst(4800, 1000);
        b.push(d.data(), 4800, T0);
        std::atomic<bool> done{false};
        std::thread th([&]() {
            b.drain();
            done = true;
        });
        int pulledWhenDone = -1, pulled = 0;
        for (int i = 0; i < 30 && !done; ++i) {
            QThread::msleep(10);
            pullL(b, 480, T0 + qint64(pulled) * 1000000 / kRate);
            pulled += 480;
        }
        for (int i = 0; i < 50 && !done; ++i)
            QThread::msleep(10);
        pulledWhenDone = pulled;
        th.join();
        r.check(pulledWhenDone >= 4800, "A6 het bai -> cho phat xong duoi",
                QStringLiteral("da keo %1/4800 mau khi drain() tra ve").arg(pulledWhenDone));
    }
    { // A7 dừng giữa lúc đang chờ hết bài: thoát ngay
        b.configure(kRate); // làm sạch hẳn (clear() giữ lại 5 ms đuôi để vuốt)
        auto d = stereoConst(48000, 1000);
        b.push(d.data(), 48000, T0);
        QElapsedTimer t;
        t.start();
        std::thread th([&]() { b.drain(); });
        QThread::msleep(50);
        b.setAbort(true);
        th.join();
        b.setAbort(false);
        r.check(t.elapsed() < 400, "A7 dung khi dang cho het bai -> khong treo",
                QStringLiteral("%1 ms").arg(t.elapsed()));
    }
    { // A8 tua: bỏ mẫu cũ
        b.configure(kRate); // làm sạch hẳn (clear() giữ lại 5 ms đuôi để vuốt)
        auto d = stereoConst(4800, 1000);
        b.push(d.data(), 4800, T0);
        b.flush();
        auto l = pullL(b, 960, T0);
        // tối đa 5 ms đầu là đuôi cũ đang nhỏ dần, sau đó phải im hẳn
        bool fading = true;
        for (int i = 1; i < 240; ++i)
            if (l[size_t(i)] > l[size_t(i) - 1] + 0.01f)
                fading = false;
        std::vector<float> rest(l.begin() + 240, l.end());
        r.check(fading && l[0] <= 1000.5f && firstNonZero(rest) < 0, "A8 tua -> vuot 5 ms roi bo mau cu",
                QStringLiteral("mau dau %1").arg(double(l[0])));
    }
    // A9 đồng hồ card nhanh / chậm 0,1 % so với đồng hồ máy, bài 20 phút: bộ bù trôi
    // phải kéo lệch về 0 êm, KHÔNG được chèn im / bỏ mẫu (trước đây: nhảy mỗi ~4 phút).
    for (const double drift : {0.001, -0.001}) {
        b.configure(kRate);
        b.takeEvents();
        const int kChunk = 480;
        const qint64 total = qint64(kRate) * 60 * 20;
        std::vector<qint16> buf(size_t(kChunk) * 2);
        qint64 pushed = 0, pulled = 0;
        double phase = 0.0, maxStep = 0.0, prev = 0.0;
        bool first = true;
        std::vector<float> st(size_t(kChunk) * 2);
        while (pulled < total) {
            const qint64 tgt = T0 + qint64(double(pulled) * 1e6 / (kRate * (1.0 + drift)));
            while (T0 + pushed * 1000000 / kRate < tgt + 1000000) { // VLC đưa trước ~1 s theo giờ máy
                for (int i = 0; i < kChunk; ++i) {
                    const qint16 v = qint16(std::lround(8000.0 * std::sin(phase)));
                    phase += 2.0 * 3.14159265358979323846 * 1000.0 / kRate;
                    buf[size_t(i) * 2] = buf[size_t(i) * 2 + 1] = v;
                }
                b.push(buf.data(), kChunk, T0 + pushed * 1000000 / kRate);
                pushed += kChunk;
            }
            b.pull(st.data(), kChunk, tgt, SpectrumAnalyzer::nowUs());
            for (int i = 0; i < kChunk; ++i) {
                const double v = double(st[size_t(i) * 2]) * 32768.0;
                if (!first && pulled > kRate) // bỏ qua giây đầu (vào đoạn)
                    maxStep = std::max(maxStep, std::fabs(v - prev));
                prev = v;
                first = false;
            }
            pulled += kChunk;
        }
        const auto ev = b.takeEvents();
        const int ppm = b.driftPpm();
        const int want = int(std::lround(drift * 1e6));
        // sin 1 kHz biên độ 8000: chênh 2 mẫu liền nhau tối đa ~1047
        r.check(ev.isEmpty() && maxStep < 1100.0 && std::abs(ppm - want) < 150,
                QStringLiteral("A9 card %1 0,1 % -> bu troi em, khong nhay").arg(drift > 0 ? "nhanh" : "cham"),
                QStringLiteral("su kien %1, buoc lon nhat %2, troi uoc %3 ppm (that %4)")
                    .arg(ev.size()).arg(maxStep, 0, 'f', 0).arg(ppm).arg(want));
    }
}

// ------------------------------------------------------------------ B ------
int bandOf(double hz, int nBars)
{
    const double ratio = SpectrumAnalyzer::kFMax / SpectrumAnalyzer::kFMin;
    return int(std::floor(std::log(hz / SpectrumAnalyzer::kFMin) / std::log(ratio) * nBars));
}

void testSpectrum(Report &r)
{
    SpectrumAnalyzer s;
    s.setSampleRate(kRate);
    s.setOffsetMs(0);
    const int nBars = 48;
    const int n = kRate / 2; // 0.5 s
    std::vector<float> sine(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        sine[size_t(i)] = 0.5f * float(std::sin(2.0 * kPi * 1000.0 * i / kRate));

    // Đoạn sin sẽ kêu sau 300 ms -> lúc này phổ phải còn im
    s.pushMono(sine.data(), n, SpectrumAnalyzer::nowUs() + 300000);
    auto early = s.bars(nBars);
    float mx = 0;
    for (float v : early)
        mx = qMax(mx, v);
    r.check(mx < 0.2f, "B1 pho khong ve truoc doan chua keu", QStringLiteral("cot cao nhat %1").arg(double(mx)));

    QThread::msleep(450); // giữa đoạn sin
    auto now = s.bars(nBars);
    int arg = 0;
    for (int i = 1; i < nBars; ++i)
        if (now[i] > now[arg])
            arg = i;
    const int want = bandOf(1000.0, nBars);
    r.check(std::abs(arg - want) <= 1 && now[arg] > 0.5f, "B2 sin 1 kHz -> dung cot 1 kHz",
            QStringLiteral("cot cao nhat %1 (%2), can %3").arg(arg).arg(double(now[arg])).arg(want));
}

// ------------------------------------------------------------------ C ------
bool writeWav(const QString &path, int rate, double seconds, double hz, double amp)
{
    const int frames = int(rate * seconds);
    QByteArray pcm;
    pcm.resize(frames * 4);
    qint16 *p = reinterpret_cast<qint16 *>(pcm.data());
    for (int i = 0; i < frames; ++i) {
        const qint16 v = qint16(std::lround(amp * 32767.0 * std::sin(2.0 * kPi * hz * i / rate)));
        p[i * 2] = p[i * 2 + 1] = v;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    auto u32 = [&](quint32 v) { f.write(reinterpret_cast<const char *>(&v), 4); };
    auto u16 = [&](quint16 v) { f.write(reinterpret_cast<const char *>(&v), 2); };
    f.write("RIFF");
    u32(quint32(36 + pcm.size()));
    f.write("WAVEfmt ");
    u32(16);
    u16(1);
    u16(2);
    u32(quint32(rate));
    u32(quint32(rate * 4));
    u16(4);
    u16(16);
    f.write("data");
    u32(quint32(pcm.size()));
    f.write(pcm);
    return true;
}

// "Card giả": kéo mẫu theo đồng hồ thật như card, ghi lại kênh trái.
class FakeCard
{
public:
    explicit FakeCard(PcmBridge &b) : m_b(b) {}
    void start()
    {
        m_run = true;
        m_clock.start();
        m_th = std::thread([this]() { loop(); });
    }
    void stop()
    {
        m_run = false;
        if (m_th.joinable())
            m_th.join();
    }
    qint64 elapsedMs() const { return m_clock.elapsed(); }
    std::vector<float> samples()
    {
        std::lock_guard<std::mutex> lk(m_mx);
        return m_L;
    }

private:
    void loop()
    {
        std::vector<float> st;
        qint64 done = 0;
        while (m_run) {
            const qint64 want = m_clock.nsecsElapsed() * kRate / 1000000000;
            int n = int(want - done);
            if (n >= 96) {
                n = qMin(n, 9600);
                st.resize(size_t(n) * 2);
                m_b.pull(st.data(), n, libvlc_clock(), SpectrumAnalyzer::nowUs());
                std::lock_guard<std::mutex> lk(m_mx);
                for (int i = 0; i < n; ++i)
                    m_L.push_back(st[size_t(i) * 2]);
                done += n;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    PcmBridge &m_b;
    std::atomic<bool> m_run{false};
    QElapsedTimer m_clock;
    std::thread m_th;
    std::mutex m_mx;
    std::vector<float> m_L;
};

struct Analysis
{
    double soundMs = 0;   // tổng thời gian có tiếng
    double firstMs = -1;  // lúc bắt đầu có tiếng
    double lastMs = -1;   // lúc hết tiếng
    int gaps = 0;         // số chỗ im > 20 ms giữa chừng
    double gapMs = 0;     // tổng thời gian im giữa chừng
    double hz = 0;        // tần số đo được
    float peak = 0;
    int clicks = 0;       // số chỗ nhảy biên độ bất thường (rè / bụp)
    double firstClickMs = -1;
};

Analysis analyse(const std::vector<float> &L)
{
    Analysis a;
    const int blk = kRate / 200; // 5 ms
    const int nb = int(L.size()) / blk;
    std::vector<bool> on(size_t(nb), false);
    for (int b = 0; b < nb; ++b) {
        float m = 0;
        for (int i = 0; i < blk; ++i)
            m = qMax(m, std::fabs(L[size_t(b * blk + i)]));
        on[size_t(b)] = m > 0.005f;
        a.peak = qMax(a.peak, m);
    }
    int first = -1, last = -1;
    for (int b = 0; b < nb; ++b)
        if (on[size_t(b)]) {
            if (first < 0)
                first = b;
            last = b;
        }
    if (first < 0)
        return a;
    a.firstMs = first * 5.0;
    a.lastMs = (last + 1) * 5.0;
    int run = 0, crossings = 0;
    for (int b = first; b <= last; ++b) {
        if (on[size_t(b)]) {
            a.soundMs += 5.0;
            if (run * 5 > 20) {
                ++a.gaps;
                a.gapMs += run * 5.0;
            }
            run = 0;
        } else {
            ++run;
        }
    }
    const size_t s0 = size_t(first * blk), s1 = size_t((last + 1) * blk);
    for (size_t i = s0 + 1; i < s1; ++i)
        if ((L[i - 1] < 0) != (L[i] < 0))
            ++crossings;
    a.hz = crossings / 2.0 / (a.soundMs / 1000.0);
    // nhảy bậc: với sin 440 Hz biên độ <=0.5, hai mẫu liền nhau lệch tối đa ~0.03
    for (size_t i = s0 + 1; i < s1; ++i)
        if (std::fabs(L[i] - L[i - 1]) > 0.12f) {
            if (a.clicks == 0)
                a.firstClickMs = double(i) * 1000.0 / kRate;
            ++a.clicks;
        }
    return a;
}

struct RunResult
{
    Analysis an;
    qint64 endAtMs = -1;
    QStringList errors;
};

// Mở file, chạy các bước theo lịch (ms tính từ lúc mở), đợi tối đa maxMs.
RunResult runScenario(AudioEngine &eng, const QString &wav, int masterVol, qint64 maxMs,
                      const QVector<QPair<qint64, std::function<void()>>> &steps)
{
    RunResult res;
    PcmBridge &b = AudioSelfTestAccess::bridge(eng);
    FakeCard card(b);
    QEventLoop loop;
    auto c1 = QObject::connect(&eng, &AudioEngine::endReached, &loop, [&]() {
        if (res.endAtMs < 0)
            res.endAtMs = card.elapsedMs();
        QTimer::singleShot(400, &loop, &QEventLoop::quit); // ghi thêm 0.4 s sau hết bài
    });
    auto c2 = QObject::connect(&eng, &AudioEngine::errorOccurred, &loop,
                               [&](const QString &m) { res.errors << m; });
    eng.setMasterVolume(masterVol);
    Track t;
    t.filePath = wav;
    t.name = QStringLiteral("selftest");
    t.fadeInMs = 0;
    t.fadeOutMs = 0;
    card.start();
    eng.open(t, 0);
    for (const auto &s : steps)
        QTimer::singleShot(int(s.first), &loop, s.second);
    QTimer::singleShot(int(maxMs), &loop, &QEventLoop::quit);
    loop.exec();
    eng.stop();
    QThread::msleep(50);
    card.stop();
    QObject::disconnect(c1);
    QObject::disconnect(c2);
    res.an = analyse(card.samples());
    return res;
}

// Lặp bài như trang nhạc: tới cuối bài (vị trí >= độ dài - 40 ms, hoặc VLC báo hết)
// thì gọi loopFn một lần; đợi lần hết bài thứ hai rồi dừng.
RunResult runLoopScenario(AudioEngine &eng, const QString &wav, qint64 maxMs,
                          const std::function<void()> &loopFn)
{
    RunResult res;
    PcmBridge &b = AudioSelfTestAccess::bridge(eng);
    FakeCard card(b);
    QEventLoop loop;
    bool looped = false;
    auto doLoop = [&]() {
        if (looped)
            return false;
        looped = true;
        loopFn();
        return true;
    };
    auto c1 = QObject::connect(&eng, &AudioEngine::endReached, &loop, [&]() {
        if (doLoop())
            return;
        if (res.endAtMs < 0)
            res.endAtMs = card.elapsedMs();
        QTimer::singleShot(400, &loop, &QEventLoop::quit);
    });
    auto c2 = QObject::connect(&eng, &AudioEngine::positionChanged, &loop, [&](qint64 t, qint64 len) {
        if (len > 0 && t >= len - 40)
            doLoop();
    });
    eng.setMasterVolume(100);
    Track t;
    t.filePath = wav;
    t.name = QStringLiteral("selftest-loop");
    t.fadeInMs = 0;
    t.fadeOutMs = 0;
    card.start();
    eng.open(t, 0);
    QTimer::singleShot(int(maxMs), &loop, &QEventLoop::quit);
    loop.exec();
    eng.stop();
    QThread::msleep(50);
    card.stop();
    QObject::disconnect(c1);
    QObject::disconnect(c2);
    res.an = analyse(card.samples());
    return res;
}

QString desc(const RunResult &r)
{
    return QStringLiteral("tieng %1 ms, bat dau %2 ms, het %3 ms, bao het bai %4 ms, ho %5 (%6 ms), %7 Hz, dinh %8, nhay %9")
        .arg(r.an.soundMs)
        .arg(r.an.firstMs)
        .arg(r.an.lastMs)
        .arg(r.endAtMs)
        .arg(r.an.gaps)
        .arg(r.an.gapMs)
        .arg(r.an.hz, 0, 'f', 1)
        .arg(double(r.an.peak), 0, 'f', 3)
        .arg(r.an.clicks)
        + (r.an.clicks ? QStringLiteral(" (dau tien o %1 ms)").arg(r.an.firstClickMs, 0, 'f', 1) : QString());
}

void testFullPath(Report &r)
{
    const QString dir = QDir::tempPath() + QStringLiteral("/hte_selftest");
    QDir().mkpath(dir);
    const QString wav441 = dir + QStringLiteral("/sine440_44k.wav");
    const QString wav48 = dir + QStringLiteral("/sine440_48k.wav");
    if (!writeWav(wav441, 44100, 3.0, 440.0, 0.5) || !writeWav(wav48, 48000, 3.0, 440.0, 0.5)) {
        r.check(false, "C0 tao file WAV", dir);
        return;
    }

    AudioEngine eng;
    AudioSelfTestAccess::detachOutput(eng, kRate);

    { // C1 phát hết bài 44.1 kHz (VLC đổi sang 48 kHz)
        RunResult x = runScenario(eng, wav441, 100, 8000, {});
        r.note(desc(x));
        for (const QString &e : x.errors)
            r.note(QStringLiteral("loi: %1").arg(e));
        r.check(std::fabs(x.an.soundMs - 3000) <= 60, "C1a phat du 3 giay", QStringLiteral("%1 ms").arg(x.an.soundMs));
        r.check(x.an.gaps == 0, "C1b khong ho giua chung", QStringLiteral("%1 cho").arg(x.an.gaps));
        r.check(std::fabs(x.an.hz - 440) <= 3, "C1c dung tan so (doi 44.1 -> 48 kHz)", QStringLiteral("%1 Hz").arg(x.an.hz));
        r.check(std::fabs(x.an.peak - 0.5f) <= 0.03f, "C1d am luong 100% giu nguyen", QStringLiteral("dinh %1").arg(double(x.an.peak)));
        r.check(x.an.clicks == 0, "C1e khong re / bup", QStringLiteral("%1 cho").arg(x.an.clicks));
        r.check(x.endAtMs >= 0 && x.endAtMs + 30 >= x.an.lastMs && x.endAtMs <= x.an.lastMs + 600,
                "C1f bao het bai SAU khi da phat xong duoi",
                QStringLiteral("bao %1 ms, tieng het %2 ms").arg(x.endAtMs).arg(x.an.lastMs));
        r.check(x.an.firstMs >= 0 && x.an.firstMs < 1500, "C1g bat dau nhanh", QStringLiteral("%1 ms").arg(x.an.firstMs));
    }
    { // C2 pause 600 ms giữa bài
        RunResult x = runScenario(eng, wav48, 100, 9000,
                                  {{1200, [&]() { eng.pause(); }}, {1800, [&]() { eng.play(); }}});
        r.note(desc(x));
        r.check(std::fabs(x.an.soundMs - 3000) <= 80, "C2a pause roi phat tiep -> khong mat doan", QStringLiteral("%1 ms").arg(x.an.soundMs));
        r.check(x.an.gaps == 1 && std::fabs(x.an.gapMs - 600) <= 120, "C2b dung mot cho im ~600 ms",
                QStringLiteral("%1 cho, %2 ms").arg(x.an.gaps).arg(x.an.gapMs));
        r.check(x.an.clicks == 0, "C2c pause / tiep tuc khong bup", QStringLiteral("%1 cho").arg(x.an.clicks));
        r.check(x.endAtMs >= 0, "C2d van bao het bai", QString());
    }
    { // C3 tua từ giây 1 tới giây 2.2
        qint64 seekAt = -1;
        RunResult x = runScenario(eng, wav48, 100, 8000, {{1000, [&]() {
                                                               seekAt = eng.time();
                                                               eng.seek(2200);
                                                           }}});
        r.note(desc(x) + QStringLiteral(", vi tri luc tua %1 ms").arg(seekAt));
        // phát tới lúc tua (~1000 - lúc bắt đầu) rồi thêm 0.8 s
        const double expect = (1000.0 - x.an.firstMs) + 800.0;
        r.check(std::fabs(x.an.soundMs - expect) <= 200, "C3a tua -> nghe dung doan con lai",
                QStringLiteral("%1 ms, can ~%2 ms").arg(x.an.soundMs).arg(expect));
        r.check(x.endAtMs >= 0, "C3b sau tua van bao het bai", QString());
        r.check(x.an.clicks == 0, "C3c tua khong bup", QStringLiteral("%1 cho").arg(x.an.clicks));
    }
    { // C4 âm lượng chung 50% -> biên độ 0.5 * 0.5^3
        RunResult x = runScenario(eng, wav48, 50, 1500, {});
        const float want = 0.5f * 0.125f;
        r.check(std::fabs(x.an.peak - want) <= 0.01f, "C4 am luong 50% dung duong cong cu (muc^3)",
                QStringLiteral("dinh %1, can %2").arg(double(x.an.peak)).arg(double(want)));
    }
    { // C5 mở/dừng liên tục 10 lần: không treo
        QElapsedTimer t;
        t.start();
        Track tr;
        tr.filePath = wav48;
        tr.fadeInMs = tr.fadeOutMs = 0;
        for (int i = 0; i < 10; ++i) {
            eng.open(tr, 0);
            QThread::msleep(80);
            QCoreApplication::processEvents();
            eng.stop();
        }
        r.check(t.elapsed() < 8000, "C5 mo/dung 10 lan lien tuc -> khong treo", QStringLiteral("%1 ms").arg(t.elapsed()));
    }
    { // C6 sau tất cả: vẫn phát bình thường
        RunResult x = runScenario(eng, wav48, 100, 8000, {});
        r.check(std::fabs(x.an.soundMs - 3000) <= 60 && x.an.gaps == 0, "C6 van phat binh thuong sau khi mo/dung nhieu",
                QStringLiteral("%1 ms, %2 ho").arg(x.an.soundMs).arg(x.an.gaps));
    }
    { // C7 Lặp bài (Khi hết bài = Lặp): hết bài phải phát lại từ đầu (lỗi 13/12)
        RunResult x = runLoopScenario(eng, wav48, 12000, [&]() { eng.restartAt(0); });
        r.note(QStringLiteral("C7 ") + desc(x));
        r.check(std::fabs(x.an.soundMs - 6000) <= 150, "C7a lap bai -> phat lai du lan 2",
                QStringLiteral("%1 ms, can ~6000 ms").arg(x.an.soundMs));
        r.check(x.endAtMs >= 0, "C7b lan 2 van bao het bai", QString());
        r.check(x.an.gaps <= 1 && x.an.gapMs <= 400, "C7c cho noi vong lap ngan",
                QStringLiteral("%1 cho, %2 ms").arg(x.an.gaps).arg(x.an.gapMs));
    }
    { // C8 (chỉ ghi lại, không tính lỗi) cách lặp cũ: seek(0) + play() lúc hết bài
        RunResult x = runLoopScenario(eng, wav48, 9000, [&]() {
            eng.seek(0);
            eng.play();
        });
        r.note(QStringLiteral("C8 cach lap cu (seek+play): ") + desc(x));
    }
}

} // namespace

int runAudioSelfTest(const QString &reportPath)
{
    Report r;
    r.lines << QStringLiteral("%1 %2 - tu kiem tra phan phat tieng").arg(QString::fromUtf8(HTE_APP_DISPLAY_NAME), QString::fromUtf8(HTE_APP_VERSION));
    QElapsedTimer total;
    total.start();
    testBridge(r);
    testSpectrum(r);
    testFullPath(r);
    r.lines << QStringLiteral("Tong: %1 loi, %2 ms").arg(r.fails).arg(total.elapsed());

    QFile f(reportPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        QTextStream ts(&f);
        for (const QString &l : r.lines)
            ts << l << '\n';
    }
    return r.fails == 0 ? 0 : 1;
}
