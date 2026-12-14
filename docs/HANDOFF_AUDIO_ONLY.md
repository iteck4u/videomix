# Bản chỉ âm thanh: HTE ProPlayer Audio (.exe) và Music Play Show (Microsoft Store)

Nhánh: `audio-only` (tách từ `audio-0.8`). Phiên bản vẫn **0.8.1** (chưa đổi số).
Bản đầy đủ HTE ProPlayer KHÔNG bị ảnh hưởng: mặc định `HTE_AUDIO_ONLY=OFF`, build y như cũ.

## 0. Ba bản tách riêng (12/12/2026)

| Bản | Cờ CMake | Exe | Tên hiển thị | Cập nhật | Dùng thử | Đóng gói |
|---|---|---|---|---|---|---|
| Pro (có video) | (mặc định) | `HaiTuEvent.exe` | HTE ProPlayer | online | không | `installer.iss` |
| Audio .exe | `-DHTE_AUDIO_ONLY=ON` | `HTEAudio.exe` | HTE ProPlayer Audio | online, kênh `hte-audio` | không | `HTEAudioSetup.exe` (`installer_audio.iss`) |
| Store | `-DHTE_STORE_EDITION=ON` | `MusicPlayShow.exe` | **Music Play Show** | không (Store tự cập nhật) | 7 ngày rồi mua 3 USD | `.msix` (`scripts/make_msix.ps1`) |

- Bản Store tự bật `HTE_AUDIO_ONLY` (cùng giao diện nhạc), thêm `HTE_STORE_EDITION`, `HTE_NO_UPDATER`: **không biên dịch** `update_checker.cpp`; có `store_license_win.cpp` (dùng thử/mua). Bản Audio .exe **không** có mã Store, không có dùng thử.
- Bản Store không có chữ HTE / Hải Tú: tiêu đề, logo chìm trong khung Phổ tần ("Music Play Show"), hộp Giới thiệu (đoạn mô tả trung tính, không số điện thoại), lọc file "Dự án Music Play Show (*.phatnhac)", thông báo bản quyền, tên file log. Icon riêng **Showlane** (3 vạch danh sách + nút phát, nền xanh ngọc): `resources/icon_store.ico` + `resources/msix/Assets/*.png` (sinh từ ảnh 1024 px). Thông tin exe: `resources/app_store.rc`.
- Cài đặt/bản tự lưu riêng (`QSettings` tổ chức + tên = "Music Play Show"), nên 3 bản cài cùng máy không đè nhau. Cả 3 đều mở được file `.phatnhac` (định dạng giữ nguyên `"app": "hai-tu-event"` bên trong file để tương thích).
- CI: **Actions → Build Windows → Run workflow**, nhánh `audio-only`, ô **edition** = `full` / `audio` / `store`. `audio` ra `HTEAudio-Windows-Setup` + `HTEAudio-Windows-test`; `store` ra `MusicPlayShow-msix` + `MusicPlayShow-Windows-test` (không có Setup.exe).
- Tên "Music Play Show": tra nhanh trên web ngày 12/12 không thấy app trùng đúng tên (có tên gần giống: ShowPlayer Pro, Play On Cue, Go Show Audio). Chưa tra trong Microsoft Store và nhãn hiệu. Anh Tuấn tự giữ tên trên Partner Center; Identity mới của tên này điền vào biến kho `MSIX_IDENTITY_NAME` (và `MSIX_STORE_DISPLAY_NAME` nếu khác "Music Play Show").

## 1. Bản âm thanh có gì

- Cùng mã nguồn, bật bằng `-DHTE_AUDIO_ONLY=ON`. Mở ra là **trang nhạc luôn**, không có màn chọn hướng.
- Bỏ: hướng Video, màn chiếu, capture, xem trước, YouTube/QtWebEngine.
- **Phổ tần**: kiểu **Đồng hồ VU** là đồng hồ kim analog (mặt kem, thang -20…0 đen, 0…+3 đỏ, thang %, kim có quán tính ~300 ms; khung rộng thì hiện 2 đồng hồ L/R). Ô tích **Giữ đỉnh** trong menu PHỔ TẦN (lưu lại giữa các lần mở) cho mỗi cột một vạch đỉnh giữ ~0,6 giây rồi rơi chậm; chỉ áp dụng các kiểu dạng cột, tự tắt (mờ) khi chọn VU.
- **Chống giật tiếng bài dài**: VLC đưa mẫu theo đồng hồ máy, card đọc theo thạch anh riêng (lệch 100–300 phần triệu là thường). Trước đây lệch dồn quá 250 ms (bài ~30 phút) thì app phải nhảy = 1 cái giật. Giờ `PcmBridge` bù trôi mượt: đọc mẫu nhanh/chậm tối đa 0,5 % (nội suy Hermite, không nghe ra), kéo lệch về 0. Tự kiểm tra A9 (card lệch ±0,1 % trong 20 phút) không nhảy lần nào. Luồng ra loa đăng ký MMCSS "Pro Audio"; ffmpeg vẽ dạng sóng chạy ưu tiên thấp, 1 luồng; mặt đồng hồ VU vẽ sẵn 1 lần.
- **Lấy mẫu vừa phải (nhẹ máy)**: phổ tần FFT 2048 điểm, vẽ 25 hình/giây; dạng sóng giải mã ở 4 kHz mono.
- **Nhật ký âm thanh**: Tệp > Mở nhật ký âm thanh (`%LOCALAPPDATA%\\<app>\\audio-log.txt`). Ghi mỗi lần hụt tiếng / phải nhảy canh giờ (giờ, bài, card, đệm còn bao nhiêu) và 5 phút một lần độ trôi đồng hồ card.
- **Kiểm tra cập nhật**: bản cài bằng `HTEAudioSetup.exe` hoặc bản giải nén có Tệp > Kiểm tra cập nhật và tự kiểm 4 giây sau khi mở, trên cùng server với HTE đầy đủ nhưng **kênh riêng `hte-audio`** nên chỉ thấy bản cập nhật của bản âm thanh. Bản cài từ Microsoft Store (chạy trong gói MSIX) tự tắt phần này, Store lo cập nhật. Xem mục 10.
- Giữ: danh sách phát, phím tắt từng bài, sóng âm, phổ tần (6 kiểu), đếm ngược, chọn thiết bị âm thanh, âm lượng, cắt/fade, Cỡ giao diện.
- Tên riêng **HTE ProPlayer Audio**, file `HTEAudio.exe`, cài đặt/bản tự lưu riêng → chạy song song với bản đầy đủ được.
- **Lưu file kỹ hơn**:
  - Dấu **●** trên tiêu đề khi có thay đổi chưa lưu; đóng app / mở dự án khác / tạo mới đều hỏi Lưu – Không lưu – Hủy.
  - Ghi an toàn (QSaveFile): mất điện / rút USB lúc đang lưu không làm hỏng file cũ.
  - Lần ghi đè đầu tiên mỗi phiên giữ bản cũ thành `.phatnhac.bak`.
  - Tự lưu mỗi 1 phút: dự án đã có file thì lưu thẳng vào file; chưa có file thì giữ bản nháp và hỏi khôi phục lần mở sau. Thư mục dự án mất (rút USB) thì báo, không lưu bừa chỗ khác.
  - Tệp > Mở gần đây. Mở dự án ở máy khác: bài nào bị đổi chỗ sẽ được tìm lại theo tên file trong thư mục dự án.
