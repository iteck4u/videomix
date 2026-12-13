# Sửa lỗi: bấm đúp file .phatnhac trên Mac mở app trống trơn

Nhánh: `fix-mac-open` (tách từ `audio-only`). Version giữ **0.8.1**. Chưa build.

## Triệu chứng (bản Pro 0.8.1, Mac Intel)
- Lưu dự án được, mở bằng menu **Tệp > Mở dự án** được.
- Bấm đúp file `.phatnhac` trong Finder (hoặc chuột phải > Mở bằng > app) thì app
  mở lên trống trơn.

## Nguyên nhân
1. macOS không đưa file qua dòng lệnh mà gửi sự kiện `QFileOpenEvent` tới app.
   Bản cũ chỉ gắn bộ bắt sự kiện SAU khi cửa sổ chính dựng xong
   (`window.show()`). Cửa sổ Pro dựng lâu (WebEngine, libVLC...), sự kiện tới
   trước lúc đó thì bị bỏ qua -> không nạp gì.
2. Kể cả khi nạp được, app vẫn đứng ở màn chọn hướng, lỗi (nếu có) chỉ hiện ở
   dòng trạng thái của trang Video nên không thấy.
3. Mở bằng Finder thì không có tham số dòng lệnh -> app còn hỏi "Khôi phục bản tự
   lưu" đè lên file vừa bấm.

## Đã sửa
- `src/file_open_app.h` (mới): `FileOpenApp` thay `QApplication`, bắt FileOpen từ
  lúc tạo app, giữ lại tới khi cửa sổ sẵn sàng. Ghi `FileOpen: ...` vào
  `haitu-debug.log` (~/Library/Application Support/Hai Tu Event/Hải Tú Event/).
- `src/main.cpp`: cả bản Pro và Audio dùng `FileOpenApp` + `hookFileOpen()`.
- `ControlWindow` / `AudioMainWindow`: `skipAutoSaveRecovery()`; mở bằng file thì
  không hỏi khôi phục; trên Mac hỏi trễ 1,2 s.
- Pro `testOpenProject`: KHÔNG tự chuyển trang (anh Tuấn muốn mở bằng file thì ở màn
  chọn hướng); lỗi hiện hộp thông báo; tìm lại file media dời chỗ
  (`ProjectIO::relinkMissing`).
- Màn nhỏ (MacBook 2015...): `fitToScreen()` bọc nội dung trong khung cuộn cho cửa sổ
  vừa màn; `askScaleToFit()` hỏi 1 lần thu nhỏ giao diện (ui/scalePercent, áp dụng khi
  mở lại app). Đã thử trên Mac 2015 (build lần 26): vừa màn.
- `ProjectIO::fileNameAnyOs`: hiểu đường dẫn Windows (`C:\...`) khi mở trên Mac.

## Kiểm tra trên Mac
1. Lưu 1 dự án, thoát app.
2. Bấm đúp file đó trong Finder -> app mở ở màn chọn hướng, chọn Video/Âm thanh thấy đủ
   cue/bài, không hỏi khôi phục.
3. Khi app đang chạy, bấm đúp 1 file khác -> mở file đó.
4. Chép dự án lưu trên Windows kèm file nhạc/video cùng thư mục sang Mac, bấm đúp ->
   dòng trạng thái báo "Đã tìm lại N file".
5. Nếu vẫn lỗi: gửi `haitu-debug.log` (xem có dòng `FileOpen:` không).

## Gộp (cho Claude Code)
- Gộp `fix-mac-open` vào `audio-only`. Không đụng version.
- File mới `src/file_open_app.h` đã thêm vào danh sách nguồn trong CMakeLists.txt.
