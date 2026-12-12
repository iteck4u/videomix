#include "volume_slider.h"

#include <QCoreApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionSlider>

#include <cstdlib>

VolumeSlider::VolumeSlider(QWidget *parent) : QSlider(Qt::Horizontal, parent)
{
    setToolTip(QCoreApplication::translate("VolumeSlider", "Vạch đỏ = 100%. Kéo gần tới sẽ dính ở 100%. Bấm đúp để về 100%."));
    // Chỉ khựng khi KÉO bằng chuột; phím mũi tên / cuộn chuột vẫn đi từng nấc.
    connect(this, &QSlider::sliderMoved, this, [this](int v) {
        if (v != m_mark && std::abs(v - m_mark) <= m_detent && m_mark >= minimum() && m_mark <= maximum())
            setSliderPosition(m_mark);
    });
}

void VolumeSlider::mouseDoubleClickEvent(QMouseEvent *ev)
{
    if (ev->button() == Qt::LeftButton && m_mark >= minimum() && m_mark <= maximum()) {
        setValue(m_mark);
        ev->accept();
        return;
    }
    QSlider::mouseDoubleClickEvent(ev);
}

void VolumeSlider::paintEvent(QPaintEvent *ev)
{
    QSlider::paintEvent(ev);
    if (m_mark < minimum() || m_mark > maximum() || orientation() != Qt::Horizontal)
        return;

    QStyleOptionSlider opt;
    initStyleOption(&opt);
    const QRect groove = style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderGroove, this);
    const QRect handle = style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, this);
    // Tâm nút kéo chạy trong [groove.left + handle/2, groove.right - handle/2].
    const int span = qMax(1, groove.width() - handle.width());
    const int x = groove.left() + handle.width() / 2
                  + QStyle::sliderPositionFromValue(minimum(), maximum(), m_mark, span, opt.upsideDown);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    QPen pen(QColor(230, 50, 50));
    pen.setWidth(2);
    p.setPen(pen);
    const int top = qMax(0, groove.center().y() - 8);
    const int bottom = qMin(height() - 1, groove.center().y() + 8);
    p.drawLine(x, top, x, bottom);
}
