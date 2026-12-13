#include "track_grid_widget.h"
#include "theme.h"
#include "app_icons.h"
#include "elide_label.h"

#include <QCoreApplication>
#include <QContextMenuEvent>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QStringList>
#include <QTime>
#include <QVBoxLayout>

static QString fmt(qint64 ms)
{
    if (ms <= 0)
        return QStringLiteral("--:--");
    const QTime t = QTime(0, 0).addMSecs(int(ms));
    return t.hour() > 0 ? t.toString("h:mm:ss") : t.toString("mm:ss");
}

TrackGridWidget::TrackGridWidget(QWidget *parent) : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_list = new QListWidget(this);
    m_list->setViewMode(QListWidget::IconMode);
    m_list->setMovement(QListView::Static);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setWrapping(true);
    m_list->setSpacing(8);
    m_list->setUniformItemSizes(true);
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setFocusPolicy(Qt::NoFocus);
    lay->addWidget(m_list);

    // Ô nhạc dùng setItemWidget nên list KHÔNG nhận được click/double-click —
    // bắt sự kiện chuột trực tiếp trên từng ô qua eventFilter.
}

void TrackGridWidget::showTileMenu(int idx, const QPoint &globalPos)
{
    QMenu menu(this);
    menu.addAction(uiIcon("play"), QCoreApplication::translate("TrackGrid", "Phát ngay"), this, [this, idx]() { emit goRequested(idx); });
    menu.addAction(uiIcon("keyboard"), QCoreApplication::translate("TrackGrid", "Gán phím tắt"), this, [this, idx]() { emit assignKeyRequested(idx); });
    menu.addAction(uiIcon("settings"), QCoreApplication::translate("TrackGrid", "Âm lượng / cắt đoạn / fade"), this, [this, idx]() { emit editRequested(idx); });
    menu.addAction(uiIcon("pencil"), QCoreApplication::translate("TrackGrid", "Đổi tên hiển thị"), this, [this, idx]() { emit renameRequested(idx); });
    menu.addSeparator();
    menu.addAction(uiIcon("arrow-up"), QCoreApplication::translate("TrackGrid", "Lên"), this, [this, idx]() { emit moveRequested(idx, -1); });
    menu.addAction(uiIcon("arrow-down"), QCoreApplication::translate("TrackGrid", "Xuống"), this, [this, idx]() { emit moveRequested(idx, 1); });
    menu.addAction(uiIcon("trash"), QCoreApplication::translate("TrackGrid", "Xóa bài"), this, [this, idx]() { emit deleteRequested(idx); });
    menu.exec(globalPos);
}

bool TrackGridWidget::eventFilter(QObject *obj, QEvent *ev)
{
    auto *w = qobject_cast<QWidget *>(obj);
    if (w && w->objectName() == "trackTile") {
        const int idx = w->property("trackIndex").toInt();
        switch (ev->type()) {
        case QEvent::MouseButtonRelease: {
            auto *me = static_cast<QMouseEvent *>(ev);
            if (me->button() == Qt::LeftButton)
                emit armRequested(idx);
            return false;
        }
        case QEvent::MouseButtonDblClick: {
            auto *me = static_cast<QMouseEvent *>(ev);
            if (me->button() == Qt::LeftButton)
                emit goRequested(idx);
            return true;
        }
        case QEvent::ContextMenu: {
            auto *ce = static_cast<QContextMenuEvent *>(ev);
            showTileMenu(idx, ce->globalPos());
            return true;
        }
        default:
            break;
        }
    }
    return QWidget::eventFilter(obj, ev);
}

