# CLAUDE.md — ghi chú cho Claude Code (repo videomix / HTE ProPlayer)

App C++17 / Qt 6.8 / libVLC 3.0.21. Chủ repo: anh Tuấn. Trả lời anh bằng tiếng Việt, ngắn gọn.

## Ba bản tách riêng, KHÔNG lẫn nhau (quyết định 12/12/2026)

| Bản | Cờ CMake | Exe | Tên hiển thị | Cập nhật | Dùng thử | Đóng gói |
|---|---|---|---|---|---|---|
| **Pro** (có video, YouTube, màn chiếu) | (mặc định) | `HaiTuEvent.exe` | HTE ProPlayer | online | không | `installer.iss` |
| **Audio .exe** | `-DHTE_AUDIO_ONLY=ON` | `HTEAudio.exe` | HTE ProPlayer Audio | online, kênh `hte-audio` | không | `installer_audio.iss` → `HTEAudioSetup.exe` |
| **Store** | `-DHTE_STORE_EDITION=ON` | `MusicPlayShow.exe` | **Music Play Show** | không (Store tự cập nhật) | 7 ngày rồi mua (3 USD) | `scripts/make_msix.ps1` → `.msix` chưa ký |

- Anh tập trung vào bản âm thanh. Bản Pro (video) không đẩy cập nhật cho người dùng nữa, nhưng vẫn giữ build được.
- Bản Store = bản âm thanh + `HTE_STORE_EDITION` + `HTE_NO_UPDATER`:
  - không biên dịch `update_checker.cpp`;
  - có `store_license_win.cpp` (C++/WinRT, `/std:c++20`), chỉ khoá khi chạy trong gói MSIX;
  - **không có chữ HTE / Hải Tú** ở bất kỳ chỗ nào người dùng thấy (tiêu đề, logo chìm trong khung Phổ tần, Giới thiệu, lọc file, thông báo bản quyền). Thêm chuỗi mới thì giữ quy tắc này: dùng `HTE_APP_DISPLAY_NAME` / `HTE_PROJECT_BRAND` hoặc `#ifdef HTE_STORE_EDITION`.
  - Icon riêng "Showlane" (3 vạch danh sách + nút phát, nền xanh ngọc): `resources/icon_store.ico`, `resources/msix/Assets/*.png`, `resources/app_store.rc`.
- Bản Audio .exe **không** có mã Store, không dùng thử; vẫn tự kiểm tra cập nhật.
- Ba bản có tên cài đặt/thư mục dữ liệu riêng, cài cùng máy không đè nhau. Cả ba mở được `.phatnhac` (bên trong file vẫn `"app": "hai-tu-event"` để tương thích, đừng đổi).

## Bản Pro: phím tắt màn chiếu (12/12/2026)

- Lỡ bật màn chiếu toàn màn hình đè lên chính màn điều khiển thì không bấm lại được app (cửa sổ chiếu luôn nằm trên, không nhận focus). Lối thoát:
  - `Ctrl+Shift+0` tắt màn chiếu; `Ctrl+Shift+1..9` bật hoặc chuyển màn chiếu sang "Màn N" (đúng số trong ô chọn màn); `Shift+Esc` vẫn tắt như cũ.
  - Windows: đăng ký phím **toàn hệ thống** (`RegisterHotKey`, `platform::registerOutputHotkeys`, nhận ở `ControlWindow::nativeEvent`), chạy cả khi app khác đang được chọn. Tổ hợp nào bị app khác giữ thì app tự bắt trong cửa sổ của mình (`ControlWindow::eventFilter`) và ghi 1 dòng vào log.
  - macOS: chỉ bắt trong app (⌘⇧0..9; ⌘⇧3/4/5 là phím chụp màn hình của macOS).
- Chưa build/thử trên Windows. Khi thử: bật màn chiếu ra Màn 1, bấm Ctrl+Shift+0 phải tắt; Ctrl+Shift+2 phải chuyển sang màn 2.

## Điều khiển một chạm trên trang nhạc (13/12/2026, nhánh `mc-controls`, CHƯA build)

- Có ở cả ba bản (trang nhạc dùng chung). Hàng nút "Một chạm" dưới thanh thiết bị: **MC nói** (F2), **Fade out** (F3), **Điệp khúc** (F4), **Lặp cả list**, **Trộn bài**, ô **Chuyển bài** (Tắt/1–10 s), nút **Phím điều khiển ▾**. Chi tiết: `docs/HANDOFF_AUDIO_ONLY.md` mục 11.
- Mã: `AudioPage` (enum `Ctl`, `runCtl`, `switchTo`, `nextIndex`), `AudioEngine::setDuck` / `rampUserGain` (2 hệ số gain nhân thêm, đổi mượt theo thời gian), `Track::chorusMs` (lưu trong `.phatnhac` khoá `chorusMs`, chỉ ghi khi >= 0).
- Một phím chỉ một việc: phím của bài và phím của nút điều khiển không được trùng (gán thì app từ chối).
- Nhánh `mc-controls` tách từ `audio-only` @ fd8df3b. Anh thử build xong thì gộp vào `audio-only`.

