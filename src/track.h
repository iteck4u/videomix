// Bài nhạc + playlist cho hướng Âm thanh (tương đương track/playlist bên JS).
#pragma once

#include <QString>
#include <QVector>

struct Track
{
    QString id;
    QString filePath;
    QString name;
    int volume = 100;                 // 0..150 (%), nhân với âm lượng chung
    qint64 inPointMs = 0;
    qint64 outPointMs = -1;           // -1 = đến hết
    // -1 = CHƯA chỉnh riêng -> dùng "Fade mặc định" của playlist. >= 0 = giá trị
    // riêng của bài (kể cả 0 = chủ động tắt fade). Cùng nguyên tắc với endBehavior.
    qint64 fadeInMs = -1;
    qint64 fadeOutMs = -1;
    QString endBehavior;              // "" = theo mặc định; "next" | "loop" | "stop"
    qint64 durationMs = -1;
    QString hotkey;
    qint64 chorusMs = -1;             // điểm điệp khúc (nút "Điệp khúc" nhảy tới); -1 = chưa đánh dấu
};

struct Playlist
{
    QString id;
    QString name;
    QVector<Track> tracks;
};
