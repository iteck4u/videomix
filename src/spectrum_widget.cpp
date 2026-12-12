#include "spectrum_widget.h"
#include "theme.h"

#include "spectrum_analyzer.h"

#include <QCoreApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRadialGradient>
#include <QTimer>

#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

QColor mix(const QColor &a, const QColor &b, double t)
{
    t = qBound(0.0, t, 1.0);
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t),
                            float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t));
}

// màu theo độ cao 0..1, cùng dải với gradient cột (chân cyan đậm -> đỉnh cyan sáng)
QColor barColor(double v)
{
    const QColor lo = theme::color(theme::C::specLow);
    const QColor mid = theme::color(theme::C::armed);
    const QColor hi = theme::color(theme::C::specPeak);
    return v < 0.6 ? mix(lo, mid, v / 0.6) : mix(mid, hi, (v - 0.6) / 0.4);
}

// Đồng hồ VU analog: 0 VU = -18 dBFS RMS (mức chuẩn phổ biến của âm thanh số).
// Kim lệch tỉ lệ với ĐIỆN ÁP (như VU thật): hết thang = +3 VU (141%), nên 0 VU ở ~71%.
constexpr float kVuRefRms = 0.12589f;   // 10^(-18/20)
constexpr float kVuFull = 1.41254f;     // +3 dB
float vuTarget(float rms) { return (rms / kVuRefRms) / kVuFull; }
double vuPosOfDb(double vu) { return std::pow(10.0, vu / 20.0) / kVuFull; }

// Giữ đỉnh (kiểu dạng cột): giữ ~0.6 s rồi rơi chậm hơn cột chính.
constexpr int kPeakHoldTicks = 15;      // x 40 ms = 0,6 s
constexpr float kPeakFall = 0.0085f;    // mỗi khung (~4,7 s rơi hết thang)

} // namespace

SpectrumWidget::SpectrumWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumWidth(120);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, theme::color(theme::C::bg0));
    setPalette(pal);
    setAutoFillBackground(true);

    m_timer = new QTimer(this);
    m_timer->setInterval(40); // 25 hình/giây: đủ mượt cho phổ, nhẹ máy
    connect(m_timer, &QTimer::timeout, this, &SpectrumWidget::tick);
}

QStringList SpectrumWidget::styleNames()
{
    return {QCoreApplication::translate("Spectrum", "Cột"),       QCoreApplication::translate("Spectrum", "Cột LED"),   QCoreApplication::translate("Spectrum", "Đường cong"),
            QCoreApplication::translate("Spectrum", "Gương"),     QCoreApplication::translate("Spectrum", "Vòng tròn"), QCoreApplication::translate("Spectrum", "Đồng hồ VU")};
}

void SpectrumWidget::setStyle(int s)
{
    s = qBound(0, s, int(StyleCount) - 1);
    if (s == m_style)
        return;
    m_style = s;
    m_peaks.clear();
    m_peakHoldTicks.clear();
    m_needle[0] = m_needle[1] = m_needleVel[0] = m_needleVel[1] = 0;
    update();
}

void SpectrumWidget::setPeakHold(bool on)
{
    if (on == m_peakHold)
        return;
    m_peakHold = on;
    m_peaks.clear();
    m_peakHoldTicks.clear();
    update();
}

