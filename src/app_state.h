// Dữ liệu chung của app (tương đương biến toàn cục `cues` / `playlists` bên JS).
// Giai đoạn 3 mới có danh sách cue video; playlist âm thanh thêm ở Giai đoạn 4,
// lưu/mở JSON ở Giai đoạn 5.
#pragma once

#include "cue.h"
#include "track.h"

#include <QObject>
#include <QString>
#include <QUuid>
#include <QVector>

// 1 video trong hàng chờ YouTube (tương đương ytQueue bên JS).
struct YtItem
{
    QString id;      // id nội bộ trong hàng chờ
    QString name;    // tên hiển thị (lấy từ oEmbed)
    QString videoId; // 11 ký tự YouTube
};

class AppState : public QObject
{
    Q_OBJECT
public:
    explicit AppState(QObject *parent = nullptr) : QObject(parent)
    {
        Playlist p;
        p.id = QUuid::createUuid().toString(QUuid::Id128);
        p.name = QStringLiteral("Danh sách 1");
        playlists.push_back(p);
    }

    QVector<Cue> cues;
    QVector<Playlist> playlists;
    QVector<YtItem> ytQueue;

    int indexOfId(const QString &id) const
    {
        for (int i = 0; i < cues.size(); ++i)
            if (cues[i].id == id)
                return i;
        return -1;
    }

signals:
    void cuesChanged();
};
