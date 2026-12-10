#include "track_grid_widget.h"
#include "app_icons.h"

#include <QContextMenuEvent>
#include <QEvent>
#include <QFileInfo>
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
    menu.addAction(uiIcon("play"), "Phát ngay", this, [this, idx]() { emit goRequested(idx); });
    menu.addAction(uiIcon("keyboard"), "Gán phím tắt", this, [this, idx]() { emit assignKeyRequested(idx); });
    menu.addAction(uiIcon("settings"), "Âm lượng / cắt đoạn / fade", this, [this, idx]() { emit editRequested(idx); });
    menu.addAction(uiIcon("pencil"), "Đổi tên hiển thị", this, [this, idx]() { emit renameRequested(idx); });
    menu.addSeparator();
    menu.addAction(uiIcon("arrow-up"), "Lên", this, [this, idx]() { emit moveRequested(idx, -1); });
    menu.addAction(uiIcon("arrow-down"), "Xuống", this, [this, idx]() { emit moveRequested(idx, 1); });
    menu.addAction(uiIcon("trash"), "Xóa bài", this, [this, idx]() { emit deleteRequested(idx); });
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
    const int tileHeight = (m_tileWidth * 92 + 70) / 140;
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
        v->setContentsMargins(9, 8, 9, 8);
        v->setSpacing(2);

        const QString ext = QFileInfo(t.filePath).suffix().toUpper();
        auto *type = new QLabel("⚙  " + (ext.isEmpty() ? "AUDIO" : ext));
        type->setStyleSheet("color:rgba(255,255,255,0.55); font-size:10px;");
        type->setAttribute(Qt::WA_TransparentForMouseEvents);
        v->addWidget(type);

        auto *name = new QLabel(t.name);
        name->setWordWrap(true);
        name->setStyleSheet("color:#fff; font-size:11px; font-weight:600;");
        name->setToolTip(t.name);
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        v->addWidget(name, 1);

        const bool trimmed = t.inPointMs > 0 || t.outPointMs >= 0;
        QString durLine = fmt(t.durationMs);

        // Icon "khi hết bài": ẩn trường hợp phổ biến nhất (theo mặc định = kế tiếp);
        // nếu theo mặc định mà mặc định KHÁC 'next' -> ↩ + icon mặc định.
        const bool endIsDefault = t.endBehavior.isEmpty();
        const QString beh = endIsDefault ? gEnd : t.endBehavior;
        if (!(endIsDefault && beh == "next")) {
            durLine += QString("  %1%2").arg(endIsDefault ? QStringLiteral("↩") : QString(),
                                             beh == "loop" ? QStringLiteral("🔁")
                                                           : (beh == "stop" ? QStringLiteral("⏹")
                                                                            : QStringLiteral("⏭")));
        }
        if (t.fadeInMs > 0 || t.fadeOutMs > 0)
            durLine += "  ◗";
        if (trimmed)
            durLine += "  ✂";
        auto *dur = new QLabel(durLine);
        dur->setStyleSheet("color:rgba(255,255,255,0.72); font-size:11px; font-family:'Consolas','Menlo',monospace;");
        dur->setAttribute(Qt::WA_TransparentForMouseEvents);
        v->addWidget(dur);

        // dải icon trực quan góc trên phải: đã cắt / có fade / âm lượng khác 100
        QStringList marks;
        if (trimmed)
            marks << "✂";
        if (t.fadeInMs > 0 || t.fadeOutMs > 0)
            marks << "◗";
        if (t.volume != 100)
            marks << (QString::number(t.volume) + "%");
        if (!marks.isEmpty()) {
            auto *badge = new QLabel(marks.join("  "), tile);
            badge->setStyleSheet("background:rgba(11,13,16,0.85); color:#46D6FF; font-size:14px;"
                                 " font-weight:700; font-family:'Consolas','Menlo',monospace;"
                                 " padding:2px 7px; border-radius:4px;");
            badge->setAttribute(Qt::WA_TransparentForMouseEvents);
            badge->adjustSize();
            badge->move(m_tileWidth - badge->width() - 5, 5);
            badge->raise();
        }

        if (i == listeningKey) {
            tile->setProperty("state", "listening");
            auto *hint = new QLabel("Nhấn phím…", tile);
            hint->setStyleSheet("background:rgba(255,106,43,0.92); color:#160800; font-size:12px;"
                                " font-weight:700; padding:2px 6px; border-radius:4px;");
            hint->setAttribute(Qt::WA_TransparentForMouseEvents);
            hint->adjustSize();
            hint->move(6, 6);
            hint->raise();
        } else if (!t.hotkey.isEmpty()) {
            auto *hk = new QLabel(t.hotkey, tile);
            hk->setStyleSheet("background:rgba(11,13,16,0.82); color:#FF6A2B; font-weight:800;"
                              " font-size:16px; border:1px solid #FF6A2B; border-radius:5px;"
                              " padding:1px 7px;");
            hk->setAttribute(Qt::WA_TransparentForMouseEvents);
            hk->adjustSize();
            hk->move(6, 6);
            hk->raise();
        }

        auto *item = new QListWidgetItem(m_list);
        item->setSizeHint(QSize(m_tileWidth, tileHeight));
        m_list->addItem(item);
        m_list->setItemWidget(item, tile);
    }
}

void TrackGridWidget::setTileWidth(int width)
{
    const int boundedWidth = qBound(110, width, 220);
    if (boundedWidth == m_tileWidth)
        return;
    m_tileWidth = boundedWidth;
    refresh(m_tracks, m_armed, m_live, m_listeningKey, m_globalEnd);
}