void SpectrumWidget::tick()
{
    if (m_analyzer) {
        if (m_style == Vu) {
            // VU không cần FFT -> nhẹ hơn
            float lr[2];
            m_analyzer->levels(lr[0], lr[1]);
            // Kim = khối lượng + lò xo + giảm chấn (wn 13.5 rad/s, zeta 0.78):
            // lên/xuống ~300 ms tới 99%, vọt quá ~1% như cơ cấu VU thật.
            constexpr float wn = 13.5f, zeta = 0.78f;
            constexpr int sub = 4;
            const float dt = float(m_timer->interval()) / 1000.0f / sub;
            for (int c = 0; c < 2; ++c) {
                const float target = qMin(vuTarget(lr[c]), 1.15f);
                for (int k = 0; k < sub; ++k) {
                    const float a = wn * wn * (target - m_needle[c]) - 2.0f * zeta * wn * m_needleVel[c];
                    m_needleVel[c] += a * dt;
                    m_needle[c] += m_needleVel[c] * dt;
                }
                // chốt chặn cơ khí hai đầu thang
                if (m_needle[c] < -0.02f) { m_needle[c] = -0.02f; m_needleVel[c] = qMax(0.0f, m_needleVel[c]); }
                if (m_needle[c] > 1.06f) { m_needle[c] = 1.06f; m_needleVel[c] = qMin(0.0f, m_needleVel[c]); }
            }
        } else {
            m_bars = m_analyzer->bars(m_nBars);
            if (m_peakHold) {
                if (m_peaks.size() != m_bars.size()) {
                    m_peaks = QVector<float>(m_bars.size(), 0.0f);
                    m_peakHoldTicks = QVector<int>(m_bars.size(), 0);
                }
                for (int i = 0; i < m_bars.size(); ++i) {
                    if (m_bars[i] >= m_peaks[i]) {
                        m_peaks[i] = m_bars[i];
                        m_peakHoldTicks[i] = kPeakHoldTicks;
                    } else if (m_peakHoldTicks[i] > 0) {
                        --m_peakHoldTicks[i];
                    } else {
                        m_peaks[i] = qMax(m_bars[i], m_peaks[i] - kPeakFall);
                    }
                }
            }
        }
    }
    update();
}

void SpectrumWidget::setActive(bool on)
{
    if (on)
        m_timer->start();
    else {
        m_timer->stop();
        m_bars.clear();
        m_peaks.clear();
        m_peakHoldTicks.clear();
        m_needle[0] = m_needle[1] = m_needleVel[0] = m_needleVel[1] = 0;
        update();
    }
}

void SpectrumWidget::drawLogo(QPainter &p, const QRect &r, int px, qreal alpha)
{
    // logo chìm "HTE ProPlayer" (khu trên kéo nhỏ vẫn thấy logo mà không tốn chỗ).
    // Bản Store: chữ "Music Play Show", không có HTE.
    const QFont old = p.font();
    QFont lf(QStringLiteral("Oswald"));
    lf.setBold(true);
    lf.setPixelSize(px);
    p.setFont(lf);
    QColor c = theme::color(theme::C::text);
    c.setAlphaF(float(alpha));
    p.setPen(c);
#ifdef HTE_STORE_EDITION
    p.drawText(r, Qt::AlignCenter, m_style == Circle ? QStringLiteral("Music\nPlay Show")
                                                     : QStringLiteral("Music Play Show"));
#else
    p.drawText(r, Qt::AlignCenter, m_style == Circle ? QStringLiteral("HTE\nProPlayer")
                                                     : QStringLiteral("HTE ProPlayer"));
#endif
    p.setFont(old);
}

void SpectrumWidget::drawHzTicks(QPainter &p, int w, int areaH, int labelH)
{
    // nhãn thang tần số (log Hz) — dùng CHUNG công thức với analyzer
    const double fMin = SpectrumAnalyzer::kFMin;
    const double fMax = SpectrumAnalyzer::kFMax;
    const double lr = std::log(fMax / fMin);
    struct Tick { double hz; const char *txt; };
    static const Tick ticks[] = {
        {60, "60"}, {250, "250"}, {1000, "1k"}, {4000, "4k"}, {16000, "16k"}};
    for (const auto &t : ticks) {
        if (t.hz <= fMin || t.hz >= fMax)
            continue;
        const int x = int(w * std::log(t.hz / fMin) / lr);
        p.setPen(theme::color(theme::C::border));
        p.drawLine(x, 0, x, areaH); // gạch dọc mờ
        p.setPen(theme::color(theme::C::textDim));
        int lx = qBound(0, x - 20, w - 40); // giữ nhãn trong khung
        p.drawText(QRect(lx, areaH, 40, labelH), Qt::AlignHCenter | Qt::AlignVCenter,
                   QString::fromLatin1(t.txt));
    }
}

void SpectrumWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), theme::color(theme::C::bg0));

    const int w = width(), h = height();
    const int labelH = theme::kFsSmall + 4; // dải dưới cho nhãn Hz
    const int areaH = qMax(10, h - labelH); // vùng vẽ cột

    QFont f = p.font();
    f.setPixelSize(theme::kFsSmall);
    p.setFont(f);

    switch (m_style) {
    case Circle:
        paintCircle(p, w, h);
        return;
    case Vu:
        paintVu(p, w, h);
        return;
    default:
        break;
    }

    drawHzTicks(p, w, areaH, labelH);
    drawLogo(p, QRect(0, 0, w, areaH), qBound(12, qMin(w / 7, areaH / 3), 44));
    if (m_bars.isEmpty())
        return;

    switch (m_style) {
    case Led: paintLed(p, w, areaH); break;
    case Curve: paintCurve(p, w, areaH); break;
    case Mirror: paintMirror(p, w, areaH); break;
    default: paintBars(p, w, areaH); break;
    }
}

// ---- Cột (mặc định): cột bo góc, gradient cyan ----
void SpectrumWidget::paintBars(QPainter &p, int w, int areaH)
{
    const int n = m_bars.size();
    const double bw = double(w) / n;

    QLinearGradient g(0, areaH, 0, 0);
    g.setColorAt(0.0, theme::color(theme::C::specLow));
    g.setColorAt(0.6, theme::color(theme::C::armed));
    g.setColorAt(1.0, theme::color(theme::C::specPeak));
    p.setPen(Qt::NoPen);
    p.setBrush(g);

    for (int i = 0; i < n; ++i) {
        const int bh = qMax(1, int(m_bars[i] * (areaH - 2)));
        const double x = i * bw;
        p.drawRoundedRect(QRectF(x + 1, areaH - bh, bw - 2, bh), 2, 2);
    }
    if (m_peakHold && m_peaks.size() == n) {
        p.setBrush(theme::color(theme::C::specPeak));
        for (int i = 0; i < n; ++i) {
            if (m_peaks[i] < 0.01f)
                continue;
            const double y = areaH - 2 - m_peaks[i] * (areaH - 4);
            p.drawRect(QRectF(i * bw + 1, y, bw - 2, 2));
        }
    }
}

// ---- Cột LED: cột chia ô vuông (xanh -> vàng -> đỏ), vạch đỉnh rơi chậm ----
void SpectrumWidget::paintLed(QPainter &p, int w, int areaH)
{
    const int n = m_bars.size();
    const double bw = double(w) / n;
    const int nSeg = qBound(8, areaH / 6, 32);
    const double cell = double(areaH) / nSeg;

    QLinearGradient g(0, areaH, 0, 0);
    g.setColorAt(0.0, theme::color(theme::C::specLow));
    g.setColorAt(0.55, theme::color(theme::C::armed));
    g.setColorAt(0.8, theme::color(theme::C::warn));
    g.setColorAt(1.0, theme::color(theme::C::live));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    for (int i = 0; i < n; ++i) {
        const int lit = int(std::ceil(m_bars[i] * nSeg - 0.15));
        if (lit <= 0)
            continue;
        const double top = areaH - lit * cell;
        p.drawRect(QRectF(i * bw + 1, top, bw - 2, areaH - top));
    }
    // khe ngang giữa các ô: 1 nét nền chạy suốt bề ngang (rẻ hơn vẽ từng ô)
    p.setPen(theme::color(theme::C::bg0));
    for (int k = 1; k < nSeg; ++k) {
        const int y = int(areaH - k * cell);
        p.drawLine(0, y, w, y);
    }
    // vạch đỉnh
    if (m_peakHold && m_peaks.size() == n) {
        p.setPen(Qt::NoPen);
        p.setBrush(theme::color(theme::C::specPeak));
        for (int i = 0; i < n; ++i) {
            const int k = int(m_peaks[i] * nSeg);
            if (k <= 0)
                continue;
            const double top = areaH - qMin(k, nSeg) * cell;
            p.drawRect(QRectF(i * bw + 1, top, bw - 2, qMax(1.0, cell - 1)));
        }
    }
}

