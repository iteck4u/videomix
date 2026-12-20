# HTE ProPlayer 0.8: phổ khớp tiếng (nhánh `audio-0.8`)

Nhánh `audio-0.8` tách từ `mac-fixes`. `master` và `mac-fixes` không bị đụng.

> **Chưa thử trên card âm thanh thật.** Thử Windows trước, Mac để sau. Bản Windows đã qua bài tự kiểm tra 27/27 trên máy build (VLC giải mã thật, card giả kéo mẫu theo đồng hồ thật), nhưng máy đó không có loa nên chưa ai nghe thử. Bản Mac build được nhưng chưa chạy bài tự kiểm tra. Đừng dùng cho show trước khi đi hết danh sách thử ở mục 4.

## 1. Đã đổi gì

| Commit | Nội dung |
|---|---|
| Âm thanh 1/5 | Thêm `src/audio_output.*`: đường ra loa riêng bằng QAudioSink (thread riêng, đệm 120 ms) và bộ đệm `PcmBridge` canh mẫu theo giờ VLC yêu cầu |
| Âm thanh 2/5 | `spectrum_analyzer.*`: phổ lấy đúng đoạn mẫu đang kêu (FFT 4096, tâm cửa sổ = bây giờ − Lệch phổ), cột rơi nhanh hơn |
| Âm thanh 3/5 | `audio_engine.*`: bỏ VLC thứ hai dùng để vẽ phổ. Còn một VLC chỉ giải mã; âm lượng và fade nhân trên từng mẫu (giữ đường cong cũ); tự chuyển card khi rút/cắm |
| Âm thanh 4/5 | `audio_page.*`: danh sách card mới (có "Mặc định hệ thống"), ô **Lệch phổ** (ms), lưu card theo id + tên |
| Âm thanh 5/5 | Lên **0.8.0** (một chỗ `HTE_VERSION` trong `CMakeLists.txt`, cộng `installer.iss` và `resources/app.rc`), CI chạy trên nhánh này |
| Sau đó | Vuốt 5 ms khi tua/dừng (hết 'tách'), phổ không vẽ trước đoạn chưa kêu, bài tự kiểm tra `--selftest-audio` chạy trên CI Windows, build Mac thử lại khi tạo DMG lỗi ngẫu nhiên |
| Tài liệu | `docs/AUDIO_ENGINE_RESEARCH.md` (các app khác làm thế nào, có hơn VLC không), file này |

Không đổi: video, YouTube, định dạng `.phatnhac`, chế độ xem trước.

Cách dùng mới trên trang Âm thanh:

- **Card âm thanh:** "Mặc định hệ thống (tên card)" đi theo card mặc định của máy. Chọn card cụ thể thì app nhớ card đó; rút ra thì tạm phát qua mặc định và báo một dòng, cắm lại thì tự quay về.
- **Lệch phổ:** số ms phổ được lùi lại. Card dây thường để 0. Loa Bluetooth thử 150–250 ms. Số âm nếu phổ chậm hơn tiếng.

## 0.8.1 (bản cập nhật)

Số phiên bản lên **0.8.1** (`HTE_VERSION` trong `CMakeLists.txt`, `installer.iss`, `resources/app.rc`). Thay đổi so với 0.8.0:

- Sửa app đứng ("Not Responding") khi GO cue Capture dùng NDI Webcam không có hình (xem mục 1b).
- Phần âm thanh chỉ mở card khi vào trang Âm thanh, mở card không chặn giao diện.
- Trang Nhạc: khu sóng nhạc / phổ tần / đếm ngược gọn hơn cho màn laptop nhỏ, có thanh chia kéo lên xuống giữa khu này và DANH SÁCH NHẠC, app nhớ vị trí đã kéo (QSettings `audio/topHeight`). Khi khu trên thấp hơn 215 px, đồng hồ nhỏ lại và ẩn bớt nhãn. Chữ "HTE ProPlayer" bỏ khỏi cột nút bên trái, giờ vẽ chìm (mờ 10%) ở nền khung PHỔ TẦN (`SpectrumWidget::paintEvent`).

