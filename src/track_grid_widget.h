// Lưới/danh sách bài trong playlist đang chọn.
#pragma once

#include "track.h"

#include <QVector>
#include <QWidget>

class QListWidget;
class QFrame;
class QMimeData;

class TrackGridWidget : public QWidget
{
    Q_OBJECT
public:
    explicit TrackGridWidget(QWidget *parent = nullptr);
    void refresh(const QVector<Track> &tracks, int armed, int live, int listeningKey = -1,
                const QString &globalEnd = QStringLiteral("next"));
    void setTileWidth(int width);
    // Cỡ chữ trong ô (tên bài, loại file, thời lượng): 80–160% so với chữ chuẩn.
    void setTextScale(int percent);
    // Playlist đang hiện trong lưới (ghi vào dữ liệu kéo thả để biết bài kéo từ đâu).
    void setPlaylistId(const QString &id) { m_playlistId = id; }

    // Kéo thả bài: định dạng dữ liệu dùng chung với cột PLAYLIST.
    static const char *kTrackMime;
    struct DragInfo
    {
        QString playlistId;
        QString trackId;
        int index = -1;
        bool ok = false;
    };
    static DragInfo readDrag(const QMimeData *md);

signals:
    void armRequested(int index);
    void goRequested(int index);
    void editRequested(int index);
    void assignKeyRequested(int index);
    void deleteRequested(int index);
    void renameRequested(int index);
    void moveRequested(int index, int delta);
    // Kéo thả trong lưới: đưa bài ở `from` tới trước bài ở `before` (before = số bài: cuối list).
    void reorderRequested(int from, int before);

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

private:
    void showTileMenu(int idx, const QPoint &globalPos);
    void startDrag(int idx, QWidget *tile);
    int dropIndexAt(const QPoint &viewportPos, QRect *markRect) const;
    void hideDropMark();
    // Chuỗi tóm tắt những gì một ô hiển thị (tên, phím, thời lượng, nhãn…), KHÔNG gồm
    // trạng thái armed/live. Giống hệt lần trước -> chỉ tô lại viền, không dựng lại ô.
    QString tileSignature(const Track &t, int i, int listeningKey, const QString &gEnd) const;
    void applyTileState(QWidget *tile, int i, int armed, int live, int listeningKey) const;
    QListWidget *m_list = nullptr;
    QStringList m_tileSigs; // chữ ký từng ô của lần dựng gần nhất
    bool m_needRebuild = true; // đổi cỡ ô / cỡ chữ -> phải dựng lại
    QVector<Track> m_tracks;
    int m_tileWidth = 140;
    int m_textPct = 100;
    int m_armed = -1;
    int m_live = -1;
    int m_listeningKey = -1;
    QString m_globalEnd = QStringLiteral("next");
    QString m_playlistId;
    QPoint m_pressPos;     // nhấn chuột trên ô (để biết khi nào bắt đầu kéo)
    int m_pressIdx = -1;
    QFrame *m_dropMark = nullptr; // vạch chỗ thả
};