// ---- Đường cong: 1 đường liền, tô mờ phía dưới ----
void SpectrumWidget::paintCurve(QPainter &p, int w, int areaH)
{
    const int n = m_bars.size();
    const double bw = double(w) / n;
    auto pt = [&](int i) {
        return QPointF((i + 0.5) * bw, areaH - 1 - m_bars[i] * (areaH - 3));
    };

    QPainterPath line;
    line.moveTo(0, pt(0).y());
    line.lineTo(pt(0));
    for (int i = 0; i + 1 < n; ++i) {
        const QPointF a = pt(i), b = pt(i + 1);
        line.quadTo(a, (a + b) / 2);
    }
    line.lineTo(pt(n - 1));
    line.lineTo(w, pt(n - 1).y());

    QPainterPath fill = line;
    fill.lineTo(w, areaH);
    fill.lineTo(0, areaH);
    fill.closeSubpath();

    p.setRenderHint(QPainter::Antialiasing, true);
    QColor c0 = theme::color(theme::C::specLow);
    QColor c1 = theme::color(theme::C::armed);
    c0.setAlphaF(0.20f);
    c1.setAlphaF(0.55f);
    QLinearGradient g(0, areaH, 0, 0);
    g.setColorAt(0.0, c0);
    g.setColorAt(1.0, c1);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawPath(fill);

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(theme::color(theme::C::specPeak), 2.0));
    p.drawPath(line);
    if (m_peakHold && m_peaks.size() == n) {
        // đường đỉnh: nét mảnh đứt quãng phía trên đường chính
        QPolygonF pk;
        pk.reserve(n);
        for (int i = 0; i < n; ++i)
            pk << QPointF((i + 0.5) * bw, areaH - 1 - m_peaks[i] * (areaH - 3));
        QColor c = theme::color(theme::C::specPeak);
        c.setAlphaF(0.85f);
        p.setPen(QPen(c, 1.2, Qt::DashLine));
        p.drawPolyline(pk);
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

// ---- Gương: cột đối xứng trên/dưới từ đường giữa ----
void SpectrumWidget::paintMirror(QPainter &p, int w, int areaH)
{
    const int n = m_bars.size();
    const double bw = double(w) / n;
    const double mid = areaH / 2.0;

    QLinearGradient g(0, mid, 0, 0);
    g.setSpread(QGradient::ReflectSpread); // nửa dưới lặp ngược nửa trên
    g.setColorAt(0.0, theme::color(theme::C::specLow));
    g.setColorAt(0.6, theme::color(theme::C::armed));
    g.setColorAt(1.0, theme::color(theme::C::specPeak));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    for (int i = 0; i < n; ++i) {
        const double bh = qMax(1.0, m_bars[i] * (mid - 1));
        p.drawRect(QRectF(i * bw + 1, mid - bh, bw - 2, 2 * bh));
    }
    if (m_peakHold && m_peaks.size() == n) {
        p.setBrush(theme::color(theme::C::specPeak));
        for (int i = 0; i < n; ++i) {
            if (m_peaks[i] < 0.01f)
                continue;
            const double ph = m_peaks[i] * (mid - 1);
            p.drawRect(QRectF(i * bw + 1, mid - ph - 1, bw - 2, 2));
            p.drawRect(QRectF(i * bw + 1, mid + ph - 1, bw - 2, 2));
        }
    }
    p.setPen(theme::color(theme::C::borderStrong));
    p.drawLine(0, int(mid), w, int(mid));
}

// ---- Vòng tròn: cột toả ra quanh logo ở giữa ----
void SpectrumWidget::paintCircle(QPainter &p, int w, int h)
{
    const double cx = w / 2.0, cy = h / 2.0;
    const double R = qMax(10.0, qMin(w, h) / 2.0 - 2);
    const double r0 = R * 0.45;
    const int ir = int(r0);

    drawLogo(p, QRect(int(cx) - ir, int(cy) - ir, 2 * ir, 2 * ir), qBound(8, int(r0 * 0.36), 40), 0.22);

    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(theme::color(theme::C::border), 1.0));
    p.drawEllipse(QPointF(cx, cy), r0 - 2, r0 - 2);

    const int n = m_bars.size();
    if (n > 0) {
        const double pw = qMax(1.5, 2 * kPi * r0 / n * 0.55);
        const double len = R - r0;
        for (int i = 0; i < n; ++i) {
            const double v = m_bars[i];
            const double a = -kPi / 2 + 2 * kPi * i / n; // trầm ở đỉnh, đi theo chiều kim đồng hồ
            const double ca = std::cos(a), sa = std::sin(a);
            const double l = qMax(1.5, v * len);
            p.setPen(QPen(barColor(v), pw, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(QPointF(cx + ca * r0, cy + sa * r0), QPointF(cx + ca * (r0 + l), cy + sa * (r0 + l)));
            if (m_peakHold && m_peaks.size() == n && m_peaks[i] > 0.01f) {
                const double pl = qMax(2.0, m_peaks[i] * len);
                p.setPen(QPen(theme::color(theme::C::specPeak), pw, Qt::SolidLine, Qt::FlatCap));
                p.drawLine(QPointF(cx + ca * (r0 + pl - 2), cy + sa * (r0 + pl - 2)),
                           QPointF(cx + ca * (r0 + pl), cy + sa * (r0 + pl)));
            }
        }
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

// ---- Đồng hồ VU kim analog (mặt vàng kem, thang -20..+3 VU, vùng đỏ trên 0) ----
// Khung rộng: 2 đồng hồ L / R cạnh nhau. Khung hẹp: 1 đồng hồ (trung bình 2 kênh).
void SpectrumWidget::paintVu(QPainter &p, int w, int h)
{
    const double aspect = 1.45; // rộng / cao của 1 mặt đồng hồ
    const bool two = w >= h * aspect * 1.6;
    const int n = two ? 2 : 1;
    const double gap = two ? qMax(6.0, w * 0.02) : 0.0;
    const double cellW = (w - gap * (n - 1)) / n;
    double dw = qMin(cellW, h * aspect);
    double dh = dw / aspect;
    if (dh > h) {
        dh = h;
        dw = dh * aspect;
    }
    const double totalW = n * dw + gap * (n - 1);
    double x = (w - totalW) / 2.0;
    const double y = (h - dh) / 2.0;
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    if (two) {
        drawVuDial(p, QRectF(x, y, dw, dh), m_needle[0], QStringLiteral("L"));
        drawVuDial(p, QRectF(x + dw + gap, y, dw, dh), m_needle[1], QStringLiteral("R"));
    } else {
        drawVuDial(p, QRectF(x, y, dw, dh), 0.5f * (m_needle[0] + m_needle[1]), QString());
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

namespace {
// Hình học chung của 1 mặt đồng hồ VU (mặt in sẵn và kim phải khớp nhau).
struct VuGeom
{
    QRectF face;
    double rad, fh, s, R, sweep;
    QPointF piv;
    explicit VuGeom(const QRectF &r)
    {
        rad = r.height() * 0.06;
        const double m = qMax(3.0, r.height() * 0.05);
        face = r.adjusted(m, m, -m, -m);
        sweep = 47.0 * kPi / 180.0;
        fh = face.height();
        piv = QPointF(face.center().x(), face.bottom() + fh * 0.10);
        R = qMin(face.width() * 0.47 / std::sin(sweep), (piv.y() - face.top()) - fh * 0.22);
        s = fh / 100.0;
    }
    QPointF at(double pp, double rr) const
    {
        const double a = -sweep + 2.0 * sweep * pp;
        return QPointF(piv.x() + rr * std::sin(a), piv.y() - rr * std::cos(a));
    }
};
} // namespace

void SpectrumWidget::drawVuFace(QPainter &p, const QRectF &r, const QString &chan)
{
    p.save();
    // Vỏ đen
    const double rad = r.height() * 0.06;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(22, 22, 22));
    p.drawRoundedRect(r, rad, rad);

    // Mặt đồng hồ vàng kem
    const double m = qMax(3.0, r.height() * 0.05);
    const QRectF face = r.adjusted(m, m, -m, -m);
    QLinearGradient fg(face.topLeft(), face.bottomLeft());
    fg.setColorAt(0.0, QColor(246, 240, 190));
    fg.setColorAt(1.0, QColor(228, 218, 140));
    QPainterPath facePath;
    facePath.addRoundedRect(face, rad * 0.7, rad * 0.7);
    p.fillPath(facePath, fg);
    p.setClipPath(facePath);

    // Hình học: trục kim nằm dưới mép dưới mặt, cung quét ±47°
    const double sweep = 47.0 * kPi / 180.0;
    const double fw = face.width(), fh = face.height();
    const QPointF piv(face.center().x(), face.bottom() + fh * 0.10);
    const double R = qMin(fw * 0.47 / std::sin(sweep), (piv.y() - face.top()) - fh * 0.22);
    auto ang = [&](double pp) { return -sweep + 2.0 * sweep * pp; };
    auto at = [&](double pp, double rr) {
        const double a = ang(pp);
        return QPointF(piv.x() + rr * std::sin(a), piv.y() - rr * std::cos(a));
    };
    auto arcPath = [&](double p0, double p1, double rr) {
        QPainterPath path;
        const int steps = 40;
        for (int i = 0; i <= steps; ++i) {
            const QPointF q = at(p0 + (p1 - p0) * i / steps, rr);
            if (i == 0)
                path.moveTo(q);
            else
                path.lineTo(q);
        }
        return path;
    };

    const QColor ink(25, 22, 18);
    const QColor red(200, 28, 22);
    const double s = fh / 100.0; // đơn vị theo cỡ mặt
    const double p0 = vuPosOfDb(-20.0), pZero = vuPosOfDb(0.0);

    // Cung thang: đen tới 0 VU, đỏ dày từ 0 tới +3
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(ink, qMax(1.0, 1.4 * s), Qt::SolidLine, Qt::FlatCap));
    p.drawPath(arcPath(p0, pZero, R));
    p.setPen(QPen(red, qMax(2.0, 4.5 * s), Qt::SolidLine, Qt::FlatCap));
    p.drawPath(arcPath(pZero, 1.0, R + 1.5 * s));

    // Vạch chia + số VU phía trên cung
    struct Tk { double vu; const char *txt; bool major; };
    static const Tk ticks[] = {{-20, "-20", true}, {-10, "10", true}, {-7, "7", true}, {-5, "5", true},
                               {-4, nullptr, false}, {-3, "3", true}, {-2, "2", true}, {-1, "1", true},
                               {0, "0", true}, {0.5, nullptr, false}, {1, "1", true}, {1.5, nullptr, false},
                               {2, "2", true}, {2.5, nullptr, false}, {3, "3+", true}};
    QFont f = p.font();
    f.setPixelSize(qMax(7, int(10.5 * s)));
    f.setBold(true);
    p.setFont(f);
    const bool roomy = fh >= 70;
    for (const Tk &t : ticks) {
        const double pp = vuPosOfDb(t.vu);
        const bool hot = t.vu >= 0;
        const double len = (t.major ? 7.0 : 4.0) * s;
        p.setPen(QPen(hot ? red : ink, qMax(1.0, (t.major ? 1.4 : 1.0) * s)));
        p.drawLine(at(pp, R), at(pp, R + len));
        if (!t.txt)
            continue;
        if (!roomy && (t.vu == -7 || t.vu == -2 || t.vu == -1 || t.vu == 1 || t.vu == 2))
            continue; // mặt nhỏ: bớt số cho khỏi dính
        const QPointF c = at(pp, R + len + 7.5 * s);
        const QRectF tr(c.x() - 14 * s, c.y() - 7 * s, 28 * s, 14 * s);
        p.setPen(hot ? red : ink);
        p.drawText(tr, Qt::AlignCenter, QString::fromLatin1(t.txt));
    }

    // Thang phần trăm dưới cung: chấm + số
    f.setBold(false);
    f.setPixelSize(qMax(6, int(8.5 * s)));
    p.setFont(f);
    const double rp = R - 9.0 * s;
    for (int pc = 0; pc <= 100; pc += 20) {
        const double pp = (pc / 100.0) / kVuFull;
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        if (pc > 0)
            p.drawEllipse(at(pp, R - 3.5 * s), 1.3 * s, 1.3 * s);
        if (pc == 0 || (!roomy && (pc == 20 || pc == 60)))
            continue;
        const QPointF c = at(pp, rp - 3 * s);
        p.setPen(ink);
        p.drawText(QRectF(c.x() - 15 * s, c.y() - 6 * s, 30 * s, 12 * s), Qt::AlignCenter,
                   pc == 100 ? QStringLiteral("100%") : QString::number(pc));
    }

    // Chữ VU (+ kênh L/R)
    f.setBold(false);
    f.setPixelSize(qMax(9, int(17 * s)));
    p.setFont(f);
    p.setPen(ink);
    const QPointF vc(piv.x(), piv.y() - R * 0.55);
    p.drawText(QRectF(vc.x() - 30 * s, vc.y() - 11 * s, 60 * s, 22 * s), Qt::AlignCenter, QStringLiteral("VU"));
    if (!chan.isEmpty()) {
        f.setPixelSize(qMax(8, int(11 * s)));
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(face.left() + 6 * s, face.bottom() - 18 * s, 20 * s, 14 * s),
                   Qt::AlignLeft | Qt::AlignVCenter, chan);
    }

    p.restore();
}

void SpectrumWidget::drawVuDial(QPainter &p, const QRectF &r, float pos, const QString &chan)
{
    // Mặt đồng hồ (vỏ, thang, chữ) vẽ 1 lần vào ảnh đệm; mỗi khung chỉ vẽ kim + nắp + kính.
    const QRectF rr(std::round(r.x()), std::round(r.y()), std::round(r.width()), std::round(r.height()));
    const qreal dpr = devicePixelRatioF();
    VuFaceCache &c = m_vuFace[chan == QLatin1String("R") ? 1 : 0];
    if (c.pm.isNull() || c.size != rr.size() || c.dpr != dpr || c.chan != chan || c.font != p.font()) {
        c.size = rr.size();
        c.dpr = dpr;
        c.chan = chan;
        c.font = p.font();
        c.pm = QPixmap((rr.size() * dpr).toSize());
        c.pm.setDevicePixelRatio(dpr);
        c.pm.fill(Qt::transparent);
        QPainter q(&c.pm);
        q.setRenderHint(QPainter::Antialiasing, true);
        q.setRenderHint(QPainter::TextAntialiasing, true);
        q.setFont(c.font);
        drawVuFace(q, QRectF(QPointF(0, 0), rr.size()), chan);
    }
    p.drawPixmap(rr.topLeft(), c.pm);

    const VuGeom g(rr);
    const double s = g.s, R = g.R;
    p.save();
    QPainterPath facePath;
    facePath.addRoundedRect(g.face, g.rad * 0.7, g.rad * 0.7);
    p.setClipPath(facePath);

    // Kim
    const double pn = qBound(-0.02, double(pos), 1.06);
    p.setPen(QPen(QColor(150, 20, 18), qMax(1.2, 1.6 * s), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(g.at(pn, R * 0.30), g.at(pn, R + 6 * s));

    // Nắp che trục (nửa tròn tối ở đáy mặt)
    const double cr = R * 0.34;
    p.setPen(Qt::NoPen);
    QRadialGradient cg(g.piv, cr);
    cg.setColorAt(0.0, QColor(60, 55, 50));
    cg.setColorAt(1.0, QColor(18, 18, 18));
    p.setBrush(cg);
    p.drawEllipse(g.piv, cr, cr);

    // Ánh kính mờ
    QLinearGradient gl(g.face.topLeft(), QPointF(g.face.left(), g.face.top() + g.fh * 0.45));
    gl.setColorAt(0.0, QColor(255, 255, 255, 60));
    gl.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.fillRect(QRectF(g.face.left(), g.face.top(), g.face.width(), g.fh * 0.45), gl);

    p.restore();
}
