#include "spectrum_widget.h"

#include "spectrum_analyzer.h"

#include <QLinearGradient>
#include <QPainter>
#include <QTimer>

#include <cmath>

SpectrumWidget::SpectrumWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumWidth(120);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor("#0e1014"));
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
    p.fillRect(rect(), QColor("#0e1014"));

    const int w = width(), h = height();
    const int labelH = 13;                 // dải dưới cho nhãn Hz
    const int areaH = qMax(10, h - labelH); // vùng vẽ cột

    // ---- nhãn thang tần số (log Hz) — dùng CHUNG công thức với analyzer ----
    const double fMin = SpectrumAnalyzer::kFMin;
    const double fMax = SpectrumAnalyzer::kFMax;
    const double lr = std::log(fMax / fMin);
    struct Tick { double hz; const char *txt; };
    static const Tick ticks[] = {
        {60, "60"}, {250, "250"}, {1000, "1k"}, {4000, "4k"}, {16000, "16k"}};
    p.setPen(QColor("#5a6472"));
    QFont f = p.font();
    f.setPixelSize(9);
    p.setFont(f);
    for (const auto &t : ticks) {
        if (t.hz <= fMin || t.hz >= fMax)
            continue;
        const int x = int(w * std::log(t.hz / fMin) / lr);
        p.setPen(QColor(0x35, 0x3d, 0x49));
        p.drawLine(x, 0, x, areaH); // gạch dọc mờ
        p.setPen(QColor("#6b7684"));
        int lx = qBound(0, x - 20, w - 40); // giữ nhãn trong khung
        p.drawText(QRect(lx, areaH, 40, labelH), Qt::AlignHCenter | Qt::AlignVCenter, t.txt);
    }

    if (m_bars.isEmpty())
        return;

    const int n = m_bars.size();
    const double bw = double(w) / n;

    QLinearGradient g(0, areaH, 0, 0);
    g.setColorAt(0.0, QColor("#1e6f8c"));
    g.setColorAt(0.6, QColor("#46d6ff"));
    g.setColorAt(1.0, QColor("#b8f1ff"));
    p.setPen(Qt::NoPen);
    p.setBrush(g);

    for (int i = 0; i < n; ++i) {
        const int bh = qMax(1, int(m_bars[i] * (areaH - 2)));
        const double x = i * bw;
        p.drawRoundedRect(QRectF(x + 1, areaH - bh, bw - 2, bh), 2, 2);
    }
}
