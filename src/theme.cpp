#include "theme.h"

#include <QDebug>
#include <QFile>
#include <QFontDatabase>
#include <QRegularExpression>

#include <algorithm>
#include <vector>

namespace theme {

namespace {

struct ColorDef
{
    C id;
    const char *name; // ten token trong QSS (khong co '@')
    const char *hex;
};

// Bang mau DUY NHAT.
constexpr ColorDef kColors[] = {
    {C::bg0, "bg0", "#0B0D10"},
    {C::bg1, "bg1", "#14171C"},
    {C::bg2, "bg2", "#1B1F26"},
    {C::bg3, "bg3", "#252A33"},
    {C::border, "border", "#2A303A"},
    {C::borderStrong, "borderStrong", "#3D4552"},
    {C::text, "text", "#EDEEF0"},
    {C::textDim, "textDim", "#9BA1AB"},
    {C::textDisabled, "textDisabled", "#5C636E"},
    {C::go, "go", "#FF6A2B"},
    {C::goHover, "goHover", "#FF8450"},
    {C::onGo, "onGo", "#1C0B04"},
    {C::armed, "armed", "#46D6FF"},
    {C::armedHover, "armedHover", "#7FE4FF"},
    {C::onFill, "onFill", "#0B0D10"},
    {C::live, "live", "#E8432E"},
    {C::liveFill, "liveFill", "#C8321F"},
    {C::liveText, "liveText", "#FF6B57"},
    {C::success, "success", "#3ED598"},
    {C::successFill, "successFill", "#17804A"},
    {C::warn, "warn", "#FFC531"},
    {C::onLive, "onLive", "#FFFFFF"},
    {C::waveAhead, "waveAhead", "#2C5468"},
    {C::waveUndecoded, "waveUndecoded", "#243447"},
    {C::specLow, "specLow", "#1E6F8C"},
    {C::specPeak, "specPeak", "#B8F1FF"},
};

// Font du phong them sau "Inter" (setExtraUiFonts).
QStringList &extraUiFonts()
{
    static QStringList fonts;
    return fonts;
}

// Token chi dung trong QSS: nen pha mau (tint) cho selected/hover + kich thuoc.
// Gia tri so lay tu hang so trong theme.h -> 1 nguon duy nhat.
std::vector<std::pair<QString, QString>> buildTokens()
{
    std::vector<std::pair<QString, QString>> t;
    for (const ColorDef &c : kColors)
        t.emplace_back(QString::fromLatin1(c.name), QString::fromLatin1(c.hex));

    t.emplace_back("goSoft", "rgba(255,106,43,0.16)");
    t.emplace_back("armedSoft", "rgba(70,214,255,0.14)");
    t.emplace_back("liveSoft", "rgba(232,67,46,0.16)");
    // Nen dong dang chon / dang phat / cho gan phim (pha san tren bg2, giu mau cu).
    t.emplace_back("armedTint", "#182430");
    t.emplace_back("liveTint", "#22161A");
    t.emplace_back("goTint", "#241A12");
    t.emplace_back("overlay", "rgba(11,13,16,0.85)"); // nen badge de len anh
    // O bai nhac huong Am thanh: giu mau xanh nhan dien (chu trang >= 6:1).
    t.emplace_back("tileTop", "#286493");
    t.emplace_back("tileBottom", "#153956");
    t.emplace_back("tileBorder", "#3C6E96");
    t.emplace_back("tileLiveTop", "#913B49");
    t.emplace_back("tileLiveBottom", "#4B202C");
    // Chu phu tren o bai nhac (loai file, thoi luong) - sang hon textDim vi nen o xanh/do.
    t.emplace_back("tileTextDim", "#D2DEE9");

    {
        QString ui = QStringLiteral("\"Inter\", ");
        for (const QString &f : extraUiFonts())
            ui += QLatin1Char('"') + f + QStringLiteral("\", ");
        ui += QStringLiteral("\"Segoe UI\", sans-serif");
        t.emplace_back("fontUi", ui);
    }
    t.emplace_back("fontMono", "\"Consolas\", \"Cascadia Mono\", \"Menlo\", monospace");

    const auto px = [](int v) { return QString::number(v) + "px"; };
    t.emplace_back("fsTitle", px(kFsTitle));
    t.emplace_back("fsBody", px(kFsBody));
    t.emplace_back("fsSmall", px(kFsSmall));
    t.emplace_back("fsMono", px(kFsMono));
    t.emplace_back("fsDisplay", px(kFsDisplay));
    t.emplace_back("fsHeading", px(kFsHeading));
    t.emplace_back("fontBrand", "\"Oswald\", \"Inter\", sans-serif");
    t.emplace_back("sp4", px(kSp4));
    t.emplace_back("sp8", px(kSp8));
    t.emplace_back("sp12", px(kSp12));
    t.emplace_back("sp16", px(kSp16));
    t.emplace_back("sp24", px(kSp24));
    t.emplace_back("rCtrl", px(kRadiusControl));
    t.emplace_back("rPanel", px(kRadiusPanel));
    t.emplace_back("hCtrl", px(kControlH));
    t.emplace_back("hPrimary", px(kPrimaryH));
    // QSS: min-height la chieu cao NOI DUNG -> tru 2px vien de tong = hCtrl/hPrimary.
    t.emplace_back("hCtrlIn", px(kControlH - 2));
    t.emplace_back("hPrimaryIn", px(kPrimaryH - 2));
    // The chon huong: QSS min/max = noi dung -> tru 2px vien (giu dung setFixedSize).
    t.emplace_back("modeCardWIn", px(kModeCardW - 2));
    t.emplace_back("modeCardHIn", px(kModeCardH - 2));
    // Thanh truot: ranh 6px, tay nam tron sp16 can giua ranh.
    t.emplace_back("sliderGroove", px(6));
    t.emplace_back("sliderGrooveR", px(3));
    t.emplace_back("sliderHandleMargin", px(-(kSp16 - 6) / 2));

    // Ten dai thay truoc ("@bg3" khong duoc an mat 1 phan cua "@bg30"...).
    std::sort(t.begin(), t.end(), [](const auto &a, const auto &b) { return a.first.size() > b.first.size(); });
    return t;
}

} // namespace

QColor color(C c)
{
    for (const ColorDef &d : kColors)
        if (d.id == c)
            return QColor(QString::fromLatin1(d.hex));
    return QColor(Qt::magenta); // khong bao gio xay ra - de lo ra neu thieu
}

QString hex(C c)
{
    return color(c).name(QColor::HexRgb).toUpper();
}

QString styleSheet()
{
    QFile f(QStringLiteral(":/style.qss"));
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    QString qss = QString::fromUtf8(f.readAll());
    for (const auto &[name, value] : buildTokens())
        qss.replace('@' + name, value);

    // Con "@xxx" nao chua thay = go sai ten token.
    static const QRegularExpression left(QStringLiteral("@[A-Za-z][A-Za-z0-9]*"));
    auto it = left.globalMatch(qss);
    while (it.hasNext())
        qWarning() << "[theme] token khong ton tai:" << it.next().captured(0);
    return qss;
}

void loadFonts()
{
    for (const char *path : {":/fonts/Inter-Regular.ttf", ":/fonts/Inter-SemiBold.ttf", ":/fonts/Inter-Bold.ttf",
                             ":/fonts/Inter-ExtraBold.ttf", ":/fonts/Inter-Black.ttf", ":/fonts/Oswald-Bold.ttf"}) {
        if (QFontDatabase::addApplicationFont(QString::fromLatin1(path)) < 0)
            qWarning() << "[theme] khong nap duoc font" << path;
    }
}

void setExtraUiFonts(const QStringList &families)
{
    extraUiFonts() = families;
}

} // namespace theme
