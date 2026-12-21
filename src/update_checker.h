// Kiểm tra bản cập nhật HTE ProPlayer trên server cập nhật (https://dl.haituevent.com):
//   GET <server>/update/hte/latest?platform=win | mac-arm64 | mac-x64
// Có bản mới hơn HTE_APP_VERSION -> hộp thông báo (không chặn cửa sổ chính) với
// nút "Tải về" mở trình duyệt tải đúng bản cho máy này. KHÔNG tự tải / tự cài.
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class QNetworkAccessManager;
class QWidget;

class UpdateChecker : public QObject
{
    Q_OBJECT
public:
    explicit UpdateChecker(QWidget *parentWindow);

    // silent=true: lúc mở app — chỉ báo khi CÓ bản mới (và chưa bị "Bỏ qua bản này").
    // silent=false: người dùng bấm "Kiểm tra cập nhật" — báo cả "đang dùng bản mới nhất" / lỗi mạng.
    void check(bool silent);

    static QString platformKey();  // "win" | "mac-arm64" | "mac-x64" (theo bản build đang chạy)
    static QString serverBase();   // mặc định server LedChase; ghi đè bằng biến môi trường HTE_UPDATE_SERVER
    static int compareVersions(const QString &a, const QString &b); // <0 a cũ hơn, 0 bằng, >0 a mới hơn

signals:
    void statusMessage(const QString &text, bool error);

private:
    QPointer<QWidget> m_window;
    QNetworkAccessManager *m_net = nullptr;
    bool m_busy = false;
};
