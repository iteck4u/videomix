// Panel danh sách cue video (thay #cuestack bên control.html).
#pragma once

#include "cue.h"

#include <QWidget>
#include <QVector>

class QListWidget;

class CueListWidget : public QWidget
{
    Q_OBJECT
public:
    explicit CueListWidget(QWidget *parent = nullptr);

    void refresh(const QVector<Cue> &cues, int armedIndex, int liveIndex, int listeningIndex,
                 const QString &typeFilter = QString(),
                 const QString &globalEnd = QStringLiteral("next"));

    // TẠM (A2): mở menu chuột phải row 0 rồi CHỦ Ý gọi refresh() (xoá sạch mọi
    // row widget) NGAY TRONG LÚC menu đang mở (menu.exec() bơm nested event
    // loop nên timer vẫn chạy được) — mô phỏng đúng race condition trong báo
    // cáo lỗi. Tự đóng menu sau đó. Nếu hàm này TRẢ VỀ được (không crash) là PASS.
    void dbgRaceMenuVsRefresh(const QVector<Cue> &cues);

    // TẠM/A3: armRequested (Release đầu tiên của double-click) phải NHẸ — đo
    // thật cho thấy gọi refresh() (rebuild + restyle TOÀN BỘ N dòng, kể cả
    // scale lại thumbnail) trên mỗi lần click tốn hàng trăm ms. Hàm này chỉ
    // cập nhật style highlight của ĐÚNG 2 dòng bị đổi (dòng vừa mất armed +
    // dòng vừa được armed), không đụng dòng nào khác, không tạo lại widget.
    void setArmedIndex(int armedIndex);

signals:
    void armRequested(int index);
    void goRequested(int index);        // nháy đúp
    void editRequested(int index);      // ⚙
    void assignKeyRequested(int index); // ⌨
    void loopToggled(int index, bool on);
    void moveRequested(int index, int delta);
    void deleteRequested(int index);
    void renameRequested(int index);    // menu chuột phải

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override; // dòng dùng setItemWidget -> tự bắt click/dblclick

private:
    void showRowMenu(int idx, const QPoint &globalPos);
    QWidget *rowWidgetAt(int idx) const;
    static void applyRowStyle(QWidget *row, int idx, int liveIndex, int armedIndex, int listeningIndex);
    QListWidget *m_list = nullptr;

    // Trạng thái highlight gần nhất do refresh() ghi lại, để setArmedIndex()
    // biết cách tô lại đúng màu (live/listening) cho 2 dòng nó đụng tới.
    int m_lastArmed = -1;
    int m_lastLive = -1;
    int m_lastListening = -1;
};
