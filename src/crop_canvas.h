// Canvas xem trước Crop / Scale: vẽ KHUNG MÀN HÌNH đúng tỉ lệ màn chiếu (Màn 2),
// video đặt vào bằng CÙNG phép tính targetRect() của StageCompositor (sân khấu)
// -> thấy chính xác hình sẽ hiện thế nào. Phần video tràn ra ngoài màn hình
// (sẽ bị cắt) vẫn vẽ mờ bên ngoài khung để biết mất bao nhiêu.
//
// Chỉ là giao diện: kéo chuột / lăn chuột KHÔNG tự đổi Cue, chỉ phát tín hiệu
// panDragged / zoomStepped để hộp thoại chỉnh các thanh trượt sẵn có.
#pragma once

#include "cue.h"

#include <QPointF>
#include <QSize>
#include <QWidget>

class MediaEngine;

class CropCanvas : public QWidget
{
    Q_OBJECT
public:
    explicit CropCanvas(QWidget *parent = nullptr);

    void setSource(MediaEngine *e);
    void setGeometryCue(const Cue &c) { m_geo = c; update(); }
    void setOutputSize(const QSize &s);   // kích thước màn chiếu (px), vd 1920x1080
    void setPlaceholderText(const QString &t) { m_placeholder = t; update(); }

    // Vùng màn chiếu trong widget (đã thu nhỏ, chừa lề để thấy phần tràn).
    QRectF screenRect() const;

signals:
    void panDragged(double dxPercent, double dyPercent); // % bề rộng/cao màn chiếu
    void zoomStepped(int steps);                          // +1 = phóng to 1 nấc
    void resetRequested();                                // nhấp đúp = về giữa

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    MediaEngine *m_src = nullptr;
    Cue m_geo;
    QSize m_out{1920, 1080};
    QString m_placeholder;
    bool m_dragging = false;
    QPointF m_last;
};