- **10 ngôn ngữ giao diện**: Việt (gốc), Anh, Thái, Trung giản thể, Trung phồn thể, Indonesia, Nhật, Hàn, Tây Ban Nha, Bồ Đào Nha (Brazil). Tự chọn theo ngôn ngữ Windows; đổi tay ở **Tệp > Ngôn ngữ / Language** (nhớ lại, mở lại app để áp dụng). Phông Thái/Trung/Nhật/Hàn dùng phông có sẵn của Windows.
  - ⚠️ Bản dịch là **máy dịch**, mỗi câu trong `translations/hte_audio_*.ts` có ghi chú "Machine translation — needs review by a native speaker". Nên nhờ người bản xứ xem lại (mở file .ts bằng Qt Linguist).
- **Điều khiển một chạm khi dẫn chương trình**: MC nói, Fade out, Điệp khúc, Lặp cả list, Trộn bài, Chuyển bài mượt, gán phím cho từng nút (xem mục 11).
- **Dùng thử 7 ngày rồi mua** (xem mục 4).
- Trợ giúp > **Giấy phép phần mềm nguồn mở** hiện đủ thông báo bản quyền (Qt, libVLC, FFmpeg, KISS FFT, phông Inter/Oswald, biểu tượng Lucide).

## 2. Build

### Trên GitHub (khuyên dùng)
Workflow `.github/workflows/windows-audio.yml` **không tự chạy khi push code**. Cách chạy:
- **Actions → Build Windows → Run workflow**, chọn nhánh `audio-only`, ô **edition = audio** (bản cài .exe) hoặc **store** (Music Play Show .msix). (edition = full là bản HTE đầy đủ như cũ.)
- Hoặc đẩy một tag tên `audio-build-...`, ví dụ `git tag audio-build-2 && git push origin audio-build-2`.
- Khi file workflow đã gộp vào `master`, Actions sẽ có thêm mục riêng *Build Windows - Audio (.exe) / Music Play Show (Store)* với ô edition + 4 ô nhập Identity.

Identity (mục 3) lấy theo thứ tự: ô nhập của Run workflow → biến kho (Settings > Secrets and variables > Actions > **Variables**: `MSIX_IDENTITY_NAME`, `MSIX_PUBLISHER`, `MSIX_PUBLISHER_DISPLAY_NAME`, `MSIX_STORE_DISPLAY_NAME`; biến cũ `MSIX_DISPLAY_NAME` không còn dùng) → Identity thật của Music Play Show ghi sẵn (mục 3). Không cần tạo biến kho.

Kết quả (Artifacts):
- `HTEAudio-Windows-test`: thư mục app, chạy thẳng `HTEAudio.exe` để thử (không khoá dùng thử).
- `HTEAudio-Windows-Setup`: `HTEAudioSetup.exe`, bộ cài để thử trên máy (Start menu, lối tắt Desktop, gỡ trong Settings > Apps). Cài riêng thư mục, chạy song song với HTE đầy đủ; không qua Store nên không khoá dùng thử. Mã: `installer_audio.iss`.
- `MusicPlayShow-msix` (chỉ edition = store): `MusicPlayShow_0.8.1.0_x64.msix` **chưa ký** — đúng loại để nộp Store, Store tự ký.
- `MusicPlayShow-Windows-test` (chỉ edition = store): thư mục app bản Store, chạy thẳng `MusicPlayShow.exe` (ngoài gói MSIX thì không khoá dùng thử).
- `selftest-audio-windows`: báo cáo tự kiểm tra phần phát tiếng.

Workflow dùng ffmpeg bản **LGPL** (BtbN) thay cho bản GPL của bản đầy đủ, vì bản này đem bán.

### Trên máy Windows
```
cmake -S . -B build-audio -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=<Qt 6.8>\msvc2022_64 -DHTE_AUDIO_ONLY=ON
cmake --build build-audio --config Release
```
Cần Qt có module Multimedia + Linguist Tools, Windows 10/11 SDK (C++/WinRT có sẵn trong SDK), libVLC 3.0.21 và ffmpeg.exe trong `third_party/` như bản đầy đủ.
Đóng gói .msix: chép thư mục app (như bước "Đóng gói thư mục app" trong workflow) rồi
```
pwsh scripts/make_msix.ps1 -AppDir dist/MusicPlayShow -OutDir dist -IdentityName "..." -Publisher "CN=..." -PublisherDisplayName "..."
```
Bản Store build bằng `-DHTE_STORE_EDITION=ON` (thay cho `-DHTE_AUDIO_ONLY=ON`).

