# Nhánh `mac-fixes` — bàn giao (12/12/2026)

Nhánh này tách từ `master` (commit `9427e88`). **Chưa gộp vào `master`.** Mỗi chỗ sửa là một commit riêng để dễ xem và dễ bỏ lại nếu cần.

## Đã thay đổi gì

| Thứ tự | Commit (tiêu đề bắt đầu bằng) | Nội dung |
|---|---|---|
| 1–18 | `Sua muc 1` … `Sua muc 18` | 18 chỗ sửa trong `REVIEW_HTE_ProPlayer.md`, áp đúng theo `FIX_HANDOFF_HTE_ProPlayer.md` (kết quả giống hệt `HTE_fixes.patch`) |
| 19 | `Tra lai dia chi may chu cap nhat` | Trả lại tên miền DDNS thật cho `kDefaultServer` trong `src/update_checker.cpp` (chỉ dùng để kiểm tra bản cập nhật) |
| 20 | `Sua them: trang Am thanh` | Xoá bài khi đang chờ gán phím tắt làm lệch chỉ số (tìm thấy khi rà lại, cùng loại lỗi với mục 11) |
| 21–22 | `CI: ...`, `CI Windows: ...` | Thêm `.github/workflows/windows.yml` (build + đóng gói `HaiTuEventSetup.exe`), cho cả hai workflow chạy khi đẩy nhánh `mac-fixes` |
| 23 | `Tai lieu: ...` | File này |

Danh sách 18 mục:

1. Crossfade bị cắt ngang làm đen/đứng hình (`video_stage`)
2. Mở màn 2 thì tiếng video phát hai lần (`control_window`: tắt tiếng preview khi màn 2 mở)
3. Màn 2 không còn giành focus; Esc trơn không tắt LED, **Shift+Esc** mới tắt (`output_window`, `control_window`)
4. YouTube trên LED: che đen tới khi ép toàn màn hình xong, không chớp trắng, Blackout giữ đen cả lúc trang đang nạp (`youtube_panel`, `output_window`)
5. Video không loop không bị cắt sớm 0,4s; loop có out-point không giật (`video_stage`)
6. In-point áp ngay từ đầu bằng `:start-time` (`media_engine`)
7. Bài có fade-in không "bụp" lúc bắt đầu (`audio_engine`)
8. Đổi Chế độ (fit) khi đang live không làm LED chạy lại từ đầu (`control_window`)
9. Mở màn 2 giữa lúc phát: LED vào thẳng đúng vị trí (`video_stage`, `output_window`, `control_window`)
10. Hỏi lại trước khi Xoá hết / Dự án mới / Mở dự án / Thoát khi đang phát (`control_window`)
11. Xoá/di chuyển cue không làm lệch cue đang arm hay ô đang gán phím (`control_window`)
12. Chọn card âm thanh/màn hình xong, Space/GO và phím tắt vẫn ăn (`control_window`)
13. Trang Âm thanh: hết bài thì chuyển theo playlist ĐANG PHÁT, không theo playlist đang xem (`audio_page`)
14. Lưu cài đặt chung (màn chiếu, card âm thanh, crossfade, âm lượng, fit, khi hết video/bài) bằng QSettings (`control_window`, `audio_page`)
15. Thêm nhiều nhạc không treo giao diện: đo độ dài ở thread nền, có timeout (`media_engine`, `audio_page`, `control_window`)
16. Profile YouTube từ chối mic/camera/thông báo; trang chỉ đi tới YouTube/Google, link ngoài mở bằng trình duyệt (`youtube_panel`)
17. Tạo thumbnail không bao giờ ra loa (`media_engine`, `thumbnailer`)
18. macOS: bấm đúp file `.phatnhac` trong Finder mở được (`main.cpp`, `control_window`, `CMakeLists.txt`, file mới `cmake/Info.plist.in`)

## Tình trạng build

