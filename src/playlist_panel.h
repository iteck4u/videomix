// Cột trái hướng Âm thanh: danh sách các playlist.
#pragma once

#include "track.h"

#include <QVector>
#include <QWidget>

class QListWidget;
class QListWidgetItem;

class PlaylistPanel : public QWidget
{
    Q_OBJECT
public:
    explicit PlaylistPanel(QWidget *parent = nullptr);
    void refresh(const QVector<Playlist> &playlists, const QString &activeId);

signals:
    void activated(const QString &id);
    void addRequested();
    void renameRequested(const QString &id);
    void deleteRequested(const QString &id);
    // Thả một bài (kéo từ lưới) lên tên playlist khác: chuyển bài sang cuối playlist đó.
    void trackDropped(const QString &fromPlaylistId, const QString &trackId, int fromIndex,
                      const QString &toPlaylistId);

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

private:
    void setDropHighlight(QListWidgetItem *it);
    QListWidget *m_list = nullptr;
    QListWidgetItem *m_dropItem = nullptr; // playlist đang được kéo bài lên
};
