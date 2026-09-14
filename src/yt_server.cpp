#include "yt_server.h"

#include <QFile>
#include <QHostAddress>
#include <QSharedPointer>
#include <QTcpServer>
#include <QTcpSocket>

// Trang bọc yt_embed.html (resource) — dùng YouTube IFrame Player API, forward
// sự kiện qua QWebChannel (thay ipcRenderer.sendToHost bên Electron). Lệnh
// play/pause/seek do C++ gọi thẳng bằng runJavaScript trên window.__ytPlayer.
// Phải phục vụ qua http://127.0.0.1 để có origin http thật (YouTube từ chối
// nhúng nếu trang cha là file://).

YtServer::YtServer(QObject *parent) : QObject(parent)
{
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &YtServer::onConnection);
}

bool YtServer::listen()
{
    if (!m_server->listen(QHostAddress::LocalHost, 0))
        return false;
    m_port = m_server->serverPort();
    return true;
}

QString YtServer::embedUrl(const QString &videoId, int startSeconds) const
{
    return QStringLiteral("http://127.0.0.1:%1/?v=%2&start=%3")
        .arg(m_port)
        .arg(videoId)
        .arg(qMax(0, startSeconds));
}

static QByteArray resourceBytes(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void YtServer::onConnection()
{
    while (QTcpSocket *sock = m_server->nextPendingConnection()) {
        auto buf = QSharedPointer<QByteArray>::create();
        auto handled = QSharedPointer<bool>::create(false);
        connect(sock, &QTcpSocket::readyRead, sock, [sock, buf, handled]() {
            if (*handled)
                return;
            buf->append(sock->readAll());
            // Chờ đủ dòng đầu + hết header (GET nhỏ nên gần như luôn về 1 lần,
            // nhưng gom cho chắc nếu bị chia gói).
            if (!buf->contains("\r\n\r\n") && buf->size() < 8192)
                return;
            *handled = true;

            const QByteArray firstLine = buf->left(buf->indexOf('\r'));
            const QList<QByteArray> parts = firstLine.split(' ');
            const QByteArray path = parts.size() > 1 ? parts[1] : QByteArray("/");

            QByteArray body, ctype;
            if (path.startsWith("/qwebchannel.js")) {
                body = resourceBytes(QStringLiteral(":/qtwebchannel/qwebchannel.js"));
                ctype = "application/javascript; charset=utf-8";
            } else {
                body = resourceBytes(QStringLiteral(":/yt_embed.html"));
                ctype = "text/html; charset=utf-8";
            }

            QByteArray resp = "HTTP/1.1 200 OK\r\n";
            resp += "Content-Type: " + ctype + "\r\n";
            resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
            resp += "Cache-Control: no-store\r\n";
            resp += "Connection: close\r\n\r\n";
            resp += body;
            sock->write(resp);
            sock->disconnectFromHost();
        });
        connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
    }
}
