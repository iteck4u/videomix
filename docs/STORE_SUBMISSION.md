# Music Play Show: nộp lên Microsoft Store và nội dung trang Store

Cập nhật 12/12/2026. Gói nộp: `MusicPlayShow_0.8.1.0_x64.msix` (mục **MusicPlayShow-msix** của lượt build 48996265430, nhánh `audio-only`). Identity trong gói đã khớp Partner Center: `MediaTools.MusicPlayShow`, `CN=369CC9A0-9032-4180-8FFE-74B085263081`, Media Tools. Store ID `9P5Q2F47FKZV`.

Các bước đồng ý điều khoản, đặt giá, khai báo và bấm Submit là của anh.

---

## Phần A. Nộp từng bước

Trước khi nộp, nên thử gói trên máy mình (Developer Mode, đổi `.msix` thành `.zip`, giải nén, `Add-AppxPackage -Register .\AppxManifest.xml`), xem mục 5 của `docs/HANDOFF_AUDIO_ONLY.md`.

Vào Partner Center > **Apps and games** > **Music Play Show** > **Start your submission**. Bài nộp có 6 mục, làm lần lượt:

### 1. Pricing and availability

- **Markets**: để mặc định (tất cả thị trường).
- **Visibility / Audience**: Public, cho phép tìm thấy trên Store.
- **Schedule**: phát hành ngay khi duyệt xong.
- **Base price**: bậc **2.99 USD** (Store không có bậc đúng 3.00 thì chọn 2.99). Store tự quy đổi giá theo từng nước.
- **Free trial**: **7 days**. App đã có sẵn phần dùng thử: còn bao nhiêu ngày hiện trên thanh trên cùng, hết hạn thì chặn lần phát kế tiếp và mời mua, không cắt bài đang phát.
- Sale pricing, Organizational licensing: bỏ qua.

### 2. Properties

- **Category**: **Music**. Subcategory: để trống nếu không có mục hợp.
- **Privacy policy URL**: chỉ bắt buộc khi app thu thập hoặc gửi đi thông tin cá nhân. Bản Store không có tài khoản, không có cập nhật online, không gửi dữ liệu nào (chỉ hỏi Store về giấy phép dùng thử). Nếu Partner Center vẫn đòi, cần một trang web công khai; tôi viết sẵn nội dung được khi anh cần.
- **Website / Support contact info**: không bắt buộc với app không lên Xbox. Nên có một email hỗ trợ trung tính (không dùng tên thật) để khách hỏi; cái này anh chọn.
- **Product declarations**: không tích gì đặc biệt (app không cần bút, không cần camera, không dành cho trẻ em).
- **System requirements**: tối thiểu Windows 10 bản 1809 trở lên, 64-bit (x64), có loa hoặc card âm thanh.

### 3. Age ratings (bảng câu hỏi IARC)

- Loại sản phẩm: **App** (không phải game).
- Trả lời đúng thực tế: không bạo lực, không nội dung người lớn, không chat hay chia sẻ giữa người dùng, không chia sẻ vị trí, không bán hàng trong app (mua bản đầy đủ là mua qua Store, không phải in-app), không duyệt web tự do.
- Kết quả thường là 3+ / Everyone.

### 4. Packages

- Kéo thả file `MusicPlayShow_0.8.1.0_x64.msix`. Chờ dòng gói hiện **Validated**.
- Device family: chỉ **Windows 10/11 Desktop** (gói đã khai báo Desktop).

### 5. Store listings

- Thêm ngôn ngữ. Tối thiểu cần **English (United States)**; nên thêm **Tiếng Việt**. 8 ngôn ngữ còn lại có sẵn mô tả trong mục 7 của `docs/HANDOFF_AUDIO_ONLY.md` (máy dịch, nên nhờ người bản xứ xem lại).
- Mỗi ngôn ngữ: dán nội dung ở **Phần B** dưới đây vào đúng ô.
- Bắt buộc: **Description** và ít nhất **1 ảnh chụp màn hình**. Nên có 4 đến 6 ảnh (xem **Phần C**).
- **Store logo** (ô 1:1 App tile icon, 300×300 PNG): dùng file `resources/msix/StoreTile_300x300.png` (biểu tượng Showlane, đã xuất sẵn).

