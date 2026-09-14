// Profile QWebEngine DÙNG RIÊNG cho YouTube — tương đương
// session.fromPartition('persist:hte-youtube') của bản Electron.
//
// - Bền trên đĩa (giữ đăng nhập Google/Premium giữa các lần mở app).
// - Tách khỏi profile mặc định của app: mọi cấp quyền media/notifications chỉ
//   gắn lên CÁC TRANG chạy trên profile này (xem youtube_panel.cpp), KHÔNG đụng
//   tới QWebEngineProfile::defaultProfile().
// - Tiêm sẵn qwebchannel.js + youtube_hook.js để hook thẻ <video> thật khi phải
//   mở trang xem thật của youtube.com (chế độ dự phòng).
#pragma once

class QWebEngineProfile;

// Trả về profile chung (tạo 1 lần, gắn vào qApp). Không bao giờ null khi
// QtWebEngine sẵn sàng.
QWebEngineProfile *hteYoutubeProfile();
