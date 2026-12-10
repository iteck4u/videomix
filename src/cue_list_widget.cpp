#include "cue_list_widget.h"
#include "app_icons.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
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

        auto *row = new QWidget;
        row->setObjectName("cueRow");
        row->setProperty("cueIndex", i);
        row->setCursor(Qt::PointingHandCursor);
        row->installEventFilter(this);
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(8, 5, 6, 5);
        h->setSpacing(7);

        auto *num = new QLabel(QString("%1").arg(i + 1, 2, 10, QChar('0')));
        num->setObjectName("mono");
        num->setFixedWidth(20);
        num->setAttribute(Qt::WA_TransparentForMouseEvents);
        h->addWidget(num);

        auto *thumb = new QLabel;
        thumb->setFixedSize(46, 26);
        thumb->setAlignment(Qt::AlignCenter);
        thumb->setAttribute(Qt::WA_TransparentForMouseEvents);
        if (c.isCapture()) {
            // Nguồn sống -> không có thumbnail; dán nhãn TRỰC TIẾP đỏ.
            thumb->setStyleSheet("background:#2a0f0f; border:1px solid #E8432E; border-radius:3px;"
                                 " color:#ff8a72; font-size:8px; font-weight:700;");
            thumb->setText("● LIVE");
        } else {
            thumb->setStyleSheet("background:#0b0d10; border:1px solid #2a2f37; border-radius:3px;");
            if (!c.thumb.isNull())
                thumb->setPixmap(
                    c.thumb.scaled(46, 26, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
            else
                thumb->setText(c.type == "audio" ? "♪" : "▶");
        }
        // Badge phím tắt — CÙNG kiểu với hướng Âm thanh (viền cam, bo góc, chữ to đậm).
        if (i != listeningIndex && !c.hotkey.isEmpty()) {
            auto *hk = new QLabel(c.hotkey, thumb);
            hk->setStyleSheet("background:rgba(11,13,16,0.82); color:#FF6A2B; font-weight:800;"
                              " font-size:16px; border:1px solid #FF6A2B; border-radius:5px;"
                              " padding:0px 6px;");
            hk->setAttribute(Qt::WA_TransparentForMouseEvents);
            hk->adjustSize();
            hk->move(1, 1);
            hk->raise();
        }
        h->addWidget(thumb);

        auto *info = new QVBoxLayout;
        info->setSpacing(1);

        // Đang chờ gán phím -> hiện chữ nhắc nổi bật y như hướng Âm thanh
        // ("Nhấn phím…", nền cam), thay cho tên + meta.
        if (i == listeningIndex) {
            auto *hint = new QLabel(QStringLiteral("⌨  Nhấn phím…"));
            hint->setStyleSheet("background:rgba(255,106,43,0.92); color:#160800; font-size:12px;"
                                " font-weight:700; padding:2px 8px; border-radius:4px;");
            hint->setAttribute(Qt::WA_TransparentForMouseEvents);
            info->addWidget(hint);
            info->addStretch();
            h->addLayout(info, 1);
        } else {
        auto *name = new QLabel(c.name);
        name->setStyleSheet("font-weight:600;");
        name->setTextInteractionFlags(Qt::NoTextInteraction);
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        {
            QFontMetrics fm(name->font());
            name->setText(fm.elidedText(c.name, Qt::ElideRight, 150));
            name->setToolTip(c.name);
        }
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
        // "Khi hết video": ẩn trường hợp phổ biến (theo mặc định = kế tiếp); còn lại
        // hiện icon (↩ = đang theo mặc định chung). Giống hướng Âm thanh.
        if (!c.isCapture()) {
            const bool endIsDefault = c.endBehavior.isEmpty();
            const QString beh = endIsDefault ? gEnd : c.endBehavior;
            if (!(endIsDefault && beh == "next"))
                meta += QString("  %1%2").arg(endIsDefault ? QStringLiteral("↩") : QString(),
                                              beh == "loop" ? QStringLiteral("🔁")
                                                            : (beh == "stop" ? QStringLiteral("⏹")
                                                                             : QStringLiteral("⏭")));
        }
        auto *metaLbl = new QLabel(meta);
        metaLbl->setObjectName("mono");
        metaLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        metaLbl->setStyleSheet(c.isCapture() ? "font-size:10px; color:#ff8a72;" : "font-size:10px;");
        {
            QFontMetrics fm(metaLbl->font());
            metaLbl->setToolTip(meta);
            metaLbl->setText(fm.elidedText(meta, Qt::ElideRight, 150));
        }
        info->addWidget(name);
        info->addWidget(metaLbl);
        h->addLayout(info, 1);
        } // hết nhánh "không phải đang chờ gán phím"

        // Nút Lặp: cùng cỡ/khu vực với ⌨ ⚙ ✕; bật -> nền cam accent, tắt -> mờ viền xám.
        // Nguồn capture chạy liên tục -> không có khái niệm "lặp", ẩn nút.
        if (!c.isCapture()) {
            auto *loop = new QPushButton;
            setUiIcon(loop, "refresh-cw", 14);
            loop->setObjectName("loopBtn");
            loop->setCheckable(true);
            loop->setFixedWidth(26);
            const bool loopOn = (c.endBehavior == QLatin1String("loop"));
            loop->setChecked(loopOn);
            loop->setToolTip(loopOn ? "Đang LẶP cue này — bấm để về mặc định chung"
                                    : "Bấm để LẶP lại cue này (ghi đè mặc định)");
            connect(loop, &QPushButton::toggled, this, [this, i](bool on) { emit loopToggled(i, on); });
            h->addWidget(loop);
        } else {
            h->addSpacing(26 + 7); // giữ canh lề thẳng với các dòng file
        }

        auto addBtn = [&](const char *icon, const QString &tip, auto slot) {
            auto *b = new QPushButton;
            setUiIcon(b, icon, 14);
            b->setObjectName("rowBtn");
            b->setToolTip(tip);
            b->setFixedWidth(24);
            connect(b, &QPushButton::clicked, this, slot);
            h->addWidget(b);
        };
        addBtn("keyboard", "Gán phím tắt", [this, i]() { emit assignKeyRequested(i); });
        addBtn("settings", "Cắt đoạn / Crop / Scale", [this, i]() { emit editRequested(i); });
        addBtn("trash", "Xóa (chuột phải để di chuyển)", [this, i]() { emit deleteRequested(i); });

        // Viền / nền trạng thái (viền trái dày như bản Electron)
        applyRowStyle(row, i, liveIndex, armedIndex, listeningIndex);

        auto *item = new QListWidgetItem(m_list);
        item->setSizeHint(QSize(0, 46));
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
    QString leftBar = "#1F232B", bg = "#1B1F26";
    if (idx == liveIndex) {
        leftBar = "#E8432E";
        bg = "#22161a";
    } else if (idx == armedIndex) {
        leftBar = "#46D6FF";
        bg = "#182430";
    }
    row->setObjectName("cueRow");
    if (idx == listeningIndex) {
        // Đang chờ gán phím -> viền ĐỨT NÉT cam quanh cả dòng, y như tile hướng
        // Âm thanh ([state="listening"] = 2px dashed #FF6A2B).
        row->setStyleSheet("#cueRow{background:#241a12; border:2px dashed #FF6A2B; border-radius:5px;}");
    } else {
        row->setStyleSheet(QString("#cueRow{background:%1; border-left:3px solid %2; border-radius:5px;}")
                                .arg(bg, leftBar));
    }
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
