// Thanh âm lượng có vạch đỏ ở 100% và "khựng" lại ở 100% khi kéo bằng chuột:
// kéo tới gần 100% thì dính vào 100%, phải kéo thêm một đoạn mới qua được.
// Bấm đúp để về 100%. Phím mũi tên vẫn chỉnh từng 1% bình thường.
#pragma once

#include <QSlider>

class VolumeSlider : public QSlider
{
    Q_OBJECT
public:
    explicit VolumeSlider(QWidget *parent = nullptr);

    void setMarkValue(int v) { m_mark = v; update(); }
    void setDetent(int units) { m_detent = units; }

protected:
    void paintEvent(QPaintEvent *ev) override;
    void mouseDoubleClickEvent(QMouseEvent *ev) override;

private:
    int m_mark = 100;   // vị trí vạch đỏ / điểm khựng
    int m_detent = 4;   // trong khoảng ±4% quanh 100% thì dính vào 100%
};
