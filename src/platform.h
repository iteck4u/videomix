// Các điểm khác biệt hệ điều hành gom về 1 chỗ (Windows: platform_win.cpp,
// macOS: platform_mac.mm). Mọi hàm đều an toàn gọi nhiều lần.
#pragma once

class QWidget;

namespace platform {

// Tắt "App Nap" của macOS cho cả vòng đời app: khi cửa sổ điều khiển không ở
// trước, macOS bóp QTimer (poll/fade 60-120ms) -> fade giật, báo hết bài trễ.
// Windows: không làm gì.
void disableAppNap();

// Đang trình chiếu: giữ màn hình + máy KHÔNG ngủ. Gọi true khi mở màn chiếu,
// false khi đóng. (Windows: SetThreadExecutionState, macOS: NSProcessInfo.)
void setPresentationActive(bool on);

// Gọi SAU show() của cửa sổ màn chiếu (frameless) đã đặt geometry = màn hình.
// macOS: nâng window level lên TRÊN thanh menu + Dock, đứng yên trên mọi Space,
// không bị Mission Control / Cmd-Tab kéo đi — thay cho showFullScreen() (native
// fullscreen mở Space riêng có hiệu ứng trượt). Windows: không làm gì.
void configureOutputWindow(QWidget *w);

// true nếu nền tảng dùng configureOutputWindow() thay cho showFullScreen().
constexpr bool useBorderlessOutput()
{
#ifdef __APPLE__
    return true;
#else
    return false;
#endif
}

} // namespace platform
