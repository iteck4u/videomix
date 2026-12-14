#include "project_io.h"

#include "app_state.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QHash>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#ifndef HTE_PROJECT_BRAND
#define HTE_PROJECT_BRAND "HTE ProPlayer"
#endif

namespace {

QJsonObject cueToJson(const Cue &c)
{
    QJsonObject o;
    o["id"] = c.id;
    o["filePath"] = c.filePath;
    o["name"] = c.name;
    o["loop"] = c.loop; // giữ cho bản cũ đọc được
    o["endBehavior"] = c.endBehavior; // "" = theo mặc định; next|loop|stop
    o["durationMs"] = double(c.durationMs);
    o["type"] = c.type;
    o["inPointMs"] = double(c.inPointMs);
    o["outPointMs"] = double(c.outPointMs);
    o["fitMode"] = c.fitMode;
    o["zoom"] = c.zoom;
    o["scaleX"] = c.scaleX;
    o["scaleY"] = c.scaleY;
    o["panX"] = c.panX;
    o["panY"] = c.panY;
    o["hotkey"] = c.hotkey;
    o["captureVideoDev"] = c.captureVideoDev;
    o["captureAudioDev"] = c.captureAudioDev;
    o["captureVideoDevId"] = c.captureVideoDevId;
    o["captureAudioDevId"] = c.captureAudioDevId;
    return o;
}

Cue cueFromJson(const QJsonObject &o)
{
    Cue c;
    c.id = o["id"].toString();
    c.filePath = o["filePath"].toString();
    c.name = o["name"].toString();
    c.loop = o["loop"].toBool();
    // Dự án cũ chỉ có "loop": loop=true -> endBehavior="loop"; loop=false -> "" (theo mặc định).
    c.endBehavior = o.contains("endBehavior") ? o["endBehavior"].toString()
                                             : (c.loop ? QStringLiteral("loop") : QString());
    c.durationMs = qint64(o["durationMs"].toDouble(-1));
    c.type = o["type"].toString("video");
    c.inPointMs = qint64(o["inPointMs"].toDouble(0));
    c.outPointMs = qint64(o["outPointMs"].toDouble(-1));
    c.fitMode = o["fitMode"].toString("contain");
    c.zoom = o["zoom"].toDouble(1.0);
    c.scaleX = o["scaleX"].toDouble(1.0); // project cũ không có -> 1.0 = y hệt trước
    c.scaleY = o["scaleY"].toDouble(1.0);
    c.panX = o["panX"].toInt(0);
    c.panY = o["panY"].toInt(0);
    c.hotkey = o["hotkey"].toString();
    c.captureVideoDev = o["captureVideoDev"].toString();
    c.captureAudioDev = o["captureAudioDev"].toString();
    c.captureVideoDevId = o["captureVideoDevId"].toString();
    c.captureAudioDevId = o["captureAudioDevId"].toString();
    return c;
}

QJsonObject trackToJson(const Track &t)
{
    QJsonObject o;
    o["id"] = t.id;
    o["filePath"] = t.filePath;
    o["name"] = t.name;
    o["volume"] = t.volume;
    o["inPointMs"] = double(t.inPointMs);
    o["outPointMs"] = double(t.outPointMs);
    o["fadeInMs"] = double(t.fadeInMs);   // -1 = chưa chỉnh riêng (theo Fade mặc định)
    o["fadeOutMs"] = double(t.fadeOutMs);
    o["endBehavior"] = t.endBehavior;
    o["durationMs"] = double(t.durationMs);
    o["hotkey"] = t.hotkey;
    if (t.chorusMs >= 0) // chỉ ghi khi có -> file của bản cũ không đổi
        o["chorusMs"] = double(t.chorusMs);
    return o;
}

Track trackFromJson(const QJsonObject &o, int fileVersion)
{
    Track t;
    t.id = o["id"].toString();
    t.filePath = o["filePath"].toString();
    t.name = o["name"].toString();
    t.volume = o["volume"].toInt(100);
    t.inPointMs = qint64(o["inPointMs"].toDouble(0));
    t.outPointMs = qint64(o["outPointMs"].toDouble(-1));
    // Thiếu key -> -1 = "chưa chỉnh riêng" -> theo Fade mặc định chung.
    qint64 fi = qint64(o["fadeInMs"].toDouble(-1));
    qint64 fo = qint64(o["fadeOutMs"].toDouble(-1));
    // MIGRATE (giống endBehavior nạp từ "loop"): trước version 2, Track::fadeInMs/
    // fadeOutMs mặc định = 0 và LUÔN được ghi ra file kể cả khi người dùng chưa
    // từng mở ⚙. File cũ không phân biệt được "chưa chỉnh" với "chỉnh về 0", nên
    // coi 0 (từ file cũ) = chưa từng override -> -1 để rơi vào nhánh Fade mặc định.
    if (fileVersion < 2) {
        if (fi == 0)
            fi = -1;
        if (fo == 0)
            fo = -1;
    }
    t.fadeInMs = fi;
    t.fadeOutMs = fo;
    t.endBehavior = o["endBehavior"].toString();
    t.durationMs = qint64(o["durationMs"].toDouble(-1));
    t.hotkey = o["hotkey"].toString();
    t.chorusMs = qint64(o["chorusMs"].toDouble(-1));
    return t;
}

} // namespace