## 3. Ba giá trị Identity — điền ở đâu

**Đã có (12/12/2026, anh Tuấn giữ tên trên Partner Center):**

| Mục Partner Center | Giá trị |
|---|---|
| Package/Identity/Name | `MediaTools.MusicPlayShow` |
| Package/Identity/Publisher | `CN=369CC9A0-9032-4180-8FFE-74B085263081` |
| Package/Properties/PublisherDisplayName | `Media Tools` |
| Package Family Name (PFN) | `MediaTools.MusicPlayShow_eafej0jce7ytg` |
| Store ID | `9P5Q2F47FKZV` |

Ba giá trị đầu đã ghi sẵn làm mặc định trong `windows-audio.yml` và `scripts/make_msix.ps1`, nên Run workflow edition = store không cần biến kho nữa (biến kho / ô nhập vẫn được ưu tiên nếu có). Các mã này không bí mật: chúng nằm sẵn trong AppxManifest của gói.


Lấy ở **Partner Center > (ứng dụng) > Product management > Product identity**:

| Partner Center ghi | Biến kho GitHub | Ô nhập (mục riêng, khi đã gộp vào master) | Tham số make_msix.ps1 |
|---|---|---|---|
| Package/Identity/Name | `MSIX_IDENTITY_NAME` | `identity_name` | `-IdentityName` |
| Package/Identity/Publisher (dạng `CN=XXXXXXXX-...`) | `MSIX_PUBLISHER` | `publisher` | `-Publisher` |
| Package/Properties/PublisherDisplayName | `MSIX_PUBLISHER_DISPLAY_NAME` | `publisher_display_name` | `-PublisherDisplayName` |
| Tên app đã giữ chỗ (Reserved name) | `MSIX_DISPLAY_NAME` | `display_name` | `-DisplayName` |

Chép **nguyên văn**, kể cả chữ hoa/thường và dấu chấm. Không cần sửa file nào trong repo: mẫu manifest ở `resources/msix/AppxManifest.xml.in`, script tự điền vào.
Đây không phải bí mật: dùng mục **Variables** (không cần Secrets).

## 4. Dùng thử 7 ngày + giá

**Trong Partner Center** (Pricing and availability của bài nộp):
- **Base price**: chọn mức 3 USD. Store dùng bậc giá có sẵn; nếu không có đúng 3.00 thì chọn **2.99 USD**.
- **Free trial**: chọn **7 days**.
- Thị trường (Markets): để mặc định tất cả, hoặc chọn nước muốn bán.

**Trong app** (chỉ khi cài từ Store, tức chạy trong gói MSIX):
- Hỏi Store bằng `Windows.Services.Store` → `StoreContext::GetAppLicenseAsync()` (IsTrial / IsActive / ExpirationDate), ở luồng nền, kiểm lại khi cửa sổ được bật lên (tối đa 5 giây/lần).
- Đang dùng thử: thanh trên cùng ghi số ngày còn lại + nút **Mua trên Microsoft Store** (mở trang app trong Store).
- Hết hạn dùng thử: chặn phát nhạc, hiện hộp mời mua. Danh sách nhạc và dự án vẫn giữ nguyên. **Không bao giờ cắt nhạc đang phát giữa chừng**: chỉ chặn lần phát kế tiếp.
- Chỉ khoá khi Store xác nhận rõ "đang dùng thử VÀ đã hết hạn". Chạy ngoài gói (bản zip test), không hỏi được Store, mất mạng… → **không khoá**.
- Bản đầy đủ HTE và bản zip không bị ảnh hưởng. Không có khoá bản quyền riêng nào khác trong bản này.
- Mã: `src/store_license.h`, `src/store_license_win.cpp`, phần "Giấy phép Microsoft Store" trong `src/audio_main_window.cpp`. Tắt hẳn: `-DHTE_STORE_LICENSE=OFF`.
- Lưu ý: tính năng dùng thử chỉ thử thật được sau khi app lên Store (hoặc dùng gói thử nghiệm "package flight" của Partner Center).

## 5. Thử gói .msix trên máy mình (trước khi nộp)

Gói chưa ký không cài bằng cách nhấp đúp được. Cách thử:
1. Windows Settings > System > For developers > bật **Developer Mode**.
2. Đổi đuôi `.msix` thành `.zip`, giải nén ra một thư mục.
3. PowerShell trong thư mục đó: `Add-AppxPackage -Register .\AppxManifest.xml`
4. Mở "Music Play Show" từ Start. Gỡ: Settings > Apps.

(Cách này không kiểm tra được dùng thử/mua — app chạy như bản đã mua hoặc không khoá.)
Có thể chạy **Windows App Certification Kit** (có trong Windows SDK) trên file .msix để bắt lỗi trước khi nộp.

## 6. Các bước nộp lên Microsoft Store

> **Bản đầy đủ, dễ copy: `docs/STORE_SUBMISSION.md`** (12/12/2026). Gồm: nộp từng mục của submission (giá 2.99 USD + dùng thử 7 ngày, Category Music, Age ratings, Packages, Store listings, lý do runFullTrust, ghi chú cho người duyệt), nội dung trang Store tiếng Anh + tiếng Việt viết lại để dễ được tìm (mô tả ngắn, mô tả, 16 tính năng, từ khoá), kế hoạch 6 ảnh chụp màn hình, logo 300×300 `resources/msix/StoreTile_300x300.png`. Gói nộp được đầu tiên: run 48996265430 (Identity đã khớp).

