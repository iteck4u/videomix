// Sinh ảnh nhỏ (thumbnail) cho cue video: mở file bằng MediaEngine (render
// callback), tua tới khoảng giữa, lấy 1 khung hình QImage. Làm tuần tự từng file.
#pragma once

#include <QObject>
#include <QPixmap>
#include <QQueue>
#include <QString>

struct libvlc_instance_t;
class MediaEngine;
class QTimer;

class Thumbnailer : public QObject
{
    Q_OBJECT
public:
    explicit Thumbnailer(libvlc_instance_t *vlc, QObject *parent = nullptr);

    void request(const QString &cueId, const QString &filePath);

signals:
    void ready(const QString &cueId, const QPixmap &pix);

private:
    void startNext();
    void tick();

    MediaEngine *m_eng = nullptr;
    QTimer *m_timer = nullptr;
    QQueue<QPair<QString, QString>> m_queue;
    QString m_currentId;
    int m_phase = 0;
    bool m_busy = false;
};