Build trên GitHub Actions của nhánh này (commit cuối): xem tab **Actions**, lọc nhánh `mac-fixes`.

- macOS Apple silicon (arm64) và Intel (x86_64): build, ký ad-hoc, chạy thử 15 giây, tạo `.dmg`.
- Windows x64: build Release, gom DLL Qt + libVLC + ffmpeg + MSVC runtime, chạy thử 15 giây, tạo `HaiTuEventSetup.exe`.

File cài đặt tải ở mục **Artifacts** cuối trang mỗi lần chạy: `HaiTuEvent-macOS-arm64`, `HaiTuEvent-macOS-x86_64`, `HaiTuEvent-Windows-Setup`.

Lỗi build Mac hôm 10/12 (2 lần chạy hỏng) nằm ở bước **Cài Qt 6.8.3** của GitHub, không phải lỗi code; các lần chạy sau trên `master` đã xanh.

## Đồng bộ về máy

Lần đầu (máy đã có repo `videomix`):

```
git fetch origin
git switch mac-fixes
git pull
```

Những lần sau chỉ cần `git pull` khi đang ở nhánh `mac-fixes`. Quay lại bản cũ: `git switch master`.

## Build trên Mac

Cần Xcode Command Line Tools, CMake và Qt 6.8.3 cho macOS (kèm WebEngine, WebChannel, Positioning, Multimedia).

```
QT_DIR=~/Qt/6.8.3/macos scripts/build-mac.sh
```

Script tự tải VLC 3.0.21 và ffmpeg nếu chưa có, rồi ra `dist-mac/HaiTuEvent-macOS-<arm64|x86_64>.dmg`. Muốn build bản Intel trên máy Apple silicon: thêm `ARCH=x86_64` trước lệnh.

## Build trên Windows

Như cũ: `.\build.ps1 -Release` để chạy thử, `.\package.ps1` để ra `dist\HaiTuEventSetup.exe`.

## Cần thử trên máy thật trước khi dùng cho show

Build xanh chỉ có nghĩa là biên dịch và mở app được. Chưa ai thử các thao tác dưới đây:

- **Video:** bấm GO liên tục khi đang crossfade; cue không loop chạy tới khung cuối; cue có in-point không chớp khung đầu; đổi Chế độ khi đang live; mở màn 2 giữa chừng thì LED vào đúng vị trí.
- **Màn 2:** sau khi mở màn 2, Space và phím tắt vẫn ăn; Esc trơn không tắt LED, Shift+Esc mới tắt; không còn vọng tiếng.
- **YouTube:** LED đen tới khi video toàn màn hình, không chớp trắng; bật Blackout rồi phát video mới, LED vẫn đen; đăng nhập Google trong khung YouTube vẫn được.
- **Âm thanh:** đang phát playlist A, chuyển sang xem playlist B, hết bài A vẫn sang bài kế của A; thêm 50 bài không đơ; bài có fade-in không bụp.
- **Cài đặt:** chọn màn chiếu, card âm thanh, âm lượng, tắt app mở lại vẫn giữ.
- **macOS:** bấm đúp file `.phatnhac` trong Finder mở đúng dự án; màn chiếu phủ kín, không bị thanh menu/Dock đè.

## Ghi chú cho Claude Code khi gộp

- Gộp bằng merge thường hoặc rebase lên `master`; mỗi commit tự đứng được, thứ tự trên là thứ tự áp.
- Mục 10 và 18 dùng `AudioPage::isLive()` của mục 13: nếu chỉ lấy một phần, lấy mục 13 trước.
- Sau khi gộp, có thể bỏ `mac-fixes` khỏi `branches:` trong `.github/workflows/macos.yml` và `windows.yml`.
- `scripts/build-mac.sh` không sửa Info.plist bằng PlistBuddy, nên `cmake/Info.plist.in` (khai đuôi `.phatnhac`) không bị ghi đè.