### 6. Submission options

- **Restricted capabilities**: gói dùng `runFullTrust`. Lý do (dán nguyên câu): *This is a Win32 desktop application (Qt/C++) packaged as MSIX. runFullTrust is required to run the desktop executable and play audio through the audio device the user chooses.*
- **Notes for certification** (dán, giúp người duyệt thử nhanh): *No account or sign-in is needed. To test: click "Add music" to add a few audio files (MP3, WAV, FLAC…), double-click a track to play, Space to pause. The app works fully offline. A 7-day free trial is handled through the Microsoft Store license API.*
- Publishing hold: để mặc định.

### 7. Submit

Bấm **Submit to the Store**. Duyệt thường vài ngày. Lỗi hay gặp lần đầu: thiếu ảnh, mô tả có link web, hoặc lý do runFullTrust quá ngắn. Bị trả về thì gửi tôi nội dung báo lỗi để sửa.

Lần cập nhật sau phải tăng số phiên bản gói (0.8.2…), build lại edition = store, rồi tạo submission mới.

---

## Phần B. Nội dung trang Store

Nguyên tắc: chỉ ghi những gì app làm được thật. Không dán link web vào mô tả (Store hay trả về). Từ khoá quan trọng đặt ở câu đầu, vì Store tìm theo tên, mô tả ngắn và từ khoá.

### English (United States)

**Short description** (≤ 270 ký tự)

> Hotkey music player for live events. Fire any track with one key, see the waveform and countdown, and never miss a cue at weddings, conferences, gyms, theatre or stage shows. Works offline, no account needed.

**Description**

> Music Play Show is a music player made for people who run the sound at live events: weddings, parties, conferences, award nights, school shows, theatre, dance and fitness classes.
>
> Put your music into playlists, give any track its own hotkey, and play the right song at the right moment with one key press. A large waveform, a live spectrum and a countdown clock show exactly how much time is left, so a song never ends by surprise.
>
> Set each track up once and it plays the same way every time: trim the start and end, add a fade in or fade out, set its own volume, and choose what happens when it ends: play the next track, loop, or stop.
>
> Built for long shows. Long tracks stay smooth from start to finish, even an hour-long background mix. Projects save safely: autosave every minute, recovery after a crash or power cut, and a backup copy the first time you overwrite a file. Move a project to another computer and it finds your music again by file name.
>
> Pick which sound card or USB audio interface to use. If it is unplugged and plugged back in, playback goes back to it by itself.
>
> No account, no ads, no internet needed. Interface in 10 languages: English, Vietnamese, Thai, Simplified and Traditional Chinese, Indonesian, Japanese, Korean, Spanish and Portuguese (Brazil).
>
> Try it free for 7 days.

**Product features** (mỗi dòng dán vào một ô)

1. One hotkey per track, Space to play or pause
2. Multiple playlists with drag and drop
3. Large waveform and countdown clock
4. 6 spectrum styles, including an analog VU meter
5. Peak hold for the bar spectrum styles
6. Trim start and end of every track
7. Fade in and fade out, per track or per playlist
8. Per-track volume
9. End of track: next, loop or stop
10. Choose your sound card or USB audio interface
11. Smooth playback of long tracks
12. Autosave every minute and crash recovery
13. Plays MP3, WAV, FLAC, AAC, M4A, OGG, OPUS, WMA
14. Works fully offline, no account
15. 10 interface languages
16. 7-day free trial

**Keywords / search terms** (Partner Center giới hạn số từ khoá và độ dài, nhập theo giới hạn trên trang; ưu tiên theo thứ tự)

