#include "update_checker.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QSettings>
#include <QSysInfo>
#include <QUrl>
#include <QUrlQuery>
#include <QWidget>

// Kênh cập nhật: bản đầy đủ "hte", bản chỉ âm thanh "hte-audio" (CMake đặt) ->
// mỗi bản chỉ thấy bản cập nhật của chính nó.
#ifndef HTE_UPDATE_PRODUCT
#define HTE_UPDATE_PRODUCT "hte"
#endif
#ifndef HTE_APP_DISPLAY_NAME
#define HTE_APP_DISPLAY_NAME "HTE ProPlayer"
#endif

namespace {
// Server LedChase trên router (cùng địa chỉ trong donate.json của LedChase).
const char *kDefaultServer = "http://heh08wh5gge.sn.mynetname.net:8793";
const char *kSkipKey = "update/skipVersion";
} // namespace

UpdateChecker::UpdateChecker(QWidget *parentWindow)
    : QObject(parentWindow), m_window(parentWindow), m_net(new QNetworkAccessManager(this))
{
}

QString UpdateChecker::platformKey()
{
#if defined(Q_OS_MACOS)
    // Theo kiến trúc của BẢN BUILD đang chạy (bản Intel chạy qua Rosetta vẫn nhận bản Intel).
    return QSysInfo::buildCpuArchitecture() == QLatin1String("arm64") ? QStringLiteral("mac-arm64")
                                                                       : QStringLiteral("mac-x64");
#else
    return QStringLiteral("win");
#endif
}

QString UpdateChecker::serverBase()
{
    const QString env = qEnvironmentVariable("HTE_UPDATE_SERVER").trimmed();
    QString s = env.isEmpty() ? QString::fromLatin1(kDefaultServer) : env;
    while (s.endsWith('/'))
        s.chop(1);
    return s;
}

int UpdateChecker::compareVersions(const QString &a, const QString &b)
{
    const QStringList pa = a.split('.'), pb = b.split('.');
    for (int i = 0; i < qMax(pa.size(), pb.size()); ++i) {
        const int x = i < pa.size() ? pa[i].toInt() : 0;
        const int y = i < pb.size() ? pb[i].toInt() : 0;
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

void UpdateChecker::check(bool silent)
{
    if (m_busy)
        return;
    m_busy = true;
    QUrl url(serverBase() + QStringLiteral("/update/" HTE_UPDATE_PRODUCT "/latest"));
    QUrlQuery q;
    q.addQueryItem("platform", platformKey());
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setTransferTimeout(8000);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral(HTE_UPDATE_PRODUCT "/" HTE_APP_VERSION));
    if (!silent)
        emit statusMessage(QCoreApplication::translate("UpdateChecker", "Đang kiểm tra cập nhật…"), false);

    QNetworkReply *reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, silent]() {
        reply->deleteLater();
        m_busy = false;
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();

        if (http == 404 || (reply->error() == QNetworkReply::NoError && !o.value("ok").toBool())) {
            if (!silent)
                emit statusMessage(QCoreApplication::translate("UpdateChecker", "Đang dùng bản mới nhất (%1).").arg(QStringLiteral(HTE_APP_VERSION)), false);
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            if (!silent)
                emit statusMessage(QCoreApplication::translate("UpdateChecker", "Không kiểm tra được cập nhật: %1").arg(reply->errorString()), true);
            return; // lúc mở app: không mạng -> im lặng
        }

        const QString latest = o.value("version").toString();
        if (compareVersions(latest, QStringLiteral(HTE_APP_VERSION)) <= 0) {
            if (!silent)
                emit statusMessage(QCoreApplication::translate("UpdateChecker", "Đang dùng bản mới nhất (%1).").arg(QStringLiteral(HTE_APP_VERSION)), false);
            return;
        }
        QSettings st;
        if (silent && st.value(kSkipKey).toString() == latest)
            return; // người dùng đã chọn "Bỏ qua bản này"

        const QUrl download(serverBase() + o.value("download").toString());
        const double mb = o.value("size").toDouble() / 1048576.0;
        QString text = QCoreApplication::translate("UpdateChecker", "Đã có %1 <b>%2</b> (bạn đang dùng %3).<br>Bản cho máy này: %4, %5 MB.")
                           .arg(QStringLiteral(HTE_APP_DISPLAY_NAME), latest.toHtmlEscaped(), QStringLiteral(HTE_APP_VERSION),
                                platformKey() == QLatin1String("win")         ? QStringLiteral("Windows")
                                : platformKey() == QLatin1String("mac-arm64") ? QStringLiteral("Mac Apple Silicon")
                                                                              : QStringLiteral("Mac Intel"))
                           .arg(mb, 0, 'f', 1);
        const QString notes = o.value("notes").toString().trimmed();
        if (!notes.isEmpty())
            text += "<br><br><b>" + QCoreApplication::translate("UpdateChecker", "Có gì mới:") + "</b><br>" + notes.toHtmlEscaped().replace('\n', "<br>");
        emit statusMessage(QCoreApplication::translate("UpdateChecker", "Có bản cập nhật %1 — Tệp › Kiểm tra cập nhật để tải.").arg(latest), false);

        // Hộp KHÔNG chặn (non-modal): đang chạy show vẫn bấm/hotkey bình thường.
        auto *box = new QMessageBox(QMessageBox::Information, QCoreApplication::translate("UpdateChecker", "Có bản cập nhật"), text,
                                    QMessageBox::NoButton, m_window);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setTextFormat(Qt::RichText);
        box->setModal(false);
        QPushButton *dl = box->addButton(QCoreApplication::translate("UpdateChecker", "Tải về"), QMessageBox::AcceptRole);
        box->addButton(QCoreApplication::translate("UpdateChecker", "Để sau"), QMessageBox::RejectRole);
        QPushButton *skip = box->addButton(QCoreApplication::translate("UpdateChecker", "Bỏ qua bản này"), QMessageBox::DestructiveRole);
        box->setDefaultButton(dl);
        connect(box, &QMessageBox::buttonClicked, box, [download, latest, dl, skip](QAbstractButton *b) {
            if (b == dl)
                QDesktopServices::openUrl(download);
            else if (b == skip)
                QSettings().setValue(kSkipKey, latest);
        });
        box->show();
    });
}