void TrackGridWidget::refresh(const QVector<Track> &tracks, int armed, int live, int listeningKey,
                             const QString &globalEnd)
{
    m_tracks = tracks;
    m_armed = armed;
    m_live = live;
    m_listeningKey = listeningKey;
    m_globalEnd = globalEnd;
    // Cao thêm cho đủ 4 hàng (phím/loại · tên · thời lượng · nhãn fade/cắt) ở mọi cỡ ô.
    // Chữ to hơn 100% -> ô cao thêm cho tên bài và thời lượng khỏi bị cắt.
    const int tileHeight = qMax(88, (m_tileWidth * 92 + 70) / 140 + 12) + qMax(0, (m_textPct - 100) * 2 / 5);
    // Cỡ chữ riêng (đè font-size của style.qss chỉ cho nhãn này).
    const auto sized = [this](int basePx) {
        return QStringLiteral("font-size: %1px;").arg(qMax(8, basePx * m_textPct / 100));
    };
    const QString gEnd = globalEnd.isEmpty() ? QStringLiteral("next") : globalEnd;
    m_list->clear();
    for (int i = 0; i < tracks.size(); ++i) {
        const Track &t = tracks[i];

        auto *tile = new QWidget;
        tile->setObjectName("trackTile");
        tile->setFixedSize(m_tileWidth, tileHeight);
        tile->setCursor(Qt::PointingHandCursor);
        tile->setProperty("trackIndex", i);
        tile->setProperty("state", i == live ? "live" : (i == armed ? "armed" : ""));
        tile->installEventFilter(this);
        auto *v = new QVBoxLayout(tile);
        v->setContentsMargins(theme::kSp8, theme::kSp8, theme::kSp8, theme::kSp8);
        v->setSpacing(2);

        // Nhãn nhỏ dùng chung: kind = key | listen | end | vol | fade | trim (màu ở style.qss).
        auto chip = [](const QString &text, const char *kind) {
            auto *l = new QLabel(text);
            l->setObjectName("tileChip");
            l->setProperty("kind", kind);
            l->setAttribute(Qt::WA_TransparentForMouseEvents);
            return l;
        };
        QStringList tip{t.name};

        // ---- Hàng 1: phím tắt (hoặc "Nhấn phím…") · loại file · khi hết bài ----
        auto *top = new QHBoxLayout;
        top->setSpacing(theme::kSp4);
        if (i == listeningKey) {
            tile->setProperty("state", "listening");
            top->addWidget(chip(QCoreApplication::translate("TrackGrid", "Nhấn phím…"), "listen"));
        } else if (!t.hotkey.isEmpty()) {
            top->addWidget(chip(t.hotkey, "key"));
            tip << QCoreApplication::translate("TrackGrid", "Phím tắt: ") + t.hotkey;
        }
        const QString ext = QFileInfo(t.filePath).suffix().toUpper();
        auto *type = new QLabel(ext.isEmpty() ? QStringLiteral("AUDIO") : ext);
        type->setObjectName("tileType");
        if (m_textPct != 100)
            type->setStyleSheet(sized(theme::kFsSmall));
        type->setAttribute(Qt::WA_TransparentForMouseEvents);
        top->addWidget(type);
        top->addStretch(1);
        // "Khi hết bài": ẩn trường hợp phổ biến nhất (theo mặc định = kế tiếp).
        const bool endIsDefault = t.endBehavior.isEmpty();
        const QString beh = endIsDefault ? gEnd : t.endBehavior;
        if (!(endIsDefault && beh == "next")) {
            const QString word = beh == "loop" ? QCoreApplication::translate("TrackGrid", "Lặp")
                                 : (beh == "stop" ? QCoreApplication::translate("TrackGrid", "Dừng") : QCoreApplication::translate("TrackGrid", "Kế tiếp"));
            // Icon giống hộp thoại cài đặt: Lặp = refresh-cw, Dừng = square, Kế tiếp = skip-forward.
            auto *endChip = chip(QString(), "end");
            endChip->setPixmap(uiIcon(beh == "loop" ? "refresh-cw" : (beh == "stop" ? "square" : "skip-forward"))
                                   .pixmap(QSize(14, 14)));
            endChip->setProperty("inherited", endIsDefault); // theo mặc định -> viền nét đứt
            endChip->setAccessibleName(QCoreApplication::translate("TrackGrid", "Khi hết bài: ") + word);
            top->addWidget(endChip);
            tip << QCoreApplication::translate("TrackGrid", "Khi hết bài: ") + word + (endIsDefault ? QCoreApplication::translate("TrackGrid", " (theo mặc định)") : "");
        }
        v->addLayout(top);

        // ---- Hàng 2: tên bài (1 dòng, rút gọn "…", đủ tên ở tooltip) ----
        auto *name = new ElideLabel(t.name);
        name->setObjectName("tileName");
        if (m_textPct != 100)
            name->setStyleSheet(sized(theme::kFsBody));
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        v->addWidget(name);
        v->addStretch(1);

        // ---- Hàng 3: thời lượng · âm lượng riêng ----
        auto *mid = new QHBoxLayout;
        mid->setSpacing(theme::kSp4);
        auto *dur = new QLabel(fmt(t.durationMs));
        dur->setObjectName("tileDur");
        if (m_textPct != 100)
            dur->setStyleSheet(sized(theme::kFsSmall));
        dur->setAttribute(Qt::WA_TransparentForMouseEvents);
        mid->addWidget(dur);
        mid->addStretch(1);
        if (t.volume != 100) {
            mid->addWidget(chip(QString::number(t.volume) + "%", "vol"));
            tip << QCoreApplication::translate("TrackGrid", "Âm lượng riêng: %1%").arg(t.volume);
        }
        v->addLayout(mid);

        // ---- Hàng 4: fade vào / ra · đã cắt (chỉ hiện khi có) ----
        const auto secs = [](qint64 ms) {
            return QString::number(ms / 1000.0, 'f', ms % 1000 ? 1 : 0) + "s";
        };
        auto *marks = new QHBoxLayout;
        marks->setSpacing(theme::kSp4);
        if (t.fadeInMs > 0) {
            marks->addWidget(chip("↗ " + secs(t.fadeInMs), "fade"));
            tip << QCoreApplication::translate("TrackGrid", "Fade vào: ") + secs(t.fadeInMs);
        }
        if (t.fadeOutMs > 0) {
            marks->addWidget(chip("↘ " + secs(t.fadeOutMs), "fade"));
            tip << "Fade ra: " + secs(t.fadeOutMs);
        }
        if (t.chorusMs >= 0) {
            marks->addWidget(chip("♪ " + fmt(t.chorusMs), "trim"));
            tip << QCoreApplication::translate("TrackGrid", "Điệp khúc: ") + fmt(t.chorusMs);
        }
        if (t.inPointMs > 0 || t.outPointMs >= 0) {
            marks->addWidget(chip("✂", "trim"));
            tip << QCoreApplication::translate("TrackGrid", "Đã cắt đoạn: ") + fmt(t.inPointMs) + " → "
                       + (t.outPointMs >= 0 ? fmt(t.outPointMs) : QCoreApplication::translate("TrackGrid", "hết bài"));
        }
        if (marks->count() > 0) {
            marks->addStretch(1);
            v->addLayout(marks);
        } else {
            delete marks;
        }
        tile->setToolTip(tip.join("\n"));

        auto *item = new QListWidgetItem(m_list);
        item->setSizeHint(QSize(m_tileWidth, tileHeight));
        m_list->addItem(item);
        m_list->setItemWidget(item, tile);
    }
}

void TrackGridWidget::setTextScale(int percent)
{
    const int p = qBound(80, percent, 160);
    if (p == m_textPct)
        return;
    m_textPct = p;
    refresh(m_tracks, m_armed, m_live, m_listeningKey, m_globalEnd);
}

void TrackGridWidget::setTileWidth(int width)
{
    const int boundedWidth = qBound(110, width, 220);
    if (boundedWidth == m_tileWidth)
        return;
    m_tileWidth = boundedWidth;
    refresh(m_tracks, m_armed, m_live, m_listeningKey, m_globalEnd);
}
