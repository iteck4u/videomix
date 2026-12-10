#include "seek_bar.h"
#include "theme.h"

#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>

SeekBar::SeekBar(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(theme::kSp24); // de bam/keo (bang chieu cao QSlider)
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void SeekBar::setPlayhead(qint64 timeMs, qint64 lengthMs)
{
    m_t = qMax<qint64>(0, timeMs);
    if (lengthMs >= 0)
        m_len = lengthMs;
    if (m_len > 0)
        m_t = qMin(m_t, m_len);
    update();
}

qint64 SeekBar::xToMs(int x) const
{
    const int w = width();
    if (m_len <= 0 || w <= 0)
        return 0;
    return qBound<qint64>(0, qint64(double(x) / w * m_len), m_len);
}

int SeekBar::msToX(qint64 ms) const
{
    if (m_len <= 0)
        return 0;
    return int(double(ms) / m_len * width());
}

void SeekBar::seekToX(int x)
{
    if (m_len <= 0)
        return;
    m_t = xToMs(x);
    emit seekRequested(m_t);
    update();
}

void SeekBar::mousePressEvent(QMouseEvent *e)
{
    if (m_len <= 0 || e->button() != Qt::LeftButton)
        return;
    m_drag = true;
    emit seekPressed();
    seekToX(int(e->position().x()));
}

void SeekBar::mouseMoveEvent(QMouseEvent *e)
{
    if (m_drag)
        seekToX(int(e->position().x()));
}

void SeekBar::mouseReleaseEvent(QMouseEvent *e)
{
    if (!m_drag)
        return;
    m_drag = false;
    if (m_len > 0)
        emit seekRequested(xToMs(int(e->position().x()))); // chốt vị trí cuối
    emit seekReleased();
}

void SeekBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int w = width(), h = height();
    const int gy = (h - kGroove) / 2;

    // rãnh nền (phần chưa phát) — mờ tối như thanh trượt thường
    const QRectF groove(0, gy, w, kGroove);
    p.setPen(Qt::NoPen);
    p.setBrush(theme::color(theme::C::bg3)); // = ranh QSlider (@bg3)
    p.drawRoundedRect(groove, kGroove / 2.0, kGroove / 2.0);

    if (m_len <= 0)
        return;

    const int headX = qBound(0, msToX(m_t), w);

    // phần đã phát — GRADIENT nhạt ở 0:00, đậm nhất ngay sát chấm tròn
    if (headX > 0) {
        QLinearGradient g(0, 0, headX, 0);
        const QColor armed = theme::color(theme::C::armed);
        g.setColorAt(0.0, armed.darker(300));
        g.setColorAt(0.55, armed.darker(140));
        g.setColorAt(1.0, armed);
        p.setBrush(g);
        p.drawRoundedRect(QRectF(0, gy, headX, kGroove), kGroove / 2.0, kGroove / 2.0);
    }

    // chấm tròn (knob) tại vị trí đang chạy
    const int cx = qBound(kKnobR, headX, w - kKnobR);
    p.setBrush(theme::color(theme::C::text));
    p.setPen(QPen(theme::color(theme::C::armed), 2));
    p.drawEllipse(QPointF(cx, h / 2.0), kKnobR, kKnobR);
}
