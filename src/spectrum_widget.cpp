#include "spectrum_widget.h"
#include "theme.h"

#include "spectrum_analyzer.h"

#include <QCoreApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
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

// RMS 0..1 -> 0..1 trên thang -48..0 dBFS
float vuScale(float rms)
{
    const float db = 20.0f * std::log10(rms + 1e-6f);
    return qBound(0.0f, (db + 48.0f) / 48.0f, 1.0f);
}

} // namespace

SpectrumWidget::SpectrumWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumWidth(120);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, theme::color(theme::C::bg0));
    setPalette(pal);
    setAutoFillBackground(true);

    m_timer = new QTimer(this);
    m_timer->setInterval(33);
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
    m_vu[0] = m_vu[1] = m_vuPeak[0] = m_vuPeak[1] = 0;
    update();
}

void SpectrumWidget::tick()
{
    if (m_analyzer) {
        if (m_style == Vu) {
            // VU không cần FFT -> nhẹ hơn
            float lr[2];
            m_analyzer->levels(lr[0], lr[1]);
            for (int c = 0; c < 2; ++c) {
                const float v = vuScale(lr[c]);
                if (v > m_vu[c])
                    m_vu[c] += (v - m_vu[c]) * 0.6f; // lên nhanh
                else
                    m_vu[c] = qMax(v, m_vu[c] - 0.025f); // xuống chậm
                m_vuPeak[c] = qMax(m_vu[c], m_vuPeak[c] - 0.006f);
            }
        } else {
            m_bars = m_analyzer->bars(m_nBars);
            if (m_style == Led) {
                if (m_peaks.size() != m_bars.size())
                    m_peaks = QVector<float>(m_bars.size(), 0.0f);
                for (int i = 0; i < m_bars.size(); ++i)
                    m_peaks[i] = qMax(m_bars[i], m_peaks[i] - 0.012f); // đỉnh rơi chậm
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
        m_vu[0] = m_vu[1] = m_vuPeak[0] = m_vuPeak[1] = 0;
        update();
    }
}

void SpectrumWidget::drawLogo(QPainter &p, const QRect &r, int px, qreal alpha)
{
    // logo chìm "HTE ProPlayer" (khu trên kéo nhỏ vẫn thấy logo mà không tốn chỗ)
    const QFont old = p.font();
    QFont lf(QStringLiteral("Oswald"));
    lf.setBold(true);
    lf.setPixelSize(px);
    p.setFont(lf);
    QColor c = theme::color(theme::C::text);
    c.setAlphaF(float(alpha));
    p.setPen(c);
    p.drawText(r, Qt::AlignCenter, m_style == Circle ? QStringLiteral("HTE\nProPlayer")
                                                     : QStringLiteral("HTE ProPlayer"));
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
        drawLogo(p, rect(), qBound(12, qMin(w / 7, h / 3), 44));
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
    if (m_peaks.size() == n) {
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
        }
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

// ---- Đồng hồ VU: 2 thanh L/R theo dB, vạch đỉnh ----
void SpectrumWidget::paintVu(QPainter &p, int w, int h)
{
    const int labelH = theme::kFsSmall + 4;
    const int nameW = 16;
    const int left = nameW + 4, right = w - 8;
    const int mw = qMax(20, right - left);
    const int gap = 6;
    const int bh = qBound(6, (h - labelH - gap - 8) / 2, 34);
    const int top = qMax(2, (h - labelH - (2 * bh + gap)) / 2);

    auto xOf = [&](double db) { return left + int(mw * qBound(0.0, (db + 48.0) / 48.0, 1.0)); };

    QLinearGradient g(left, 0, left + mw, 0);
    g.setColorAt(0.0, theme::color(theme::C::successFill));
    g.setColorAt(0.70, theme::color(theme::C::success));
    g.setColorAt(0.82, theme::color(theme::C::warn));   // ~ -9 dB
    g.setColorAt(0.94, theme::color(theme::C::live));   // ~ -3 dB
    g.setColorAt(1.0, theme::color(theme::C::live));

    static const char *names[2] = {"L", "R"};
    for (int c = 0; c < 2; ++c) {
        const int y = top + c * (bh + gap);
        p.setPen(theme::color(theme::C::textDim));
        p.drawText(QRect(0, y, nameW, bh), Qt::AlignRight | Qt::AlignVCenter, QString::fromLatin1(names[c]));
        p.fillRect(QRect(left, y, mw, bh), theme::color(theme::C::bg2));
        const int lw = int(mw * m_vu[c]);
        if (lw > 0)
            p.fillRect(QRect(left, y, lw, bh), g);
        if (m_vuPeak[c] > 0.01f) {
            const int px = left + qMin(mw - 2, int(mw * m_vuPeak[c]));
            p.fillRect(QRect(px, y, 2, bh), theme::color(theme::C::specPeak));
        }
    }
    // khe dọc chia ô kiểu đèn (1 nét nền mỗi 5 px)
    p.setPen(theme::color(theme::C::bg0));
    const int yb = top + 2 * bh + gap;
    for (int x = left + 4; x < left + mw; x += 5)
        p.drawLine(x, top, x, yb);
    p.fillRect(QRect(left, top + bh, mw, gap), theme::color(theme::C::bg0));

    // thang dB
    struct T { int db; const char *txt; };
    static const T ticks[] = {{-40, "-40"}, {-30, "-30"}, {-20, "-20"}, {-10, "-10"},
                              {-6, "-6"},   {-3, "-3"},   {0, "0"}};
    p.setPen(theme::color(theme::C::textDim));
    int lastRight = -1000;
    for (const auto &t : ticks) {
        const int x = xOf(t.db);
        const int lx = qBound(0, x - 14, w - 28);
        if (lx < lastRight + 2)
            continue; // khung hẹp: bỏ nhãn chen nhau
        p.drawText(QRect(lx, yb + 2, 28, labelH), Qt::AlignHCenter | Qt::AlignTop, QString::fromLatin1(t.txt));
        lastRight = lx + 28;
    }
}
