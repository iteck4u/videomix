// Máy chủ HTTP cực nhỏ trên 127.0.0.1 phục vụ trang bọc YouTube (yt-embed.html)
// + qwebchannel.js. Cần origin http thật để YouTube IFrame API không trả Error 153
// (giống cách bản Electron chạy http://127.0.0.1).
#pragma once

#include <QObject>

class QTcpServer;

class YtServer : public QObject
{
    Q_OBJECT
public:
    explicit YtServer(QObject *parent = nullptr);

    bool listen();               // chọn cổng tự do
    quint16 port() const { return m_port; }
    QString embedUrl(const QString &videoId, int startSeconds) const;

private:
    void onConnection();

    QTcpServer *m_server = nullptr;
    quint16 m_port = 0;
};