- Tệp > Cỡ giao diện (60–125%): nhân thêm lên mức Scale của Windows, lưu ở QSettings `ui/scalePercent`, áp khi mở lại app (`QT_SCALE_FACTOR` trong `main.cpp`). Laptop 1920x1080 để Windows 150% (app chỉ còn 1280x720): chọn 67% ≈ 100%. Lần đầu mở trên màn phóng to ≥125% mà cao ≤800 px, thanh trạng thái gợi ý 1 lần (`ui/scaleHintShown`).
- Thanh âm lượng 0–150% (âm lượng tổng trang Nhạc, âm lượng riêng của bài): vạch đỏ ở 100%, kéo chuột trong ±4% quanh 100% thì dính vào 100%, bấm đúp về 100% (`src/volume_slider.*`). Thanh âm lượng trang Video chỉ tới 100% nên không đổi.
- DANH SÁCH NHẠC: một thanh kéo dùng chung, nút bên trái đổi qua lại "Cỡ thẻ ⇄" (110–220 px) và "Aa Cỡ chữ ⇄" (80–160%, chữ tên/loại file/thời lượng trong ô; chữ to thì ô cao thêm). Hướng dẫn (nút ?) đã ghi các mục mới. Cỡ thẻ và cỡ chữ được nhớ (`audio/tileWidth`, `audio/tileFontPct`). Khác với Tệp > Cỡ giao diện là phóng/thu cả app.

Muốn máy khác thấy bản cập nhật thì cần đưa số 0.8.1 và gói cài lên server kiểm tra cập nhật (`src/update_checker.cpp`), việc này anh tự làm.

## 1b. Sửa treo khi chọn nguồn NDI (bản sau, commit 80aba8a)

- Triệu chứng: GO cue Capture "NDI Webcam Video 1" thì khoảng 6 giây sau app "Not Responding".
- Nguyên nhân (đọc mã nguồn, chưa thử trên máy thật): thiết bị NDI Webcam không trả hình khi chưa chọn nguồn NDI trong app NDI Webcam. Sau 6 giây không có hình, app dừng nguồn capture ngay trên thread giao diện, và DirectShow của NDI Webcam kẹt trong lệnh dừng nên cả cửa sổ đứng. Phần video/capture này giống hệt nhánh mac-fixes, nên lỗi có từ trước 0.8, không do phần âm thanh mới.
- Đã sửa trong `src/media_engine.cpp`: dừng/nhả player capture ở thread nền rồi dùng player mới (`retirePlayerAsync()`), áp cho: hết 6 giây không có hình, `stop()`, mở cue khác khi đang giữ capture, và lúc đóng app. Callback hình đi qua `VideoSink` riêng từng player nên player cũ đang dừng không ghi vào khung của engine.
- Phần âm thanh 0.8 cũng nhẹ hơn: chỉ mở card khi vào trang Âm thanh (`AudioEngine::warmUp()`), và mở card không chờ (`requestOutput()` → `onOutputOpened()`), nên đổi/rút card không làm đứng giao diện.
- Thiết bị đã kẹt vẫn bị giữ tới khi đóng app; mở lại cùng thiết bị có thể báo lỗi "đang bị chiếm".

## 2. Đồng bộ về máy

```
git fetch origin
git switch audio-0.8
git pull
```

Muốn quay lại bản trước: `git switch mac-fixes`.

## 3. Bản build ở đâu

GitHub → iteck4u/videomix → Actions → chọn lần chạy mới nhất của nhánh `audio-0.8`:

- **Build macOS** → `HaiTuEvent-macOS-arm64` (Apple silicon), `HaiTuEvent-macOS-x86_64` (Intel)
- **Build Windows** → `HaiTuEvent-Windows-Setup`

Máy đang chạy 0.7.0 chỉ thấy bản 0.8 khi anh đưa file lên máy chủ cập nhật như mọi lần.

## 3b. Bài tự kiểm tra (chạy được trên máy anh)

