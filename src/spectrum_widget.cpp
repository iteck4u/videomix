#include "spectrum_widget.h"
#include "theme.h"

#include "spectrum_analyzer.h"

#include <QLinearGradient>
#include <QPainter>
#include <QTimer>

#include <cmath>

SpectrumWidget::SpectrumWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumWidth(120);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, theme::color(theme::C::bg0));
    setPalette(pal);
    setAutoFillBackground(true);

    m_timer = new QTimer(this);
    m_timer->setInterval(33);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        if (m_analyzer)
            m_bars = m_analyzer->bars(m_nBars);
        update();
    });
}

void SpectrumWidget::setActive(bool on)
{
    if (on)
        m_timer->start();
    else {
        m_timer->stop();
        m_bars.clear();
        update();
    }
}

void SpectrumWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), theme::color(theme::C::bg0));

    const int w = width(), h = height();
    const int labelH = theme::kFsSmall + 4; // dải dưới cho nhãn Hz
    const int areaH = qMax(10, h - labelH); // vùng vẽ cột

    // ---- nhãn thang tần số (log Hz) — dùng CHUNG công thức với analyzer ----
    const double fMin = SpectrumAnalyzer::kFMin;
    const double fMax = SpectrumAnalyzer::kFMax;
    const double lr = std::log(fMax / fMin);
    struct Tick { double hz; const char *txt; };
    static const Tick ticks[] = {
        {60, "60"}, {250, "250"}, {1000, "1k"}, {4000, "4k"}, {16000, "16k"}};
    QFont f = p.font();
    f.setPixelSize(theme::kFsSmall);
    p.setFont(f);
    for (const auto &t : ticks) {
        if (t.hz <= fMin || t.hz >= fMax)
            continue;
        const int x = int(w * std::log(t.hz / fMin) / lr);
        p.setPen(theme::color(theme::C::border));
        p.drawLine(x, 0, x, areaH); // gạch dọc mờ
        p.setPen(theme::color(theme::C::textDim));
        int lx = qBound(0, x - 20, w - 40); // giữ nhãn trong khung
        p.drawText(QRect(lx, areaH, 40, labelH), Qt::AlignHCenter | Qt::AlignVCenter, t.txt);
    }

    // ---- logo chìm "HTE ProPlayer" ở nền khung phổ (thay nhãn ở cột nút bên trái,
    // khu trên kéo nhỏ vẫn thấy logo mà không tốn chỗ) ----
    {
        QFont lf(QStringLiteral("Oswald"));
        lf.setBold(true);
        lf.setPixelSize(qBound(12, qMin(w / 7, areaH / 3), 44));
        p.setFont(lf);
        QColor c = theme::color(theme::C::text);
        c.setAlphaF(0.10);
        p.setPen(c);
        p.drawText(QRect(0, 0, w, areaH), Qt::AlignCenter, QStringLiteral("HTE ProPlayer"));
        p.setFont(f);
    }

    if (m_bars.isEmpty())
        return;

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