1. **Tạo tài khoản nhà phát triển** (anh tự làm): https://storedeveloper.microsoft.com — tài khoản cá nhân. Theo Microsoft, từ tháng 9/2025 tài khoản cá nhân không mất phí đăng ký; kiểm tra lại trên trang lúc đăng ký. Cần xác minh danh tính.
2. **Đăng ký chương trình Windows** (anh tự làm, chỉ 1 lần): Partner Center > biểu tượng bánh răng **Account settings** > **Programs** > ô **Windows & Xbox** (hoặc "Windows") > **Get started**.
   - Chọn loại tài khoản **Individual (Cá nhân)** hoặc **Company (Công ty)**.
   - **Publisher display name** hiện CÔNG KHAI trên trang Store, dưới tên app. Muốn bớt cá nhân hoá thì đặt tên trung tính (vd "Music Play Show"), không dùng tên thật.
   - Đọc và đồng ý điều khoản, thanh toán phí (nếu trang có đòi), xác minh danh tính: anh tự làm.
3. **Giữ tên app**: Partner Center **Home > Apps and games > New product > MSIX or PWA app** > gõ **Music Play Show** > **Check availability** > **Reserve product name**. Nếu tên đã có người giữ thì chọn tên khác, nhập vào biến kho `MSIX_STORE_DISPLAY_NAME` (hoặc ô `display_name` khi Run workflow).
4. **Lấy 3 mã Identity**: vào app vừa tạo > **Product management > Product identity**, chép:
   | Ô trên Partner Center | Biến kho GitHub |
   |---|---|
   | `Package/Identity/Name` | `MSIX_IDENTITY_NAME` |
   | `Package/Identity/Publisher` (dạng `CN=...`) | `MSIX_PUBLISHER` |
   | `Package/Properties/PublisherDisplayName` | `MSIX_PUBLISHER_DISPLAY_NAME` |

   Biến kho: GitHub > repo `videomix` > **Settings > Secrets and variables > Actions > tab Variables > New repository variable**. Đây là mã công khai (sẽ nằm trong gói), không phải mật khẩu.
5. **Build lại**: Actions > **Build Windows** > Run workflow, nhánh `audio-only`, **edition = store**. Log bước "Tạo gói .msix" phải hiện đúng Identity (không còn chữ `PLACEHOLDER` / cảnh báo "Identity TẠM"). Tải `MusicPlayShow-msix`.
6. **Start your submission**:
   - **Pricing and availability**: giá 3 USD (2.99), Free trial 7 days (mục 4).
   - **Properties**: Category **Music**. Privacy policy: app không thu thập dữ liệu cá nhân, không gửi gì lên mạng (chỉ hỏi Store về giấy phép); nếu Partner Center vẫn bắt URL thì cần một trang chính sách quyền riêng tư (một trang riêng cho Music Play Show, không cần tên công ty).
   - **Age ratings**: trả lời bảng câu hỏi (không bạo lực, không chat, không mua trong app) → thường ra 3+/Everyone.
   - **Packages**: kéo thả file `.msix`.
   - **Store listings**: thêm ngôn ngữ (mục 7), mỗi ngôn ngữ cần mô tả + ít nhất 1 ảnh chụp màn hình (≥ 1366×768). Chụp app ở từng ngôn ngữ bằng Tệp > Ngôn ngữ.
   - **Submission options > Restricted capabilities**: gói dùng `runFullTrust` (app Win32 đóng gói MSIX). Lý do gợi ý: *"This is a Win32 desktop application (Qt/C++) packaged as MSIX; runFullTrust is required to run the desktop executable and play audio through the user's chosen audio device."*
7. **Submit to the Store**. Duyệt thường 1–3 ngày; Store ký gói và đăng bán.
8. Lần cập nhật sau: tăng `HTE_VERSION` trong `CMakeLists.txt` (và `resources/app_store.rc`), build lại, nộp gói mới. Store yêu cầu số phiên bản gói lớn hơn lần trước.

## 7. Nội dung trang Store theo ngôn ngữ

⚠️ Máy dịch — nên nhờ người bản xứ đọc lại trước khi đăng. Ngôn ngữ khai báo trong gói: vi-VN, en-US, th-TH, zh-CN, zh-TW, id-ID, ja-JP, ko-KR, es-ES, pt-BR.

### Tiếng Việt (vi-VN)
**Tên:** Music Play Show
**Mô tả ngắn:** Phát nhạc cho sự kiện: danh sách phát, phím tắt từng bài, sóng âm và đếm ngược.
**Mô tả:**
Music Play Show là phần mềm phát nhạc cho người làm sự kiện, đám cưới, hội nghị và sân khấu. Mỗi bài là một thẻ lớn, bấm đúp là phát ngay, gán phím tắt riêng để bật đúng bài đúng lúc. Thấy rõ sóng âm, phổ tần và thời gian còn lại để không bị bất ngờ khi bài hết.
**Tính năng:**
- Nhiều danh sách phát, kéo thả file nhạc vào là xong
- Phím tắt riêng cho từng bài, Space để phát / tạm dừng
- Sóng âm, 6 kiểu phổ tần, đồng hồ đếm ngược
- Cắt điểm đầu / cuối, fade in / out, âm lượng riêng từng bài
- Chọn thiết bị âm thanh, tự chuyển khi rút / cắm lại
- Lưu dự án an toàn, tự lưu mỗi phút, khôi phục khi tắt đột ngột
- Dùng thử miễn phí 7 ngày

### English (en-US)
**Name:** Music Play Show
**Short description:** Music playback for live events: playlists, per-track hotkeys, waveform and countdown.
**Description:**
Music Play Show is a music player built for event, wedding, conference and stage operators. Every track is a big card: double-click to play, or give it its own hotkey to fire the right song at the right moment. The waveform, spectrum and countdown show exactly how much time is left, so a track never ends by surprise.
**Features:**
- Multiple playlists, just drag and drop your music files
- A hotkey for each track, Space to play / pause
- Waveform, 6 spectrum styles and a countdown clock
- Trim start / end, fade in / out, per-track volume
- Choose the audio device, with automatic switch-back when it is reconnected
- Safe project saving, autosave every minute, recovery after a crash
- 7-day free trial

