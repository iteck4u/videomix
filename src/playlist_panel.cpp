#include "playlist_panel.h"
#include "theme.h"
#include "app_icons.h"

#include <QCoreApplication>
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

void PlaylistPanel::refresh(const QVector<Playlist> &playlists, const QString &activeId)
{
    QSignalBlocker block(m_list);
    m_list->clear();
    for (const Playlist &pl : playlists) {
        auto *it = new QListWidgetItem(QString("%1  [%2]").arg(pl.name).arg(pl.tracks.size()), m_list);
        it->setData(Qt::UserRole, pl.id);
        if (pl.id == activeId)
            m_list->setCurrentItem(it);
    }
}
