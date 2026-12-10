#include "cue_list_widget.h"
#include "app_icons.h"
#include "elide_label.h"
#include "theme.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>

static QString fmt(qint64 ms)
{
    if (ms <= 0)
        return QStringLiteral("0:00");
    const QTime t = QTime(0, 0).addMSecs(int(ms));
    return t.hour() > 0 ? t.toString("h:mm:ss") : t.toString("m:ss");
}

static QString rangeLabel(const Cue &c)
{
    if (c.hasTrim()) {
        const QString out = c.outPointMs >= 0 ? fmt(c.outPointMs)
                                              : (c.durationMs > 0 ? fmt(c.durationMs) : "--:--");
        return fmt(c.inPointMs) + "–" + out;
    }
    return c.durationMs > 0 ? fmt(c.durationMs) : "--:--";
}

CueListWidget::CueListWidget(QWidget *parent) : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_list = new QListWidget(this);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setUniformItemSizes(false);
    lay->addWidget(m_list);

    // Mỗi dòng là 1 QWidget đặt qua setItemWidget -> QListWidget KHÔNG nhận được
    // click/dblclick trên dòng. Bắt trực tiếp qua eventFilter (xem eventFilter()).
    // Giữ customContextMenuRequested làm dự phòng cho vùng trống.
    connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        QListWidgetItem *it = m_list->itemAt(p);
        if (it)
            showRowMenu(m_list->row(it), m_list->viewport()->mapToGlobal(p));
    });
}

void CueListWidget::showRowMenu(int idx, const QPoint &globalPos)
{
    QMenu menu(this);
    menu.addAction(uiIcon("play"), "Phát ngay", this, [this, idx]() { emit goRequested(idx); });
    menu.addAction(uiIcon("pencil"), "Đổi tên hiển thị", this, [this, idx]() { emit renameRequested(idx); });
    menu.addAction(uiIcon("settings"), "Cắt đoạn / Crop / Scale", this, [this, idx]() { emit editRequested(idx); });
    menu.addSeparator();
    menu.addAction(uiIcon("arrow-up"), "Lên trên", this, [this, idx]() { emit moveRequested(idx, -1); });
    menu.addAction(uiIcon("arrow-down"), "Xuống dưới", this, [this, idx]() { emit moveRequested(idx, 1); });
    menu.addAction(uiIcon("trash"), "Xóa cue", this, [this, idx]() { emit deleteRequested(idx); });
    menu.exec(globalPos);
}

bool CueListWidget::eventFilter(QObject *obj, QEvent *ev)
{
    auto *w = qobject_cast<QWidget *>(obj);
    if (w && w->objectName() == QLatin1String("cueRow")) {
        const int idx = w->property("cueIndex").toInt();
        switch (ev->type()) {
        case QEvent::MouseButtonRelease: {
            auto *me = static_cast<QMouseEvent *>(ev);
            if (me->button() == Qt::LeftButton)
                emit armRequested(idx); // 1 lần bấm = chọn
            return false;
        }
        case QEvent::MouseButtonDblClick: {
            auto *me = static_cast<QMouseEvent *>(ev);
            if (me->button() == Qt::LeftButton)
                emit goRequested(idx); // nháy đúp = phát ngay (arm + GO) — MỌI loại cue
            return true;
        }
        case QEvent::ContextMenu: {
            // KHÔNG gọi showRowMenu() (menu.exec() = nested event loop) NGAY
            // trong lúc đang xử lý event của w — nếu 1 nguồn khác gọi refresh()
            // (m_list->clear()) trong lúc menu đang mở, "w" (và mọi row widget
            // khác) bị hủy NGAY TRONG call stack hiện tại -> khi menu đóng, Qt
            // tiếp tục xử lý event gốc trên "obj" đã thành con trỏ rác -> crash.
            // Dời việc mở menu ra 1 vòng lặp sự kiện MỚI (singleShot 0) + chỉ
            // giữ lại GIÁ TRỊ idx (không giữ con trỏ), kiểm tra lại index còn
            // hợp lệ ngay trước khi dùng.
            auto *ce = static_cast<QContextMenuEvent *>(ev);
            const QPoint pos = ce->globalPos();
            const int idxCopy = idx;
            QTimer::singleShot(0, this, [this, idxCopy, pos]() {
                if (idxCopy < 0 || idxCopy >= m_list->count())
                    return; // danh sách có thể đã đổi giữa lúc event gốc xảy ra và lúc này
                showRowMenu(idxCopy, pos);
            });
            return true;
        }
        default:
            break;
        }
    }
    return QWidget::eventFilter(obj, ev);
}