### ไทย (th-TH)
**ชื่อ:** Music Play Show
**คำอธิบายสั้น:** เล่นเพลงสำหรับงานอีเวนต์: เพลย์ลิสต์ ปุ่มลัดแต่ละเพลง รูปคลื่นเสียง และนับถอยหลัง
**คำอธิบาย:**
Music Play Show คือโปรแกรมเล่นเพลงสำหรับผู้ควบคุมงานอีเวนต์ งานแต่งงาน งานประชุม และเวที แต่ละเพลงเป็นการ์ดขนาดใหญ่ ดับเบิลคลิกเพื่อเล่นทันที หรือกำหนดปุ่มลัดเฉพาะเพื่อเปิดเพลงที่ใช่ในเวลาที่ใช่ รูปคลื่นเสียง สเปกตรัม และการนับถอยหลังบอกเวลาที่เหลืออย่างชัดเจน
**คุณสมบัติ:**
- หลายเพลย์ลิสต์ ลากไฟล์เพลงมาวางได้เลย
- ปุ่มลัดสำหรับแต่ละเพลง กด Space เพื่อเล่น / หยุดชั่วคราว
- รูปคลื่นเสียง สเปกตรัม 6 แบบ และนาฬิกานับถอยหลัง
- ตัดจุดเริ่ม / จุดจบ เฟดเข้า / ออก ระดับเสียงแยกแต่ละเพลง
- เลือกอุปกรณ์เสียง สลับกลับอัตโนมัติเมื่อเสียบใหม่
- บันทึกโปรเจกต์อย่างปลอดภัย บันทึกอัตโนมัติทุกนาที กู้คืนได้เมื่อโปรแกรมปิดกะทันหัน
- ทดลองใช้ฟรี 7 วัน

### 简体中文 (zh-CN)
**名称：** Music Play Show
**简短描述：** 活动现场音乐播放：播放列表、每首曲目快捷键、波形与倒计时。
**描述：**
Music Play Show 是为活动、婚礼、会议和舞台控台人员打造的音乐播放软件。每首曲目都是一张大卡片，双击即可播放，也可为其设置专属快捷键，在正确的时刻播放正确的音乐。波形、频谱和倒计时清楚显示剩余时间，曲目结束不再措手不及。
**功能：**
- 多个播放列表，直接拖放音乐文件
- 每首曲目专属快捷键，空格键播放 / 暂停
- 波形、6 种频谱样式和倒计时时钟
- 裁剪开始 / 结束点，淡入 / 淡出，单曲音量
- 选择音频设备，重新连接后自动切回
- 安全保存项目，每分钟自动保存，意外关闭后可恢复
- 7 天免费试用

### 繁體中文 (zh-TW)
**名稱：** Music Play Show
**簡短描述：** 活動現場音樂播放：播放清單、每首曲目快速鍵、波形與倒數計時。
**描述：**
Music Play Show 是為活動、婚禮、會議和舞台控台人員打造的音樂播放軟體。每首曲目都是一張大卡片，按兩下即可播放，也可為其設定專屬快速鍵，在正確的時刻播放正確的音樂。波形、頻譜和倒數計時清楚顯示剩餘時間，曲目結束不再措手不及。
**功能：**
- 多個播放清單，直接拖放音樂檔案
- 每首曲目專屬快速鍵，空白鍵播放 / 暫停
- 波形、6 種頻譜樣式和倒數計時鐘
- 裁剪開始 / 結束點，淡入 / 淡出，單曲音量
- 選擇音訊裝置，重新連接後自動切回
- 安全儲存專案，每分鐘自動儲存，意外關閉後可復原
- 7 天免費試用

### Bahasa Indonesia (id-ID)
**Nama:** Music Play Show
**Deskripsi singkat:** Pemutar musik untuk acara: daftar putar, tombol pintas per lagu, gelombang suara, dan hitung mundur.
**Deskripsi:**
Music Play Show adalah pemutar musik untuk operator acara, pernikahan, konferensi, dan panggung. Setiap lagu tampil sebagai kartu besar: klik dua kali untuk memutar, atau beri tombol pintas sendiri agar lagu yang tepat diputar pada saat yang tepat. Gelombang suara, spektrum, dan hitung mundur menunjukkan sisa waktu dengan jelas.
**Fitur:**
- Banyak daftar putar, cukup seret dan lepas file musik
- Tombol pintas untuk setiap lagu, Space untuk putar / jeda
- Gelombang suara, 6 gaya spektrum, dan jam hitung mundur
- Potong titik awal / akhir, fade in / out, volume per lagu
- Pilih perangkat audio, otomatis kembali saat disambungkan lagi
- Penyimpanan proyek yang aman, simpan otomatis setiap menit, pemulihan setelah aplikasi tertutup mendadak
- Uji coba gratis 7 hari

### 日本語 (ja-JP)
**名前：** Music Play Show
**短い説明：** イベント向け音楽再生：プレイリスト、曲ごとのショートカット、波形、カウントダウン。
**説明：**
Music Play Show は、イベント、結婚式、会議、ステージのオペレーター向けの音楽プレーヤーです。各曲は大きなカードで表示され、ダブルクリックですぐ再生。曲ごとに専用ショートカットキーを割り当てれば、正しい曲を正しいタイミングで流せます。波形、スペクトラム、カウントダウンで残り時間がひと目でわかります。
**機能：**
- 複数のプレイリスト、音楽ファイルをドラッグ＆ドロップするだけ
- 曲ごとのショートカットキー、スペースキーで再生 / 一時停止
- 波形、6 種類のスペクトラム表示、カウントダウン時計
- 開始 / 終了位置のトリム、フェードイン / アウト、曲ごとの音量
- オーディオデバイスの選択、再接続時に自動で切り替え
- 安全なプロジェクト保存、1 分ごとの自動保存、異常終了後の復元
- 7 日間の無料体験版

