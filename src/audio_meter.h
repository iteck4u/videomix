// Thanh mức âm thanh đơn giản: xanh lá -> vàng -> đỏ theo peak 0..1, có "peak hold"
// rơi chậm. setLevel() gọi liên tục (~8 lần/giây là đủ).
#pragma once

#include <QLinearGradient>
#include <QPainter>
#include <QWidget>

class AudioMeter : public QWidget
{
public:
    explicit AudioMeter(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumWidth(10);
        setMaximumWidth(14);
    }
    void setLevel(float v)
    {
        v = v < 0 ? 0 : (v > 1 ? 1 : v);
        m_level = v;
        if (v > m_hold)
            m_hold = v;
        else
            m_hold = m_hold * 0.90f; // rơi chậm
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const int w = width(), h = height();
        p.fillRect(rect(), QColor("#0b0d10"));

        QLinearGradient g(0, h, 0, 0);
        g.setColorAt(0.0, QColor("#3ED598"));
        g.setColorAt(0.62, QColor("#3ED598"));
        g.setColorAt(0.72, QColor("#E0A500"));
        g.setColorAt(0.86, QColor("#E0A500"));
        g.setColorAt(1.0, QColor("#E8432E"));

        const int lvlH = int(m_level * h);
        p.fillRect(QRect(1, h - lvlH, w - 2, lvlH), g);

        // vạch peak-hold
        const int hy = h - int(m_hold * h);
        p.setPen(QPen(QColor("#EDEEF0"), 1));
        p.drawLine(1, hy, w - 1, hy);

        p.setPen(QColor("#262B33"));
        p.drawRect(0, 0, w - 1, h - 1);
    }

private:
    float m_level = 0.0f;
    float m_hold = 0.0f;
};
