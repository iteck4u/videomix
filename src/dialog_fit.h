// Giúp hộp thoại dài không tràn khỏi màn hình nhỏ / độ phân giải thấp: nội dung
// đặt trong QScrollArea, nút Xong/Hủy nằm NGOÀI vùng cuộn (luôn thấy được), và
// kích thước bị kẹp theo vùng làm việc của màn hình (đã trừ taskbar).
#pragma once

#include <QDialog>
#include <QFrame>
#include <QGuiApplication>
#include <QScreen>
#include <QScrollArea>
#include <QVBoxLayout>

namespace dialogfit {

// Tạo layout ngoài (cho dialog) + vùng cuộn; trả về layout NỘI DUNG để add widget.
// `outer` nhận layout ngoài để add hàng nút ở đáy.
inline QVBoxLayout *makeScrollable(QDialog *dlg, QVBoxLayout **outer)
{
    auto *o = new QVBoxLayout(dlg);
    auto *scroll = new QScrollArea(dlg);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea{background:transparent;border:none;}");
    auto *content = new QWidget(scroll);
    content->setObjectName("dialogFitContent");
    content->setStyleSheet("#dialogFitContent{background:transparent;}");
    scroll->viewport()->setAutoFillBackground(false);
    auto *root = new QVBoxLayout(content);
    root->setContentsMargins(0, 0, 6, 0); // chừa chỗ cho thanh cuộn dọc
    scroll->setWidget(content);
    o->addWidget(scroll, 1);
    *outer = o;
    return root;
}

// Đặt kích thước mong muốn nhưng không vượt vùng làm việc của màn hình.
inline void fitToScreen(QDialog *dlg, int w, int h)
{
    QScreen *s = nullptr;
    if (QWidget *p = dlg->parentWidget())
        s = p->screen();
    if (!s)
        s = QGuiApplication::primaryScreen();
    if (s) {
        const QRect a = s->availableGeometry();
        w = qMin(w, a.width() - 40);
        h = qMin(h, a.height() - 40);
    }
    dlg->resize(w, h);
}

} // namespace dialogfit
