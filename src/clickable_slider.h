// QSlider bấm-để-nhảy: bấm 1 phát vào bất kỳ đâu trên rãnh là con trỏ nhảy tới
// đúng vị trí đó (mặc định QSlider chỉ "page step" từng nấc). Kéo tay cầm vẫn
// hoạt động bình thường. Dùng cho thanh tua.
#pragma once

#include <QMouseEvent>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionSlider>

class ClickableSlider : public QSlider
{
public:
    using QSlider::QSlider;

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && maximum() > minimum()) {
            QStyleOptionSlider opt;
            initStyleOption(&opt);
            const QRect handle =
                style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, this);
            if (!handle.contains(e->position().toPoint())) {
                const QRect groove =
                    style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderGroove, this);
                const int span = groove.width() - handle.width();
                const int pos = int(e->position().x()) - groove.x() - handle.width() / 2;
                const int val =
                    QStyle::sliderValueFromPosition(minimum(), maximum(), pos, span, opt.upsideDown);
                setValue(val);
                // giả lập 1 lượt kéo -> nhận đúng luồng seek (sliderPressed/Released)
                emit sliderPressed();
                emit sliderMoved(val);
                emit sliderReleased();
                e->accept();
                return;
            }
        }
        QSlider::mousePressEvent(e);
    }
};