void CueListWidget::dbgRaceMenuVsRefresh(const QVector<Cue> &cues)
{
    // Trong lúc showRowMenu(0,...)->menu.exec() đang block (vẫn bơm event loop):
    // 1) refresh() sau 150ms — xoá sạch row widget (đúng kịch bản bug: 1 nguồn
    //    khác gọi refresh() giữa lúc menu đang mở).
    // 2) tự đóng menu sau 400ms (tìm qua activePopupWidget()) để exec() trả về.
    QTimer::singleShot(150, this, [this, cues]() { refresh(cues, -1, -1, -1); });
    QTimer::singleShot(400, this, []() {
        if (QWidget *w = QApplication::activePopupWidget())
            w->close();
    });
    showRowMenu(0, mapToGlobal(QPoint(20, 20)));
    // Chạy tới được đây (exec() đã trả về, không crash) => PASS.
}

void CueListWidget::refresh(const QVector<Cue> &cues, int armedIndex, int liveIndex, int listeningIndex,
                           const QString &typeFilter, const QString &globalEnd)
{
    const QString gEnd = globalEnd.isEmpty() ? QStringLiteral("next") : globalEnd;
    m_list->clear();
    for (int i = 0; i < cues.size(); ++i) {
        const Cue &c = cues[i];

        // Dong cue 2 tang de vua cot hep (min 220px) ma nut van >= 32px:
        //   tren:  so · thumbnail · ten / thong tin (tu rut gon theo do rong that)
        //   duoi:  [Lap] [Phim] [Cat/Crop] [Xoa]  - 32px, cach nhau 8px, canh phai.
        // Mau / vien / trang thai: QSS #cueRow[state=...] (style.qss).
        auto *row = new QWidget;
        row->setObjectName("cueRow");
        row->setProperty("cueIndex", i);
        row->setCursor(Qt::PointingHandCursor);
        row->installEventFilter(this);
        auto *rv = new QVBoxLayout(row);
        rv->setContentsMargins(theme::kSp8, theme::kSp8, theme::kSp8, theme::kSp8);
        rv->setSpacing(theme::kSp4);
        auto *h = new QHBoxLayout;
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(theme::kSp8);
        rv->addLayout(h);

        auto *num = new QLabel(QString("%1").arg(i + 1, 2, 10, QChar('0')));
        num->setObjectName("mono");
        num->setFixedWidth(20);
        num->setAttribute(Qt::WA_TransparentForMouseEvents);
        h->addWidget(num);

        auto *thumb = new QLabel;
        thumb->setObjectName("cueThumb");
        thumb->setFixedSize(46, 26);
        thumb->setAlignment(Qt::AlignCenter);
        thumb->setAttribute(Qt::WA_TransparentForMouseEvents);
        if (c.isCapture()) {
            // Nguon song -> khong co thumbnail; dan nhan LIVE do.
            thumb->setProperty("capture", true);
            thumb->setText("● LIVE");
        } else {
            if (!c.thumb.isNull())
                thumb->setPixmap(
                    c.thumb.scaled(46, 26, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
            else
                thumb->setText(c.type == "audio" ? "♪" : "▶");
        }
        // Badge phim tat — CUNG kieu voi huong Am thanh (QSS #hotkeyBadge).
        if (i != listeningIndex && !c.hotkey.isEmpty()) {
            auto *hk = new QLabel(c.hotkey, thumb);
            hk->setObjectName("hotkeyBadge");
            hk->setAttribute(Qt::WA_TransparentForMouseEvents);
            hk->ensurePolished();
            hk->adjustSize();
            hk->move(1, 1);
            hk->raise();
        }
        h->addWidget(thumb);

        auto *info = new QVBoxLayout;
        info->setSpacing(2);

        // Dang cho gan phim -> hien chu nhac noi bat y nhu huong Am thanh
        // ("Nhan phim…", nen cam), thay cho ten + meta.
        if (i == listeningIndex) {
            auto *hint = new QLabel(QStringLiteral("⌨  Nhấn phím…"));
            hint->setObjectName("listenHint");
            hint->setAttribute(Qt::WA_TransparentForMouseEvents);
            info->addWidget(hint);
            info->addStretch();
            h->addLayout(info, 1);
        } else {
        auto *name = new ElideLabel(c.name);
        name->setObjectName("rowName");
        name->setToolTip(c.name);
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        QString meta;
        if (c.isCapture()) {
            meta = "📷 " + (c.captureVideoDev.isEmpty() ? QStringLiteral("Capture") : c.captureVideoDev);
            if (!c.captureAudioDev.isEmpty())
                meta += "  + tiếng";
        } else {
            meta = rangeLabel(c);
        }
        if (i == liveIndex)
            meta += "  · ON AIR";
        if (c.isCropped())
            meta += "  · crop";
        // "Khi het video": an truong hop pho bien (theo mac dinh = ke tiep); con lai
        // hien icon (↩ = dang theo mac dinh chung). Giong huong Am thanh.
        if (!c.isCapture()) {
            const bool endIsDefault = c.endBehavior.isEmpty();
            const QString beh = endIsDefault ? gEnd : c.endBehavior;
            if (!(endIsDefault && beh == "next"))
                meta += QString("  %1%2").arg(endIsDefault ? QStringLiteral("↩") : QString(),
                                              beh == "loop" ? QStringLiteral("🔁")
                                                            : (beh == "stop" ? QStringLiteral("⏹")
                                                                             : QStringLiteral("⏭")));
        }
        auto *metaLbl = new ElideLabel(meta);
        metaLbl->setObjectName("rowMeta");
        metaLbl->setProperty("capture", c.isCapture());
        metaLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        metaLbl->setToolTip(meta);
        info->addWidget(name);
        info->addWidget(metaLbl);
        h->addLayout(info, 1);
        } // het nhanh "khong phai dang cho gan phim"

        auto *btns = new QHBoxLayout;
        btns->setContentsMargins(0, 0, 0, 0);
        btns->setSpacing(theme::kSp8);
        btns->addStretch(1);
        rv->addLayout(btns);

        // Nut Lap: cung co/khu vuc voi ⌨ ⚙ ✕; bat -> nen cam, tat -> vien xam.
        // Nguon capture chay lien tuc -> khong co khai niem "lap", an nut.
        if (!c.isCapture()) {
            auto *loop = new QPushButton;
            setUiIcon(loop, "refresh-cw", 16);
            loop->setObjectName("loopBtn");
            loop->setCheckable(true);
            loop->setFixedWidth(theme::kControlH);
            const bool loopOn = (c.endBehavior == QLatin1String("loop"));
            loop->setChecked(loopOn);
            loop->setToolTip(loopOn ? "Đang LẶP cue này — bấm để về mặc định chung"
                                    : "Bấm để LẶP lại cue này (ghi đè mặc định)");
            connect(loop, &QPushButton::toggled, this, [this, i](bool on) { emit loopToggled(i, on); });
            btns->addWidget(loop);
        }

        auto addBtn = [&](const char *icon, const QString &tip, auto slot) {
            auto *b = new QPushButton;
            setUiIcon(b, icon, 16);
            b->setObjectName("rowBtn");
            b->setToolTip(tip);
            b->setAccessibleName(tip);
            b->setFixedWidth(theme::kControlH);
            connect(b, &QPushButton::clicked, this, slot);
            btns->addWidget(b);
        };
        addBtn("keyboard", "Gán phím tắt", [this, i]() { emit assignKeyRequested(i); });
        addBtn("settings", "Cắt đoạn / Crop / Scale", [this, i]() { emit editRequested(i); });
        addBtn("trash", "Xóa (chuột phải để di chuyển)", [this, i]() { emit deleteRequested(i); });

        // Vien / nen trang thai (vien trai day nhu ban Electron)
        applyRowStyle(row, i, liveIndex, armedIndex, listeningIndex);

        auto *item = new QListWidgetItem(m_list);
        item->setSizeHint(QSize(0, row->sizeHint().height()));
        m_list->addItem(item);
        m_list->setItemWidget(item, row);

        if (!typeFilter.isEmpty() && c.type != typeFilter)
            item->setHidden(true);
    }
    if (armedIndex >= 0 && armedIndex < m_list->count())
        m_list->setCurrentRow(armedIndex);

    m_lastArmed = armedIndex;
    m_lastLive = liveIndex;
    m_lastListening = listeningIndex;
}

void CueListWidget::applyRowStyle(QWidget *row, int idx, int liveIndex, int armedIndex, int listeningIndex)
{
    // Chi doi property "state"; mau nam o style.qss (#cueRow[state=...]).
    //   live = do, armed = cyan, listening (cho gan phim) = vien dut net cam.
    const char *state = idx == listeningIndex ? "listening"
                        : idx == liveIndex    ? "live"
                        : idx == armedIndex   ? "armed"
                                              : "";
    row->setObjectName("cueRow");
    if (row->property("state").toString() == QLatin1String(state) && row->property("state").isValid())
        return;
    row->setProperty("state", QString::fromLatin1(state));
    row->style()->unpolish(row);
    row->style()->polish(row);
    row->update();
}

QWidget *CueListWidget::rowWidgetAt(int idx) const
{
    if (idx < 0 || idx >= m_list->count())
        return nullptr;
    return m_list->itemWidget(m_list->item(idx));
}

void CueListWidget::setArmedIndex(int armedIndex)
{
    if (armedIndex == m_lastArmed) {
        if (armedIndex >= 0 && m_list->currentRow() != armedIndex)
            m_list->setCurrentRow(armedIndex);
        return;
    }
    const int oldArmed = m_lastArmed;
    m_lastArmed = armedIndex;
    // Chỉ tô lại ĐÚNG 2 dòng bị đổi (dòng cũ mất armed + dòng mới được armed)
    // — không đụng widget/style của bất kỳ dòng nào khác, không gọi refresh().
    if (QWidget *oldRow = rowWidgetAt(oldArmed))
        applyRowStyle(oldRow, oldArmed, m_lastLive, armedIndex, m_lastListening);
    if (QWidget *newRow = rowWidgetAt(armedIndex))
        applyRowStyle(newRow, armedIndex, m_lastLive, armedIndex, m_lastListening);
    if (armedIndex >= 0 && armedIndex < m_list->count())
        m_list->setCurrentRow(armedIndex);
}