QByteArray ProjectIO::serialize(const AppState &state)
{
    QJsonObject root;
    root["app"] = "hai-tu-event";
    root["version"] = 2; // v2: fadeInMs/fadeOutMs == -1 nghĩa là "theo Fade mặc định"

    QJsonArray cues;
    for (const Cue &c : state.cues)
        cues.append(cueToJson(c));
    root["cues"] = cues;

    QJsonArray playlists;
    for (const Playlist &pl : state.playlists) {
        QJsonObject po;
        po["id"] = pl.id;
        po["name"] = pl.name;
        QJsonArray tracks;
        for (const Track &t : pl.tracks)
            tracks.append(trackToJson(t));
        po["tracks"] = tracks;
        playlists.append(po);
    }
    QJsonObject audio;
    audio["playlists"] = playlists;
    root["audio"] = audio;

    QJsonArray ytq;
    for (const YtItem &y : state.ytQueue) {
        QJsonObject o;
        o["id"] = y.id;
        o["name"] = y.name;
        o["videoId"] = y.videoId;
        ytq.append(o);
    }
    QJsonObject yt;
    yt["queue"] = ytq;
    root["youtube"] = yt;
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

QString ProjectIO::save(const AppState &state, const QString &path)
{
    // QSaveFile: ghi ra file tạm rồi mới thay file cũ -> mất điện/treo giữa
    // chừng không làm hỏng file dự án đang có.
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return QCoreApplication::translate("ProjectIO", "Không mở được file để ghi: %1").arg(f.errorString());
    const QByteArray json = serialize(state);
    if (f.write(json) != json.size())
        return QCoreApplication::translate("ProjectIO", "Ghi file thất bại: %1").arg(f.errorString());
    if (!f.commit())
        return QCoreApplication::translate("ProjectIO", "Không hoàn tất lưu file: %1").arg(f.errorString());
    return QString();
}

QString ProjectIO::load(AppState &state, const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QCoreApplication::translate("ProjectIO", "Không mở được file: %1").arg(f.errorString());

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError)
        return QCoreApplication::translate("ProjectIO", "File JSON hỏng: %1").arg(err.errorString());
    if (!doc.isObject())
        return QCoreApplication::translate("ProjectIO", "File không đúng định dạng dự án.");

    const QJsonObject root = doc.object();
    if (root["app"].toString() != "hai-tu-event")
        return QCoreApplication::translate("ProjectIO", "Đây không phải file dự án %1.")
            .arg(QStringLiteral(HTE_PROJECT_BRAND));
    const int fileVersion = root["version"].toInt(1);

    state.cues.clear();
    for (const QJsonValue &v : root["cues"].toArray())
        state.cues.push_back(cueFromJson(v.toObject()));

    state.playlists.clear();
    for (const QJsonValue &v : root["audio"].toObject()["playlists"].toArray()) {
        const QJsonObject po = v.toObject();
        Playlist pl;
        pl.id = po["id"].toString();
        pl.name = po["name"].toString();
        for (const QJsonValue &tv : po["tracks"].toArray())
            pl.tracks.push_back(trackFromJson(tv.toObject(), fileVersion));
        state.playlists.push_back(pl);
    }
    if (state.playlists.isEmpty()) {
        Playlist pl;
        pl.id = QStringLiteral("p-default");
        pl.name = QStringLiteral("Danh sách 1");
        state.playlists.push_back(pl);
    }

    state.ytQueue.clear();
    for (const QJsonValue &v : root["youtube"].toObject()["queue"].toArray()) {
        const QJsonObject o = v.toObject();
        YtItem y;
        y.id = o["id"].toString();
        y.name = o["name"].toString();
        y.videoId = o["videoId"].toString();
        if (!y.videoId.isEmpty())
            state.ytQueue.push_back(y);
    }
    return QString();
}

QString ProjectIO::fileNameAnyOs(const QString &path)
{
    const int cut = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return cut >= 0 ? path.mid(cut + 1) : path;
}

int ProjectIO::relinkMissing(AppState &state, const QString &projectPath, int *stillMissing)
{
    *stillMissing = 0;
    QList<QString *> missing;
    for (Cue &c : state.cues)
        if (!c.isCapture() && !c.filePath.isEmpty() && !QFileInfo::exists(c.filePath))
            missing << &c.filePath;
    for (Playlist &pl : state.playlists)
        for (Track &t : pl.tracks)
            if (!t.filePath.isEmpty() && !QFileInfo::exists(t.filePath))
                missing << &t.filePath;
    if (missing.isEmpty())
        return 0;

    QHash<QString, QString> byName; // tên file (chữ thường) -> đường dẫn đầu tiên tìm thấy
    if (!projectPath.isEmpty()) {
        const QString root = QFileInfo(projectPath).absolutePath();
        const int rootDepth = QDir::cleanPath(root).count(QLatin1Char('/'));
        QDirIterator it(root, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        int scanned = 0;
        while (it.hasNext() && scanned < 20000) { // giới hạn: dự án đặt ở gốc ổ đĩa
            const QString p = it.next();
            ++scanned;
            if (QDir::cleanPath(p).count(QLatin1Char('/')) - rootDepth > 4)
                continue;
            const QString key = it.fileName().toLower();
            if (!byName.contains(key))
                byName.insert(key, p);
        }
    }
    int fixed = 0;
    for (QString *fp : missing) {
        const QString found = byName.value(fileNameAnyOs(*fp).toLower());
        if (!found.isEmpty()) {
            *fp = found;
            ++fixed;
        } else {
            ++*stillMissing;
        }
    }
    return fixed;
}