### 한국어 (ko-KR)
**이름:** Music Play Show
**짧은 설명:** 행사용 음악 재생: 재생 목록, 곡별 단축키, 파형, 카운트다운.
**설명:**
Music Play Show는 행사, 결혼식, 컨퍼런스, 무대 오퍼레이터를 위한 음악 재생 프로그램입니다. 각 곡은 큰 카드로 표시되며, 두 번 클릭하면 바로 재생되고, 곡마다 단축키를 지정해 알맞은 순간에 알맞은 곡을 틀 수 있습니다. 파형, 스펙트럼, 카운트다운으로 남은 시간을 한눈에 확인합니다.
**기능:**
- 여러 재생 목록, 음악 파일을 끌어다 놓기만 하면 끝
- 곡별 단축키, 스페이스로 재생 / 일시 정지
- 파형, 6가지 스펙트럼 스타일, 카운트다운 시계
- 시작 / 끝 지점 자르기, 페이드 인 / 아웃, 곡별 볼륨
- 오디오 장치 선택, 다시 연결하면 자동 전환
- 안전한 프로젝트 저장, 1분마다 자동 저장, 비정상 종료 후 복구
- 7일 무료 체험

### Español (es-ES)
**Nombre:** Music Play Show
**Descripción breve:** Reproducción de música para eventos: listas, atajos por pista, forma de onda y cuenta atrás.
**Descripción:**
Music Play Show es un reproductor de música pensado para técnicos de eventos, bodas, conferencias y escenarios. Cada pista es una tarjeta grande: doble clic para reproducir, o asígnale su propio atajo de teclado para lanzar la canción justa en el momento justo. La forma de onda, el espectro y la cuenta atrás muestran el tiempo restante, para que ninguna pista termine por sorpresa.
**Características:**
- Varias listas de reproducción, solo arrastra y suelta tus archivos
- Un atajo por pista, Espacio para reproducir / pausar
- Forma de onda, 6 estilos de espectro y reloj de cuenta atrás
- Recorte de inicio / fin, fundido de entrada / salida, volumen por pista
- Elección del dispositivo de audio, con regreso automático al reconectarlo
- Guardado seguro del proyecto, autoguardado cada minuto, recuperación tras un cierre inesperado
- Prueba gratuita de 7 días

### Português (Brasil) (pt-BR)
**Nome:** Music Play Show
**Descrição curta:** Reprodução de música para eventos: playlists, atalhos por faixa, forma de onda e contagem regressiva.
**Descrição:**
Music Play Show é um reprodutor de música feito para operadores de eventos, casamentos, conferências e palcos. Cada faixa é um cartão grande: clique duas vezes para tocar, ou dê a ela seu próprio atalho de teclado para soltar a música certa na hora certa. A forma de onda, o espectro e a contagem regressiva mostram o tempo restante, para nenhuma faixa acabar de surpresa.
**Recursos:**
- Várias playlists, basta arrastar e soltar os arquivos de música
- Um atalho para cada faixa, Espaço para tocar / pausar
- Forma de onda, 6 estilos de espectro e relógio de contagem regressiva
- Corte de início / fim, fade in / out, volume por faixa
- Escolha do dispositivo de áudio, com retorno automático ao reconectar
- Salvamento seguro do projeto, salvamento automático a cada minuto, recuperação após fechamento inesperado
- Teste grátis de 7 dias

## 8. Giấy phép nguồn mở (cần biết khi bán)

- **Qt 6 (LGPLv3)** và **libVLC (LGPLv2.1+)** liên kết động (DLL nằm cạnh .exe) → bán app đóng được, với điều kiện: kèm thông báo giấy phép (đã có trong app và file `THIRD_PARTY_NOTICES.txt` + thư mục `licenses/` trong gói), chỉ chỗ lấy mã nguồn (đã ghi link), không cấm người dùng thay DLL.
- **Một số plugin VLC là GPL.** Chúng là file riêng, không sửa, đi kèm như bản VLC gốc. Đây là cách nhiều app dùng libVLC vẫn làm, nhưng nếu muốn chắc chắn hơn có thể bỏ bớt plugin GPL không cần cho phát nhạc (việc sau, cần thử kỹ).
- **FFmpeg**: bản Store dùng bản build **LGPL** (chạy như chương trình riêng để vẽ sóng âm).
- KISS FFT (BSD), phông Inter/Oswald (OFL), biểu tượng Lucide (ISC): chỉ cần giữ thông báo, đã kèm.

## 9. Việc còn lại cho anh

1. Tạo tài khoản Partner Center (cá nhân) và xác minh.
2. Giữ chỗ tên app, chép 3 giá trị Identity.
3. Tạo 4 biến kho GitHub với các giá trị đó, build lại (Actions → Build Windows → Run workflow, nhánh `audio-only`, edition = audio) → tải file .msix.
4. Đặt giá 3 USD (2.99) + dùng thử 7 ngày, Category Music, Age rating, chính sách quyền riêng tư nếu bị hỏi.
5. Chụp ảnh màn hình, dán nội dung trang Store (mục 7), nhờ người bản xứ xem lại bản dịch nếu được.
6. Thử bản zip `HTEAudio-Windows-test` trên máy thật trước (lưu / mở / tự lưu / đổi ngôn ngữ / phát nhạc).
7. Nộp và chờ duyệt.

Bản Mac App Store: để sau (cần tài khoản Apple Developer 99 USD/năm, sandbox, ký; mã đã sẵn tuỳ chọn `HTE_AUDIO_ONLY` + bundle id `com.haituevent.proplayer.audio`).

