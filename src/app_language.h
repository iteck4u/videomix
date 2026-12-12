// Ngôn ngữ giao diện cho BẢN CHỈ ÂM THANH (Tệp > Ngôn ngữ).
// Chuỗi gốc trong mã nguồn là tiếng Việt; bản dịch nằm ở translations/*.ts,
// CMake dịch ra .qm và nhúng vào app (:/i18n/). Lựa chọn lưu ở QSettings
// "ui/language" ("auto" = theo ngôn ngữ Windows/macOS).
#pragma once

#include <QApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QTranslator>

namespace applang {

struct Language
{
    const char *code;       // tên file: hte_audio_<code>.qm
    const char *nativeName; // tên hiển thị trong menu (viết bằng chính ngôn ngữ đó)
};

inline const QList<Language> &all()
{
    static const QList<Language> list = {
        {"vi", "Tiếng Việt"},
        {"en", "English"},
        {"th", "ไทย"},
        {"zh_CN", "简体中文"},
        {"zh_TW", "繁體中文"},
        {"id", "Bahasa Indonesia"},
        {"ja", "日本語"},
        {"ko", "한국어"},
        {"es", "Español"},
        {"pt_BR", "Português (Brasil)"},
    };
    return list;
}

// Ngôn ngữ hệ điều hành -> mã trong danh sách. Không khớp -> tiếng Anh.
inline QString fromSystem()
{
    for (QString ui : QLocale::system().uiLanguages()) {
        ui = ui.toLower().replace('_', '-');
        if (ui.startsWith(QLatin1String("vi")))
            return QStringLiteral("vi");
        if (ui.startsWith(QLatin1String("zh"))) {
            // zh-Hant / zh-TW / zh-HK / zh-MO -> phồn thể; còn lại giản thể
            if (ui.contains(QLatin1String("hant")) || ui.contains(QLatin1String("-tw"))
                || ui.contains(QLatin1String("-hk")) || ui.contains(QLatin1String("-mo")))
                return QStringLiteral("zh_TW");
            return QStringLiteral("zh_CN");
        }
        if (ui.startsWith(QLatin1String("pt")))
            return QStringLiteral("pt_BR");
        for (const Language &l : all()) {
            const QString c = QString::fromLatin1(l.code);
            if (!c.contains('_') && (ui == c || ui.startsWith(c + '-')))
                return c;
        }
        // "in" là mã cũ của tiếng Indonesia
        if (ui == QLatin1String("in") || ui.startsWith(QLatin1String("in-")))
            return QStringLiteral("id");
    }
    return QStringLiteral("en");
}

inline QString savedSetting()
{
    return QSettings().value(QStringLiteral("ui/language"), QStringLiteral("auto")).toString();
}

// Ngôn ngữ sẽ dùng: đã chọn trong menu, hoặc theo hệ điều hành.
inline QString current()
{
    const QString s = savedSetting();
    for (const Language &l : all())
        if (s == QLatin1String(l.code))
            return s;
    return fromSystem();
}

// Font dự phòng cho chữ Thái / Hán / Nhật / Hàn (Inter không có các chữ này).
inline QStringList fallbackFonts(const QString &code)
{
    if (code == QLatin1String("th"))
        return {QStringLiteral("Leelawadee UI"), QStringLiteral("Tahoma"), QStringLiteral("Thonburi")};
    if (code == QLatin1String("zh_CN"))
        return {QStringLiteral("Microsoft YaHei UI"), QStringLiteral("PingFang SC")};
    if (code == QLatin1String("zh_TW"))
        return {QStringLiteral("Microsoft JhengHei UI"), QStringLiteral("PingFang TC")};
    if (code == QLatin1String("ja"))
        return {QStringLiteral("Yu Gothic UI"), QStringLiteral("Meiryo UI"), QStringLiteral("Hiragino Sans")};
    if (code == QLatin1String("ko"))
        return {QStringLiteral("Malgun Gothic"), QStringLiteral("Apple SD Gothic Neo")};
    return {};
}

// Nạp bản dịch của app + của Qt (nút OK/Cancel, hộp chọn file...). Gọi SAU
// khi tạo QApplication, TRƯỚC khi dựng cửa sổ.
inline void install(QApplication &app, const QString &code)
{
    if (code != QLatin1String("vi")) {
        auto *t = new QTranslator(&app);
        if (t->load(QStringLiteral(":/i18n/hte_audio_") + code))
            app.installTranslator(t);
        else
            delete t;
    }
    // Bản dịch sẵn của Qt: thư mục translations/ cạnh .exe (windeployqt) hoặc của bộ Qt.
    const QStringList dirs = {QCoreApplication::applicationDirPath() + QStringLiteral("/translations"),
                              QLibraryInfo::path(QLibraryInfo::TranslationsPath)};
    for (const QString &dir : dirs) {
        auto *qt = new QTranslator(&app);
        if (qt->load(QStringLiteral("qtbase_") + code, dir)) {
            app.installTranslator(qt);
            break;
        }
        delete qt;
    }
}

} // namespace applang