event music player · hotkey music player · wedding music · playlist player · stage audio · cue player · soundboard

**Copyright**: `© 2026 Media Tools`
**Developed by**: `Media Tools`

### Tiếng Việt

**Mô tả ngắn** (≤ 270 ký tự)

> Phần mềm phát nhạc sự kiện bằng phím tắt. Mỗi bài một phím, thấy sóng âm và đếm ngược, không lỡ nhạc ở đám cưới, hội nghị, sân khấu, lớp nhảy hay phòng tập. Chạy không cần mạng, không cần tài khoản.

**Mô tả**

> Music Play Show là phần mềm phát nhạc dành cho người lo âm thanh ở sự kiện: đám cưới, tiệc, hội nghị, lễ trao giải, văn nghệ trường học, sân khấu kịch, lớp nhảy và phòng tập.
>
> Xếp nhạc vào các danh sách phát, gán phím tắt riêng cho từng bài và bật đúng bài đúng lúc chỉ với một phím. Sóng âm lớn, phổ tần chạy theo nhạc và đồng hồ đếm ngược cho biết còn bao lâu, nên không bao giờ bị hết bài bất ngờ.
>
> Chỉnh mỗi bài một lần là lần nào cũng phát giống vậy: cắt điểm đầu và cuối, thêm fade vào hoặc fade ra, đặt âm lượng riêng, chọn hết bài thì làm gì: sang bài kế, lặp lại hay dừng.
>
> Làm cho chương trình dài. Bài dài phát mượt từ đầu tới cuối, kể cả bản nhạc nền dài cả tiếng. Dự án được lưu an toàn: tự lưu mỗi phút, khôi phục khi tắt máy hay mất điện đột ngột, giữ bản sao lưu lần đầu ghi đè. Mang dự án sang máy khác, app tự tìm lại nhạc theo tên file.
>
> Chọn card âm thanh hoặc thiết bị âm thanh USB muốn dùng. Rút ra rồi cắm lại, app tự phát lại qua thiết bị đó.
>
> Không cần tài khoản, không quảng cáo, không cần mạng. Giao diện 10 ngôn ngữ: Việt, Anh, Thái, Trung giản thể và phồn thể, Indonesia, Nhật, Hàn, Tây Ban Nha, Bồ Đào Nha (Brazil).
>
> Dùng thử miễn phí 7 ngày.

**Tính năng nổi bật** (mỗi dòng một ô)

1. Mỗi bài một phím tắt, Space để phát hoặc tạm dừng
2. Nhiều danh sách phát, kéo thả file vào là xong
3. Sóng âm lớn và đồng hồ đếm ngược
4. 6 kiểu phổ tần, có đồng hồ VU kim kiểu analog
5. Giữ đỉnh cho các kiểu phổ tần dạng cột
6. Cắt điểm đầu, điểm cuối từng bài
7. Fade vào, fade ra theo từng bài hoặc cả danh sách
8. Âm lượng riêng từng bài
9. Hết bài: sang bài kế, lặp lại hoặc dừng
10. Chọn card âm thanh hoặc thiết bị âm thanh USB
11. Bài dài phát mượt, không giật
12. Tự lưu mỗi phút, khôi phục khi tắt đột ngột
13. Phát MP3, WAV, FLAC, AAC, M4A, OGG, OPUS, WMA
14. Chạy không cần mạng, không cần tài khoản
15. Giao diện 10 ngôn ngữ
16. Dùng thử miễn phí 7 ngày

**Từ khoá tìm kiếm** (ưu tiên theo thứ tự)

phát nhạc sự kiện · phát nhạc đám cưới · phần mềm phát nhạc · phím tắt nhạc · danh sách phát · âm thanh sân khấu · nhạc sự kiện

**Copyright**: `© 2026 Media Tools`
**Developed by**: `Media Tools`

---

## Phần C. Ảnh chụp màn hình

Ảnh quyết định người ta có bấm tải hay không, nên đây là phần đáng làm kỹ nhất.