## 10. Server cập nhật cho bản âm thanh (bản cài .exe)

App hỏi cùng server với HTE đầy đủ (mặc định server LedChase cổng 8793, đổi bằng biến môi trường `HTE_UPDATE_SERVER`), nhưng ở **đường riêng**:

```
GET <server>/update/hte-audio/latest?platform=win
```

Server cần trả JSON giống bản đầy đủ (`/update/hte/latest`):

```json
{
  "ok": true,
  "version": "0.8.2",
  "download": "/update/hte-audio/files/HTEAudioSetup-0.8.2.exe",
  "size": 150000000,
  "notes": "Sửa lỗi ...\nThêm ..."
}
```

- `version` lớn hơn bản đang chạy thì app hiện hộp **Tải về / Để sau / Bỏ qua bản này**; "Tải về" mở trình duyệt tới `<server>` + `download`. App không tự tải hay tự cài.
- `download` là đường dẫn trên cùng server (bắt đầu bằng `/`), `size` tính bằng byte (chỉ để hiện số MB), `notes` xuống dòng bằng `\n`.
- Trả 404 hoặc `"ok": false` thì app coi như đang dùng bản mới nhất. Mất mạng lúc mở app thì im lặng.
- Trên server: thêm thư mục/route `hte-audio` song song với `hte`, đặt file `HTEAudioSetup-<phiên bản>.exe` (lấy từ artifact `HTEAudio-Windows-Setup`, đổi tên kèm số phiên bản) và cập nhật JSON mỗi lần ra bản mới. Kênh `hte` của bản đầy đủ để nguyên hoặc ngừng cập nhật tùy anh, bản âm thanh không đọc kênh đó.
- Mỗi bản mới: tăng `HTE_VERSION` trong `CMakeLists.txt`, số trong `resources/app_audio.rc` và `AppVersion` trong `installer_audio.iss`, build, rồi đưa file lên server. Bản Store nộp gói .msix mới trên Partner Center.

## 11. Điều khiển một chạm (nhánh `mc-controls`, 13/12/2026, CHƯA build)

Ý từ quảng cáo app nhạc MC đám cưới anh Tuấn gửi. Có ở cả ba bản (trang nhạc dùng chung).

**Đã có từ trước:** phím tắt từng bài, Phím cách = phát/tạm dừng, lặp một bài (Khi hết bài → Lặp), fade vào/ra từng bài, Kế tiếp, Dừng.

**Thêm mới** (hàng "Một chạm:" dưới thanh chọn thiết bị):

| Nút | Phím mặc định | Làm gì |
|---|---|---|
| MC nói | F2 | Hạ nhạc còn N % (20–70 %, mặc định 50) trong 0,3–2 s (mặc định 0,6); bấm lại nhạc lên. Giữ nguyên khi sang bài khác. |
| Fade out | F3 | Nhỏ dần trong 1–10 s (mặc định 3) rồi Dừng. Bấm lại lúc đang nhỏ dần để hủy (nhạc lên lại trong 0,4 s). |
| Điệp khúc | F4 | Đang phát: hạ nhanh 150 ms, nhảy tới `chorusMs`, lên lại 350 ms. Chưa phát: phát bài đang chọn từ điệp khúc. |
| Lặp cả list | (chưa gán) | Hết bài cuối (khi "Khi hết bài" = Kế tiếp) quay về bài đầu; Bài trước ở bài đầu thì về bài cuối. |
| Trộn bài | (chưa gán) | Bài kế chọn ngẫu nhiên, không lặp lại tới hết vòng; bài chọn sẵn có viền xanh; Bài trước đi theo lịch sử. |
| Chuyển bài | ô chọn | Đổi bài bằng tay lúc đang phát (bấm bài, phím bài, Kế tiếp/Bài trước): bài cũ nhỏ dần trong X s rồi bài mới lên dần trong clamp(X/2, 0,3–3 s). Tắt = đổi ngay như cũ. |

- Chuột phải từng nút: chỉnh mức/thời gian, **Gán phím… / Bỏ phím**. Nút **Phím điều khiển ▾** liệt kê cả Bài kế / Bài trước / Dừng (gán được phím), và "Trả phím về mặc định" (bỏ qua phím đang dùng cho bài).
- Đánh dấu điệp khúc: chuột phải nút Điệp khúc → "Đánh dấu điệp khúc tại vị trí đang phát", hoặc gõ giờ trong ⚙ của bài (ô "Điệp khúc:", nút "Lấy tại đây", "Bỏ"). Thẻ bài hiện chip `♪ m:ss`.
- Phím: dùng chung `keyName()` với phím bài (không Ctrl/Alt; không Space/Esc/Backspace/Delete/Tab/Enter). Một phím một việc: gán trùng bị từ chối; mở dự án cũ có trùng thì báo trên dòng trạng thái và phím chạy nút điều khiển.
- Lưu: QSettings nhóm `audio`: `duckPct`, `duckRampMs`, `fadeOutMs`, `loopList`, `shuffle`, `xfadeMs`, `ctlKeys/<id>` (id: mcTalk, fadeOut, chorus, next, prev, stop, loopList, shuffle). Điệp khúc lưu trong dự án (`chorusMs`).
- Mã: `AudioEngine::setDuck`, `rampUserGain` (2 hệ số nhân thêm vào gain, đường cong smoothstep theo `QElapsedTimer`, chạy trong `applyFadeVolume`); `AudioPage::runCtl`, `switchTo`, `nextIndex`, `m_pending` (StopAfterFade / Switch / ChorusSeek, có `m_pendingGen` để hủy).
- **Giới hạn**: "Chuyển bài" là nhỏ dần rồi lên dần nối tiếp, KHÔNG chồng hai bài (máy phát chỉ có một player). Muốn chồng thật cần player thứ hai, việc sau. Chưa có dấu điệp khúc trên dạng sóng.
- 59 chuỗi mới đã dịch máy ra 9 ngôn ngữ (có ghi chú cần người bản xứ xem lại).