## Build — CHỈ khi anh Tuấn bảo

- **Không tự build trên GitHub**, không thêm trigger `push` cho workflow: lượt CI để dành cho macOS. Mọi commit kèm `[skip ci]`.
- Khi anh bảo build: Actions → **Build Windows** → Run workflow, nhánh `audio-only`, ô **edition** = `full` / `audio` / `store`.
  - `audio` → artifact `HTEAudio-Windows-Setup` (HTEAudioSetup.exe) + `HTEAudio-Windows-test`.
  - `store` → artifact `MusicPlayShow-msix` + `MusicPlayShow-Windows-test`.
  - Identity của gói Store: `MediaTools.MusicPlayShow` / `CN=369CC9A0-9032-4180-8FFE-74B085263081` / PublisherDisplayName `Media Tools`; PFN `MediaTools.MusicPlayShow_eafej0jce7ytg`; Store ID `9P5Q2F47FKZV`. Ghi sẵn làm mặc định trong `windows-audio.yml` và `scripts/make_msix.ps1`; biến kho `MSIX_*` (nếu đặt) được ưu tiên. Không đổi các mã này.
- Trên máy Windows:
  ```
  cmake -S . -B build-audio -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=<Qt>\msvc2022_64 -DHTE_AUDIO_ONLY=ON
  cmake -S . -B build-store -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=<Qt>\msvc2022_64 -DHTE_STORE_EDITION=ON
  ```
- Tự kiểm tra phần phát tiếng: `HTEAudio.exe --selftest-audio <file-báo-cáo>` (A1–A9, B, C phải OK).

## Phiên bản

- Giữ **0.8.1** cho mọi bản build thử. Không đổi số khi build thử.
- Chỉ lên **0.8.2** khi anh đã thử xong và mọi bản sửa đã vào. Khi đổi: `CMakeLists.txt` (`HTE_VERSION`), `resources/app.rc`, `resources/app_audio.rc`, `resources/app_store.rc`, `installer.iss`, `installer_audio.iss`.

## Lên Microsoft Store (anh Tuấn tự làm trên Partner Center)

Đầy đủ ở `docs/HANDOFF_AUDIO_ONLY.md` mục 6. Tóm tắt:
1. Account settings > **Programs** > ô Windows > **Get started** (Cá nhân/Công ty; *Publisher display name* hiện công khai trên Store, nên đặt tên trung tính).
2. Home > **Apps and games > New product > MSIX or PWA app** > "Music Play Show" > Check availability > **Reserve product name**.
3. App đó > **Product management > Product identity** > chép `Package/Identity/Name`, `Package/Identity/Publisher`, `Package/Properties/PublisherDisplayName` vào biến kho `MSIX_IDENTITY_NAME`, `MSIX_PUBLISHER`, `MSIX_PUBLISHER_DISPLAY_NAME`.
4. Đã xong 12/12: tên đã giữ, Identity ghi sẵn (xem trên). Build edition = store (khi anh bảo) ra gói nộp được. Gói run 48992154857 dùng Identity TẠM, bỏ.

## Nhánh và giới hạn

- Làm trên nhánh `audio-only`. **Không đẩy** lên `audio-0.8`, `master`, `mac-fixes`.
- Không đụng khoá ký số, secret, mật khẩu. Không ghi chúng vào repo.
- Tạo tài khoản Partner Center, giữ tên "Music Play Show", nộp Store, mua bán: anh Tuấn tự làm.

## Dịch giao diện (bản âm thanh + Store)

- Chuỗi gốc tiếng Việt; bản dịch ở `translations/hte_audio_*.ts` (9 ngôn ngữ, máy dịch, có ghi chú cần người bản xứ xem lại).
- Thêm chuỗi mới: `cmake --build <build> --target update_translations`, rồi điền bản dịch, không để `type="unfinished"`.
- Khi chạy lupdate tay nhớ đưa cả `src/update_checker.cpp/.h` vào danh sách nguồn (bản Store không biên dịch chúng nhưng bản Audio .exe cần chuỗi dịch của chúng).

## Tài liệu chi tiết

- `docs/STORE_SUBMISSION.md`: nộp Music Play Show lên Store từng bước + nội dung trang Store (Anh, Việt) + kế hoạch ảnh. Chỉ ghi tính năng app có thật.
- `docs/HANDOFF_AUDIO_ONLY.md`: bản âm thanh + Store (mục 0 là ba bản), Identity, nộp Store, mô tả Store 10 ngôn ngữ.
