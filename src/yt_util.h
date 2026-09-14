// Rút videoId từ nhiều dạng nhập: id trần, youtu.be/…, youtube.com/watch?v=…,
// /embed/…, /shorts/…
#pragma once

#include <QRegularExpression>
#include <QString>
#include <QUrl>
#include <QUrlQuery>

inline QString extractYoutubeId(const QString &input)
{
    const QString s = input.trimmed();
    if (s.isEmpty())
        return QString();

    static const QRegularExpression bare("^[A-Za-z0-9_-]{11}$");
    if (bare.match(s).hasMatch())
        return s;

    const QUrl u(s);
    const QString host = u.host().remove("www.");
    if (host == "youtu.be")
        return u.path().mid(1).section('/', 0, 0);
    if (host.contains("youtube.com")) {
        const QString v = QUrlQuery(u).queryItemValue("v");
        if (!v.isEmpty())
            return v;
        static const QRegularExpression rx("/(embed|shorts|live)/([A-Za-z0-9_-]{11})");
        const auto m = rx.match(u.path());
        if (m.hasMatch())
            return m.captured(2);
    }
    return QString();
}
