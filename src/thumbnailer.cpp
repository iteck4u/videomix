#include "thumbnailer.h"

#include "media_engine.h"

#include <QFile>
#include <QImage>
#include <QTimer>

Thumbnailer::Thumbnailer(libvlc_instance_t *vlc, QObject *parent)
    : QObject(parent)
{
    m_eng = new MediaEngine(this, vlc);
    m_eng->setNoAudio(true); // không bao giờ ra loa
    m_eng->setVolume(0);
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &Thumbnailer::tick);
}

void Thumbnailer::request(const QString &cueId, const QString &filePath)
{
    m_queue.enqueue({cueId, filePath});
    if (!m_busy)
        startNext();
}

void Thumbnailer::startNext()
{
    if (m_queue.isEmpty()) {
        m_busy = false;
        return;
    }
    m_busy = true;
    const auto job = m_queue.dequeue();
    m_currentId = job.first;
    if (!QFile::exists(job.second)) {
        QTimer::singleShot(0, this, &Thumbnailer::startNext);
        return;
    }
    m_phase = 0;
    m_eng->setVolume(0);
    m_eng->open(job.second);
    m_timer->start(500);
}

void Thumbnailer::tick()
{
    if (m_phase == 0) {
        const qint64 len = m_eng->length();
        m_eng->seek(len > 3000 ? len / 2 : 1500);
        m_phase = 1;
        m_timer->start(700);
        return;
    }

    QImage frame;
    if (m_eng->hasFrame()) {
        m_eng->lockFrame();
        frame = m_eng->currentFrame().copy();
        m_eng->unlockFrame();
    }

    if (frame.isNull() && m_phase == 1) {
        m_phase = 2; // thử lại 1 lần
        m_timer->start(600);
        return;
    }

    if (!frame.isNull()) {
        emit ready(m_currentId,
                   QPixmap::fromImage(frame.scaled(96, 54, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    }
    m_eng->stop();
    QTimer::singleShot(0, this, &Thumbnailer::startNext);
}
