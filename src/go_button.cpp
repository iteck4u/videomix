#include "go_button.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

GoButton::GoButton(QWidget *parent) : QWidget(parent)
{
    setFixedSize(80, 80);
    setCursor(Qt::PointingHandCursor);
}

void GoButton::setProgress(double f)
{
    m_prog = qBound(0.0, f, 1.0);
    update();
}

void GoButton::setEnabledGo(bool on)
{
    m_enabled = on;
    setCursor(on ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void GoButton::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_enabled) {
        m_down = true;
        update();
    }
}

void GoButton::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_down && e->button() == Qt::LeftButton) {
        m_down = false;
        update();
        if (m_enabled && rect().contains(e->pos()))
            emit clicked();
    }
}

void GoButton::enterEvent(QEnterEvent *)
{
    m_hover = true;
    update();
}
void GoButton::leaveEvent(QEvent *)
{
    m_hover = false;
    update();
}

void GoButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = rect().adjusted(2, 2, -2, -2);

    // vòng tiến trình
    p.setPen(QPen(QColor("#1F232B"), 5, Qt::SolidLine, Qt::FlatCap));
    p.drawArc(r, 0, 360 * 16);
    if (m_prog > 0.0) {
        p.setPen(QPen(QColor("#FF6A2B"), 5, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(r, 90 * 16, int(-m_prog * 360 * 16));
    }

    // đĩa GO
    const QRectF disc = r.adjusted(8, 8, -8, -8);
    if (m_enabled) {
        QRadialGradient g(disc.center() - QPointF(disc.width() * 0.15, disc.height() * 0.2),
                          disc.width() * 0.75);
        g.setColorAt(0.0, QColor("#ff9a5f"));
        g.setColorAt(0.65, QColor("#FF6A2B"));
        g.setColorAt(1.0, QColor("#e2551b"));
        p.setBrush(g);
    } else {
        p.setBrush(QColor("#2A2E35"));
    }
    p.setPen(Qt::NoPen);
    if (m_down)
        p.setOpacity(0.85);
    p.drawEllipse(disc);

    p.setOpacity(1.0);
    p.setPen(m_enabled ? QColor("#160800") : QColor("#565C66"));
    QFont f("Oswald");
    f.setPointSize(13);
    f.setBold(true);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 1.5);
    p.setFont(f);
    p.drawText(disc, Qt::AlignCenter, "GO");
}