- Định dạng **PNG**, cỡ **1920×1080** (tối thiểu 1366×768), tối đa 10 ảnh. Nên có 4 đến 6 ảnh.
- Chụp cửa sổ app phóng to toàn màn hình, nền tối như mặc định.
- Dùng tên bài và tên danh sách trung tính, không lộ tên người hay đường dẫn thư mục riêng. Ví dụ danh sách: *Wedding – Ceremony*, *Wedding – Party*, *Conference*; tên bài: *Entrance*, *First Dance*, *Cake Cutting*, *Awards Walk-on*, *Background Mix*.
- Chụp bản tiếng Anh cho trang English (Tệp > Ngôn ngữ / Language > English, mở lại app), bản tiếng Việt cho trang Tiếng Việt.

Thứ tự ảnh gợi ý (ảnh 1 là ảnh hiện đầu tiên trong kết quả tìm kiếm):

1. **Màn chính đang phát**: danh sách đám cưới, một bài đang phát, sóng âm và đếm ngược rõ, phổ tần dạng cột.
2. **Phím tắt**: các thẻ bài hiện phím tắt riêng (F1, F2, 1, 2…).
3. **Chỉnh bài**: hộp chỉnh bài mở ra, thấy cắt đầu/cuối, fade, âm lượng, phím tắt, hết bài làm gì.
4. **Đồng hồ VU analog**: chọn kiểu phổ tần Đồng hồ VU, khung rộng để thấy 2 đồng hồ L/R.
5. **Nhiều danh sách phát**: thấy các danh sách cho từng phần chương trình.
6. **Chọn thiết bị âm thanh**: menu chọn card âm thanh mở ra.

Muốn ảnh nổi hơn: thêm một dòng chữ ngắn phía trên mỗi ảnh (ví dụ *One key, the right song*; *See every second left*), dùng đúng font Inter của app. Nếu anh gửi ảnh chụp, tôi làm phần chữ này được.

---

### Ảnh đã làm (12/12/2026)

Trong `docs/store_screenshots/` (1920×1080, ảnh gốc giữ nguyên cỡ, không phóng to), mỗi ảnh có bản `en_` và `vi_`:

1. `*_1_hotkeys.png`: màn chính, phím tắt từng bài, đồng hồ VU, đếm ngược.
2. `*_2_trim_fade.png`: hộp Volume & trim (cắt đầu/cuối, fade, âm lượng).
3. `*_3_spectrum_rename.png`: phổ tần dạng cột có giữ đỉnh, hộp đổi tên.
4. `*_4_cards.png`: thẻ bài hiện phím tắt, fade, cắt đoạn, lặp/dừng khi hết bài.

Thứ tự tải lên gợi ý: 1, 4, 2, 3.

Còn thiếu so với 6 ảnh gợi ý: nhiều danh sách phát (có tên theo chương trình) và menu chọn thiết bị âm thanh. Ảnh hiện dùng tên file thử (`1 (2).mp3`, `fgf`) và tên danh sách tiếng Việt trong giao diện tiếng Anh; nên chụp lại với tên bài và danh sách gọn. Dựng lại ảnh: sửa đường dẫn ảnh gốc trong `scripts/make_store_screenshots.py` rồi chạy `python3 scripts/make_store_screenshots.py <thư mục ra>` (cần Pillow).

## Phần D. Sau khi lên Store

- Đánh giá sao giúp app lên cao trong kết quả tìm kiếm. Nhờ vài người đã dùng thật vào chấm và viết nhận xét thật (không chấm hộ, không đổi quà lấy đánh giá, Store cấm).
- Store ID `9P5Q2F47FKZV`: khi app đã lên, Partner Center cho link Store và nút "Get it from Microsoft" để đặt lên Facebook, nhóm Zalo dân sự kiện.
- Mỗi lần cập nhật nên điền ô **What's new** ngắn gọn; ghi số phiên bản mới.
