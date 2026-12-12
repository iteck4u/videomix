// Các điểm khác biệt hệ điều hành gom về 1 chỗ (Windows: platform_win.cpp,
// macOS: platform_mac.mm). Mọi hàm đều an toàn gọi nhiều lần.
#pragma once

class QWidget;
class QByteArray;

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

// Phím tắt màn chiếu TOÀN HỆ THỐNG Ctrl+Shift+0..9 (chạy cả khi cửa sổ màn
// chiếu đang che app, hay app khác đang được chọn). Windows: RegisterHotKey gắn
// vào cửa sổ w. Trả về bitmask chữ số đăng ký được (bit d = Ctrl+Shift+d);
// 0 = nền tảng không hỗ trợ hoặc app khác đã giữ tổ hợp đó -> app tự bắt phím
// trong cửa sổ của mình thay thế.
int registerOutputHotkeys(QWidget *w);
void unregisterOutputHotkeys(QWidget *w);
// Từ QWidget::nativeEvent: trả 0..9 nếu là phím tắt ở trên, -1 nếu không.
int outputHotkeyFromNativeEvent(const QByteArray &eventType, void *message);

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