```
"C:\Program Files\Hai Tu Event\hai_tu_event.exe" --selftest-audio C:\temp\kiemtra.txt
```

(đường dẫn cài có thể khác). App không mở cửa sổ, chạy khoảng 17 giây rồi ghi kết quả vào file. Dòng cuối "Tong: 0 loi" là đạt. Bài này kiểm phần giải mã, canh giờ, pause, tua, âm lượng, báo hết bài và phổ; nó **không** phát ra card thật, nên vẫn phải nghe thử theo mục 4.

Kết quả trên máy build Windows (12/12): 27/27 đạt. Phát đủ 3,0 giây, đúng 440 Hz sau khi đổi 44,1 → 48 kHz, không hở, không "tách", pause 600 ms không mất đoạn, tua nghe đúng đoạn còn lại, báo hết bài khoảng 0,1 giây sau khi đuôi bài phát xong, mở/dừng 10 lần liền không treo.

## 4. Danh sách thử trên card thật

Đánh dấu từng dòng, ghi lại card nào, máy nào.

**Cơ bản**
- [ ] Phát một bài: tiếng ra, phổ nhảy đúng nhịp (nhìn trống kick)
- [ ] Pause rồi phát tiếp: không "bụp", không mất đoạn
- [ ] Tua nhiều lần liên tục: tiếng theo kịp, không kẹt
- [ ] Hết bài: đuôi bài không bị cụt, bài sau vào đúng
- [ ] In-point / out-point, fade-in / fade-out như bản cũ
- [ ] Âm lượng chung và từng bài to/nhỏ như bản 0.7 (so cùng một bài)
- [ ] Âm lượng trên 100%: Windows to hơn như cũ, Mac giữ ở mức 100% như cũ

**Card**
- [ ] Card USB (mixer, sound card ngoài)
- [ ] Loa Bluetooth: chỉnh Lệch phổ tới khi khớp, ghi lại số ms
- [ ] Card đặt 44,1 kHz và card đặt 48 kHz
- [ ] Đổi card trong lúc đang phát (tiếng phải tiếp đúng chỗ)
- [ ] Rút card USB khi đang phát: app chuyển sang mặc định, báo một dòng, không crash
- [ ] Cắm lại: app tự quay về card đó
- [ ] Đổi card mặc định trong Windows/macOS khi đang chọn "Mặc định hệ thống"
- [ ] Mở file show cũ: card đã lưu ở 0.7 được nhận lại theo tên (trên Mac có thể phải chọn lại một lần)

**Show**
- [ ] Chạy liên tục ít nhất 2 tiếng: phổ vẫn khớp, tiếng không rè
- [ ] Video nặng + YouTube cùng lúc: tiếng không rè, CPU không tăng nhiều so với 0.7
- [ ] Cửa sổ ra màn LED mở: không bị tiếng đôi

Gặp lỗi thì ghi: bước nào, card nào, máy nào, có thông báo gì trên trang Âm thanh.

## 5. Còn giới hạn

- VLC 3 chỉ đưa mẫu 16-bit cho app, nên đường ra là 16-bit (đủ cho loa show).
- Độ trễ ra loa khoảng 120 ms cộng độ trễ của card; phổ đã được lùi bằng con số này. Bluetooth thì máy không đo được, phải dùng ô Lệch phổ.
- Không có ASIO; Windows dùng WASAPI qua Qt.

### Kiểu phổ tần (0.8.1, chưa đổi số phiên bản)
- Chữ "PHỔ TẦN ▾" là nút nổi (QToolButton#specTitleBtn, menu InstantPopup): Cột (mặc định), Cột LED (đỉnh rơi chậm), Đường cong, Gương, Vòng tròn (quanh logo), Đồng hồ VU (L/R).
- Lưu ở QSettings audio/specStyle. VU lấy mức RMS L/R SAU âm lượng từ PcmBridge::pull -> SpectrumAnalyzer::pushLevels/levels (không chạy FFT khi ở kiểu VU).
