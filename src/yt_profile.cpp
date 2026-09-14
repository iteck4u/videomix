#include "yt_profile.h"

#include <QCoreApplication>
#include <QFile>
#include <QStandardPaths>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>

static QString readAll(const QString &resPath)
{
    QFile f(resPath);
    if (f.open(QIODevice::ReadOnly))
        return QString::fromUtf8(f.readAll());
    return QString();
}

QWebEngineProfile *hteYoutubeProfile()
{
    static QWebEngineProfile *profile = nullptr;
    if (profile)
        return profile;

    // storageName != "" -> profile BỀN, lưu cookie/localStorage xuống đĩa
    // (…/AppData/Local/Hai Tu Event/QtWebEngine/hte-youtube). Nhờ vậy giữ được
    // phiên đăng nhập Google/Premium giữa các lần mở app, độc lập với phần còn
    // lại của app.
    profile = new QWebEngineProfile(QStringLiteral("hte-youtube"), qApp);
    profile->setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies);
    profile->setHttpCacheType(QWebEngineProfile::DiskHttpCache);

    // --- Tiêm script vào MỌI trang chạy trên profile này ---
    // (1) qwebchannel.js: chỉ định nghĩa hằng QWebChannel, vô hại ở mọi nơi.
    const QString qwc = readAll(QStringLiteral(":/qtwebchannel/qwebchannel.js"));
    if (!qwc.isEmpty()) {
        QWebEngineScript s;
        s.setName(QStringLiteral("qwebchannel"));
        s.setInjectionPoint(QWebEngineScript::DocumentCreation);
        s.setWorldId(QWebEngineScript::MainWorld);
        s.setRunsOnSubFrames(false);
        s.setSourceCode(qwc);
        profile->scripts()->insert(s);
    }
    // (2) youtube_hook.js: TỰ kiểm tra hostname, chỉ hoạt động trên *.youtube.com
    //     (không chạy trên trang bọc 127.0.0.1). Port của youtube-preload.js:
    //     hook thẻ <video> thật -> forward sự kiện qua QWebChannel.
    const QString hook = readAll(QStringLiteral(":/youtube_hook.js"));
    if (!hook.isEmpty()) {
        QWebEngineScript s;
        s.setName(QStringLiteral("youtube_hook"));
        s.setInjectionPoint(QWebEngineScript::DocumentReady);
        s.setWorldId(QWebEngineScript::MainWorld);
        s.setRunsOnSubFrames(false);
        s.setSourceCode(hook);
        profile->scripts()->insert(s);
    }

    return profile;
}
