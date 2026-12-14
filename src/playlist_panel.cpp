#include "playlist_panel.h"

#include <QScrollBar>
#include "theme.h"
#include "app_icons.h"
#include "track_grid_widget.h"

#include <QCoreApplication>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QVBoxLayout>

PlaylistPanel::PlaylistPanel(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(6, 8, 6, 8);
    v->setSpacing(theme::kSp8);
    auto *title = new QLabel(QStringLiteral("PLAYLIST"));
    title->setObjectName("sectionLabel");
    v->addWidget(title);

    m_list = new QListWidget(this);
    m_list->setObjectName("playlistList");
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    v->addWidget(m_list, 1);
    // Thả bài (kéo từ lưới bài) lên tên một playlist khác để chuyển bài sang đó.
    m_list->viewport()->setAcceptDrops(true);
    m_list->viewport()->installEventFilter(this);
    m_list->setToolTip(QCoreApplication::translate("PlaylistPanel", "Kéo một bài từ lưới thả vào tên playlist để chuyển bài sang đó"));

    auto *addBtn = new QPushButton(QCoreApplication::translate("PlaylistPanel", "Mới"));
    addBtn->setObjectName("primaryBtn");
    addBtn->setToolTip(QCoreApplication::translate("PlaylistPanel", "Tạo playlist mới"));
    setUiIcon(addBtn, "plus", 16);
    v->addWidget(addBtn);

    connect(addBtn, &QPushButton::clicked, this, &PlaylistPanel::addRequested);
    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *it) {
        if (it)
            emit activated(it->data(Qt::UserRole).toString());
    });
    connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        QListWidgetItem *it = m_list->itemAt(p);
        if (!it)
            return;
        const QString id = it->data(Qt::UserRole).toString();
        QMenu menu(this);
        menu.addAction(QCoreApplication::translate("PlaylistPanel", "✏️  Đổi tên"), this, [this, id]() { emit renameRequested(id); });
        menu.addAction(QCoreApplication::translate("PlaylistPanel", "🗑  Xóa playlist"), this, [this, id]() { emit deleteRequested(id); });
        menu.exec(m_list->viewport()->mapToGlobal(p));
    });
}

bool PlaylistPanel::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj != m_list->viewport())
        return QWidget::eventFilter(obj, ev);
    switch (ev->type()) {
    case QEvent::DragEnter:
    case QEvent::DragMove: {
        auto *de = static_cast<QDropEvent *>(ev);
        const TrackGridWidget::DragInfo d = TrackGridWidget::readDrag(de->mimeData());
        if (!d.ok) { // không phải bài (vd. file từ Explorer): để cửa sổ chính xử lý
            setDropHighlight(nullptr);
            de->ignore();
            return true;
        }
        QListWidgetItem *it = m_list->itemAt(de->position().toPoint());
        const bool target = it && it->data(Qt::UserRole).toString() != d.playlistId;
        setDropHighlight(target ? it : nullptr);
        if (ev->type() == QEvent::DragEnter || target) {
            // Vào khung: luôn nhận để còn được báo khi kéo qua dòng khác.
            de->setDropAction(Qt::MoveAction);
            de->accept();
        }
        if (!target && ev->type() == QEvent::DragMove)
            de->ignore(); // chính playlist của bài / chỗ trống: không thả được
        return true;
    }
    case QEvent::DragLeave:
        setDropHighlight(nullptr);
        return true;
    case QEvent::Drop: {
        auto *de = static_cast<QDropEvent *>(ev);
        setDropHighlight(nullptr);
        const TrackGridWidget::DragInfo d = TrackGridWidget::readDrag(de->mimeData());
        QListWidgetItem *it = d.ok ? m_list->itemAt(de->position().toPoint()) : nullptr;
        if (!it || it->data(Qt::UserRole).toString() == d.playlistId) {
            de->ignore();
            return true;
        }
        de->setDropAction(Qt::MoveAction);
        de->accept();
        emit trackDropped(d.playlistId, d.trackId, d.index, it->data(Qt::UserRole).toString());
        return true;
    }
    default:
        break;
    }
    return QWidget::eventFilter(obj, ev);
}

void PlaylistPanel::setDropHighlight(QListWidgetItem *it)
{
    if (m_dropItem == it)
        return;
    if (m_dropItem)
        m_dropItem->setData(Qt::BackgroundRole, QVariant());
    m_dropItem = it;
    if (m_dropItem) {
        QColor c = theme::color(theme::C::armed);
        c.setAlphaF(0.30f);
        m_dropItem->setData(Qt::BackgroundRole, QBrush(c));
    }
}

void PlaylistPanel::refresh(const QVector<Playlist> &playlists, const QString &activeId)
{
    QSignalBlocker block(m_list);
    m_dropItem = nullptr; // các dòng cũ bị xoá
    // Giữ chỗ đang cuộn: refresh chạy cả khi chỉ bấm chọn bài bên lưới.
    const int keepScroll = m_list->verticalScrollBar()->value();
    m_list->clear();
    QListWidgetItem *current = nullptr;
    for (const Playlist &pl : playlists) {
        auto *it = new QListWidgetItem(QString("%1  [%2]").arg(pl.name).arg(pl.tracks.size()), m_list);
        it->setData(Qt::UserRole, pl.id);
        if (pl.id == activeId)
            current = it;
    }
    m_list->doItemsLayout();
    m_list->verticalScrollBar()->setValue(keepScroll);
    if (current)
        m_list->setCurrentItem(current); // chỉ cuộn nếu playlist đang chọn bị khuất
}