**Thử khi build:** F2 hạ/lên mượt, không lụp bụp; F2 rồi đổi bài vẫn nhỏ; F3 nhỏ dần rồi dừng, F3 lần 2 hủy; đánh dấu điệp khúc, F4 nhảy tới; Lặp cả list + Trộn bài hết bài tự sang đúng; Chuyển bài 3 s khi bấm bài khác; gán F2 cho một bài phải bị từ chối; đóng mở app các lựa chọn còn nguyên; lưu dự án mở lại điệp khúc còn.

**Thêm 13/12 (tối, theo ý anh Tuấn):**
- Kiểu **Đồng hồ VU** không có logo chìm trong nền như các kiểu cột, nên hiện logo cạnh nút PHỔ TẦN (`m_specLogo`): bản Audio/Pro là chữ "HTE ProPlayer" **màu trắng** (`theme::C::text`, giống logo chìm cũ; anh Tuấn chọn 13/12 sau khi thử bản icon vàng + chữ vàng, đổi từ bản build sau, chưa build); bản Store chỉ chữ "Music Play Show" màu xanh ngọc. Kiểu khác thì ẩn. Khung hẹp thì logo bị cắt, không đẩy rộng cột.
- Bấm vào **đồng hồ đỏ** để đổi: thời gian còn lại hiện số âm (`-03:26`, mặc định) / thời gian đã phát (`01:41`); nhãn dưới đổi ĐẾM NGƯỢC / ĐÃ PHÁT. Lưu ở QSettings `audio/countdownElapsed`.

**Sửa 13/12 (khuya): bật Lặp cho bài (cài đặt riêng bài hoặc "Khi hết bài" = Lặp) mà không lặp.**
- Nguyên nhân: hết bài, `handleTrackEnd()` gọi `seek(in-point)` + `play()`; lúc đó VLC đã tới cuối file (đang xả bộ đệm cuối hoặc đã Ended) nên lệnh tua bị bỏ qua, bài đứng im.
- Sửa: thêm `AudioEngine::restartAt(ms)` (dừng hẳn rồi mở lại bài đang phát từ in-point). `handleTrackEnd()` dùng nó khi lặp ở cuối file. Bài có out-point sớm hơn cuối file ≥1 s thì vẫn tua như cũ (VLC còn đang phát, nối liền).
- Selftest thêm C7 (lặp phải phát lại đủ lần 2, chỗ nối ≤400 ms) và C8 (chỉ ghi lại cách lặp cũ để so). Chưa build.

**Thêm 14/12: kéo thả bài (theo ý anh Tuấn), nhánh mc-controls, chưa build.**
- Đổi thứ tự: kéo một thẻ bài trong lưới (`TrackGridWidget`) tới chỗ khác; vạch xanh (`m_dropMark`) chỉ chỗ thả, kéo gần mép trên/dưới thì lưới tự cuộn. Lưới phát `reorderRequested(from, before)`.
- Sang playlist khác: thả thẻ bài lên tên playlist ở cột trái (`PlaylistPanel`, dòng được tô xanh khi kéo qua); bài vào **cuối** playlist đó. Panel phát `trackDropped(fromId, trackId, fromIndex, toId)`.
- Cả hai đi qua `AudioPage::moveTrackTo()`: nhớ bài đang phát / đang chọn / sắp chuyển / đang chờ gán phím theo **id bài**, chuyển xong tìm lại chỉ số, nên bài đang phát vẫn phát tiếp (kể cả khi đã sang playlist khác, lúc đó "playlist đang phát" đổi theo). Bài thiếu id hoặc trùng id được cấp id mới trước khi chuyển.
- Phím tắt bài chỉ riêng trong một playlist: bài chuyển sang mà trùng phím với bài ở đó thì bỏ phím của bài vừa chuyển và báo ở thanh trạng thái.
- Dữ liệu kéo: mime `application/x-hte-audio-track` = `playlistId\ntrackId\nindex` (`TrackGridWidget::readDrag`). Kéo file từ Explorer vẫn đi lên cửa sổ chính để thêm nhạc như cũ. Khi app bị khoá (hết dùng thử bản Store) trang nhạc bị tắt nên không kéo được.
- Menu chuột phải Lên / Xuống vẫn giữ. Trợ giúp có mục "Kéo thả bài"; 4 chuỗi mới đã dịch 9 ngôn ngữ (dịch máy).
- Cần thử trên máy: kéo trong cùng hàng / sang hàng khác / tới cuối lưới, kéo bài đang phát, kéo bài đang chọn sẵn sang playlist khác, kéo khi đang chờ "Chuyển bài", thả lại đúng chỗ cũ (không đổi gì), kéo file mp3 từ Explorer (vẫn thêm nhạc).

**Gộp 14/12 (anh Tuấn đồng ý):** `mc-controls` (một chạm, logo trắng, sửa Lặp, kéo thả) và `fix-mac-open` (mở file .phatnhac bằng Finder, màn nhỏ MacBook 2015, tìm lại file dời chỗ; xem `docs/HANDOFF_FIX_MAC_OPEN.md`) đã gộp vào `audio-only`, không xung đột. Đã rà: g++ và clang biên dịch thử (không link) các file đổi cho bản Audio, Store và Pro (bản build trên Mac là Pro) không lỗi; phần mới không có code riêng cho Mac. `control_window.cpp` cần WebEngine nên không thử được ở đây. Phím F2/F3/F4 trên Mac: bàn phím Mac mặc định dùng F3/F4 cho Mission Control/Launchpad, cần giữ fn (hoặc đổi phím trong "Phím điều khiển").

