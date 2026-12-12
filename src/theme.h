// NGUON STYLE DUY NHAT cua giao dien (token). Moi mau / co chu / khoang cach /
// bo goc / chieu cao control deu khai bao O DAY, khong o widget nao khac.
//
//  - style.qss dung token qua ten "@tenToken" (vd "@accent", "@fsBody",
//    "@sp8") - theme::styleSheet() thay token -> gia tri luc nap.
//  - Code ve tay (QPainter) lay mau qua theme::color(theme::C::accent)...
//
// Quy tac:
//  - Mau GIU NHAN DIEN HTE: nen toi, GO cam #FF6A2B, armed cyan #46D6FF,
//    live do #E8432E, so/timecode font monospace. 4 muc nen (bg0 sau nhat ->
//    bg3 noi nhat), vien, chu chinh/phu/mo. Chu/nen >= 4.5:1 (WCAG, do luc
//    thiet ke): text/bg2 14.2, textDim/bg1 6.9, onGo/go 6.7, onFill/armed 11.4,
//    trang/liveFill 5.3, trang/successFill 5.0, liveText/bg1 6.4.
//    Cyan (armed) cung la mau focus / dang chon; cam (go) la nut thao tac chinh.
//  - Chu: 1 ho font (Inter, nhung trong :/fonts) + 1 ho monospace cho so/timecode.
//    Co chu: tieu de 15, thuong 12, nho 11, so/timecode 12, dong ho lon 30.
//  - Khoang cach: thang 4 / 8 / 12 / 16 / 24.
//  - Bo goc: 6 (nut, o nhap) / 10 (panel).
//  - Chieu cao bam: control >= 32, nut thao tac chinh >= 40, 2 nut ke nhau
//    cach >= 8 (theme::kSp8 cho layout spacing).
#pragma once

#include <QColor>
#include <QString>
#include <QStringList>

namespace theme {

// ---- Mau ----
enum class C {
    bg0,          // nen sau nhat (cua so, vung video)
    bg1,          // panel
    bg2,          // control (nut, o nhap)
    bg3,          // control hover / noi
    border,       // vien thuong
    borderStrong, // vien hover
    text,         // chu chinh
    textDim,      // chu phu
    textDisabled, // chu control disabled (co y mo, < 4.5:1)
    go,           // GO cam - nut thao tac chinh
    goHover,
    onGo,         // chu tren nen cam
    armed,        // cyan - san sang / focus / dang chon
    armedHover,
    onFill,       // chu toi tren nen sang (armed / success / warn)
    live,         // do LIVE (vien, cham, chi bao)
    liveFill,     // nen do dam cho nut co chu trang (STOP, xoa)
    liveText,     // chu do tren nen toi
    success,      // xanh la (cham OK, chi bao)
    successFill,  // nen xanh la dam cho nut co chu trang (PHAT, MAN 2 bat)
    warn,         // vang (Tam dung)
    onLive,       // chu trang tren liveFill / successFill
    // ---- ve tay trang Am thanh (waveform / pho tan) ----
    waveAhead,     // song CHUA phat (cyan toi)
    waveUndecoded, // song chua phan tich xong
    specLow,       // pho tan: chan cot (cyan dam)
    specPeak,      // pho tan: dinh cot (cyan rat sang)
};

QColor color(C c);
QString hex(C c); // "#RRGGBB" - cho cho buoc phai ghep chuoi (tranh dung o widget)

// ---- Chu ----
inline constexpr int kFsTitle = 15;
inline constexpr int kFsBody = 12;
inline constexpr int kFsSmall = 11;
inline constexpr int kFsMono = 12;
inline constexpr int kFsHeading = 18; // ten the chon huong
inline constexpr int kFsDisplay = 30; // dong ho dem nguoc, tieu de man dau (doc tu xa)

// ---- Khoang cach (thang 4/8/12/16/24) ----
inline constexpr int kSp4 = 4;
inline constexpr int kSp8 = 8;
inline constexpr int kSp12 = 12;
inline constexpr int kSp16 = 16;
inline constexpr int kSp24 = 24;

// ---- Bo goc ----
inline constexpr int kRadiusControl = 6;
inline constexpr int kRadiusPanel = 10;

// ---- Kich thuoc bam ----
inline constexpr int kControlH = 32;  // moi nut / o nhap
inline constexpr int kPrimaryH = 40;  // GO, Play/Pause, Stop...

// ---- The chon huong (man dau) ----
inline constexpr int kModeCardW = 250;
inline constexpr int kModeCardH = 190;

// Nap :/style.qss, thay moi "@token" bang gia tri. Token khong ton tai -> ghi
// canh bao qWarning (de phat hien go sai ten), giu nguyen chuoi.
QString styleSheet();

// Nap font nhung (:/fonts/*.ttf). Goi 1 lan sau khi tao QApplication.
void loadFonts();

// Font dự phòng chèn SAU "Inter" (chữ Thái / Hán / Nhật / Hàn ở bản nhiều ngôn
// ngữ). Gọi TRƯỚC styleSheet(). Mặc định rỗng -> y như cũ.
void setExtraUiFonts(const QStringList &families);

} // namespace theme
