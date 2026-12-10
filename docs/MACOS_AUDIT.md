# Rà soát macOS — HTE ProPlayer

Phạm vi: chỉ app chính (thư mục `app viết bằng c`), tính đến commit `7295401`. Không xét HTE-Compositor-Lab.
Tình trạng hiện tại: GitHub Actions đã build và chạy được hai bản, `macos-15` (arm64) và `macos-15-intel` (x86_64).
Đây là bước kiểm kê, chưa sửa code. Mọi `file:dòng` dưới đây lấy từ grep thật trên mã nguồn.

---

## 1. Kiểm kê phần phụ thuộc Windows

### 1.1 Windows API, DirectShow, `Q_OS_WIN`

| Vị trí | Nội dung | Trên macOS |
|---|---|---|
| `src/capture_device.cpp:5-15` | `#ifdef Q_OS_WIN`, `<windows.h>`, `<dshow.h>`, `#pragma comment(lib, strmiids/ole32/oleaut32)` | Đã bọc ifdef. Bản Mac dùng stub trả danh sách rỗng (`capture_device.cpp:152-160`) |
| `src/capture_device.cpp:31` | `CoInitializeEx` | Chỉ có trên Windows, đã bọc ifdef |
| `CMakeLists.txt:171-173` | link `strmiids ole32 oleaut32` | Nằm trong `if(WIN32)`, OK |
| `src/media_engine.cpp:313-325` | MRL `dshow://` cùng `:dshow-vdev` / `:dshow-adev` | **Chỉ có trên Windows.** Trên Mac, VLC dùng module `avcapture` (cần kiểm chứng trên máy Mac) |
| `src/waveform_analyzer.cpp:24` | `#ifdef Q_OS_WIN`, chọn `ffmpeg.exe` hay `ffmpeg` | Đã xử lý |
| `src/control_window.cpp:686, 859` | Chú thích về `GWL_HWNDPARENT` (lý do tạo màn chiếu với `parent=nullptr`) | Không ảnh hưởng, chỉ là chú thích |

**Cách gắn video vào cửa sổ:** không có chỗ nào gọi `HWND`, `winId()→HWND`, `libvlc_media_player_set_hwnd` hay `set_nsobject`. libVLC xuất hình qua callback (`libvlc_video_set_callbacks`, `media_engine.cpp:73-74`) rồi Qt tự vẽ. Vì vậy không cần chuyển sang `set_nsobject` trên Mac. Đây là điểm thuận lợi lớn nhất của app khi lên Mac.

**GStreamer:** app chính không dùng GStreamer (GStreamer chỉ có ở Lab), nên không có element riêng của Windows như `d3d11compositor`, `d3d11videosink`, `mfvideosrc` hay `ksvideosrc`.

### 1.2 libVLC

| Vị trí | Nội dung | Trên macOS |
|---|---|---|
| `CMakeLists.txt:40-64` | `libvlc.lib`, `libvlc.dll`, `vlc-cache-gen.exe` | Thuộc nhánh Windows. Nhánh Mac (`CMakeLists.txt:27-38`) lấy `libvlc.dylib` |
| `src/media_engine.cpp:46` | Thông báo lỗi nhắc tới `libvlc.dll/libvlccore.dll` | Chỉ là câu chữ, trên Mac hiển thị sai tên file |
| `src/media_engine.cpp:19-24` | Tìm thư mục plugin ở `applicationDirPath()/plugins` | Hoạt động được, vì plugin nằm ở `Contents/MacOS/plugins` |

### 1.3 Đường dẫn và hệ thống file
- Không có `C:\`, `C:/` hay đường dẫn Desktop nào ghi cứng trong app chính.
- Log và dữ liệu đi qua `QStandardPaths::AppDataLocation` (`main.cpp:22`). Trên Mac, vị trí này là `~/Library/Application Support/…`.
- Chuỗi `%TEMP%` chỉ xuất hiện trong log và chú thích của các bài test (`control_window.cpp:1934, 3921`).
- `control_window.cpp:2833` chứa đường dẫn thiết bị USB giả, dùng làm dữ liệu test.
- *Ghi chú ngoài phạm vi:* các đường dẫn `C:/Users/<user>/Desktop/compositor-lab-*.png` ghi cứng nằm ở **Lab** (`control_window.cpp:4275, 5373, …`), không nằm trong app này.

### 1.4 Font và emoji

| Font | Vị trí | Có sẵn trên Mac? |
|---|---|---|
| `Inter`, `Segoe UI` | `resources/style.qss:10` | Mac không có Segoe UI. Inter **không được nhúng vào app** (`app.qrc` không có font), nên cả Windows lẫn Mac đều rơi về font mặc định |
| `Oswald` | `style.qss:207`, `mode_select.cpp:35,58`, `go_button.cpp:89` | Không được nhúng, nên rơi về font mặc định |
| `Consolas` | `style.qss:213,284,290`, `track_grid_widget.cpp:143,158`, `help_dialog.cpp:23` | Mac không có. Phần lớn chỗ có khai báo dự phòng `monospace` (trên Mac thường ra Menlo) |

- Mã nguồn có **36 ký tự emoji/biểu tượng** (nhiều nhất ở `control_window.cpp`, `cue_list_widget.cpp` và `track_settings_dialog.cpp`, mỗi file 5 ký tự).
- Trên Mac, các ký tự này hiển thị bằng Apple Color Emoji: không bị lỗi nhưng hình dạng khác bản Windows.

### 1.5 Đóng gói
- **Windows:** `build.ps1`, `package.ps1`, `installer.iss` (Inno Setup), `windeployqt` (`CMakeLists.txt:209`), `resources/app.rc`.
- **Mac (đã có):** `scripts/build-mac.sh` làm các bước macdeployqt, ký ad-hoc, chạy thử 15 giây và tạo DMG. Workflow `.github/workflows/macos.yml` build hai kiến trúc.
- **Mac (còn thiếu):** ký bằng Developer ID, notarization và file Info.plist riêng.

---

## 2. Từng thư viện có bản macOS không

| Thư viện | Có bản macOS? | Kiến trúc | Ghi chú |
|---|---|---|---|
| **Qt 6.8.3** (Widgets, WebEngine, Multimedia) | Có | Bản cài sẵn hỗ trợ x86_64 và arm64 nên build được universal | Chạy từ macOS 12, cần Xcode 15 trở lên ([Qt 6.8 for macOS](https://doc.qt.io/qt-6.8/macos.html)). CI cài qua `install-qt-action` |
| **libVLC 3.0.21** | Có, nhưng **không có SDK riêng**: phải lấy từ VLC.app | VideoLAN phát hành bản `universal`, `arm64` và `intel64` | Script đang tải bản `-universal.dmg`, nên mỗi DMG chứa cả hai kiến trúc (thừa dung lượng). Header trong repo là **3.0.23** (lấy từ SDK Windows), lệch với bản chạy thật 3.0.21. Khác biệt nhỏ vì API 3.0.x ổn định, nhưng nên dùng cùng một phiên bản |
| **ffmpeg** (vẽ waveform) | Có | Bản martin-riedl có cả arm64 lẫn amd64 | **Rủi ro:** nguồn dự phòng trong script là evermeet.cx, vốn **chỉ có x86_64** ([ffmpeg-user 2022](https://ffmpeg.org/pipermail/ffmpeg-user/2022-May/054882.html)). Nếu CI rơi vào nhánh này khi build arm64, máy M-series sẽ chạy ffmpeg qua Rosetta. Máy chưa cài Rosetta thì waveform không vẽ được. Hiện CI chưa kiểm tra kiến trúc của file ffmpeg |
| GStreamer, NDI, NVIDIA Maxine | Không áp dụng | | App chính không dùng (chỉ có trong Lab) |

**Thư viện chỉ có x86_64:** chỉ có ffmpeg trong trường hợp CI phải dùng nguồn dự phòng evermeet. Mọi thứ còn lại đều chạy native.

---

## 3. Rủi ro riêng của macOS

### 3.1 Màn trình chiếu toàn màn hình (`output_window.cpp:17, 53`) — **cao**
- App đặt cờ `FramelessWindowHint | WindowStaysOnTopHint` rồi gọi `showFullScreen()`.
- Trên Mac, lệnh này mở **native fullscreen trong một Space riêng**, kèm hiệu ứng trượt. Khi người dùng chuyển Space hoặc bấm Cmd-Tab, cửa sổ có thể bị trượt đi mất.
- `WindowStaysOnTopHint` tương ứng với `NSFloatingWindowLevel`, nằm **dưới** thanh menu. Trên màn phụ, đưa chuột lên mép trên có thể làm thanh menu hoặc Dock hiện đè lên hình chiếu.
- **Hướng sửa:** trên Mac, không dùng native fullscreen. Thay vào đó:
  - đặt `setGeometry(screen->geometry())` rồi gọi `show()`;
  - viết một file Objective-C++ nhỏ để nâng cấp cửa sổ (window level) lên trên thanh menu;
  - đặt `NSApplicationPresentationOptions` để ẩn thanh menu và Dock khi màn chiếu nằm trên màn hình chính.

### 3.2 App Nap và chế độ ngủ — **cao**
- Khi cửa sổ điều khiển không ở phía trước, macOS có thể "ngủ đông" app (App Nap) và **làm chậm các QTimer**: timer poll 120 ms và timer fade 60 ms trong `media_engine` và `audio_engine`.
- Hệ quả: fade bị giật, app phát hiện hết bài muộn, và màn hình có thể tắt giữa buổi diễn.
- **Hướng sửa:** gọi `NSProcessInfo beginActivityWithOptions:` với `UserInitiated | LatencyCritical | IdleDisplaySleepDisabled` khi màn chiếu đang mở hoặc đang phát.
- Bản Windows hiện cũng chưa chặn ngủ (không có `SetThreadExecutionState`).

### 3.3 Live Monitor (`control_window.cpp:1043-1049`) — **trung bình**
- Đường chính là `QWidget::grab()`: app tự vẽ trong tiến trình của mình nên **không cần quyền Screen Recording**.
- Đường dự phòng `QScreen::grabWindow()` thì **cần quyền Screen Recording**. Nếu chưa được cấp quyền, hàm thường trả về ảnh nền desktop hoặc ảnh đen ([QTBUG-112680](https://bugreports-test.qt.io/browse/QTBUG-112680), [forum Qt](https://forum.qt.io/post/716937)). Cấp quyền xong phải khởi động lại app.
- Cần thử trên Mac xem `grab()` có chụp được YouTube trong QWebEngineView không, vì WebEngine trên Mac vẽ bằng GPU và có thể trả về ảnh đen. Nếu trả về ảnh đen, nên **tắt hẳn đường dự phòng trên Mac** thay vì để macOS bật hộp thoại xin quyền.

### 3.4 Capture (card thu hình) — **thiếu tính năng**
- Trên Mac, danh sách thiết bị luôn rỗng (stub) và MRL `dshow://` không chạy.
- **Nếu muốn làm:**
  - lấy danh sách thiết bị bằng `QMediaDevices::videoInputs()` / `audioInputs()` (Qt Multimedia đã được link sẵn);
  - mở thiết bị qua module `avcapture` của VLC;
  - **bắt buộc** thêm `NSCameraUsageDescription` và `NSMicrophoneUsageDescription` vào Info.plist. Thiếu hai khoá này, macOS sẽ tắt app ngay lúc truy cập camera.

### 3.5 Ký code và notarization — **cao nếu phát hành cho máy khác**
- Hiện app chỉ được ký **ad-hoc**. DMG tải qua mạng sẽ bị Gatekeeper chặn với thông báo kiểu "bị hỏng". Cách vượt tạm là chạy `xattr -cr`.
- **Muốn chạy trên máy khác mà không bị chặn**, cần:
  1. tài khoản Apple Developer;
  2. ký bằng chứng chỉ Developer ID với `--options runtime` (hardened runtime), kèm entitlements mà Qt WebEngine yêu cầu (kiểm tra theo tài liệu deploy của Qt WebEngine);
  3. gửi notarize bằng `notarytool`;
  4. đóng dấu bằng `stapler staple`.
- Có thể đưa toàn bộ các bước này vào CI, lưu chứng chỉ trong GitHub Secrets.

### 3.6 Kích thước bundle
- Riêng QtWebEngineCore.framework đã nặng hàng trăm MB. Thêm libVLC universal (cả hai kiến trúc) cho mỗi bản build.
- **Hướng giảm:**
  - mỗi kiến trúc tải đúng DMG VLC của nó (`arm64` / `intel64`) thay vì bản universal;
  - hoặc gộp thành **một DMG universal duy nhất** (dùng `lipo` gộp file thực thi chính và ffmpeg; Qt và VLC vốn đã universal).
- Không nên dùng `lipo -thin` để cắt plugin VLC sau khi tải: làm vậy sẽ làm hỏng cache `plugins.dat`, khiến VLC phải quét lại plugin và mở chậm.

### 3.7 Retina / HiDPI
- Toàn bộ mã nguồn **không có dòng nào dùng `devicePixelRatio`**.
- Các widget tự vẽ bằng QPainter trực tiếp lên widget (waveform, phổ tần, seek bar) được Qt tự scale nên vẫn nét.
- Ảnh QPixmap/QImage được cache sẵn rồi vẽ phóng to (thumbnail, khung Live Monitor) có thể **bị mờ trên Retina**. Cần xem tận mắt trên Mac.
- `QWidget::grab()` trên Retina trả về pixmap có DPR = 2, nên cần kiểm tra `setLiveFrame()` có scale đúng không.
- *(Bản yêu cầu gốc bị cắt ngang ở mục này. Nếu còn ý nào khác về HiDPI, cần bổ sung.)*

### 3.8 Phím tắt — **ổn**
- `QKeySequence::New/Open/Save/SaveAs` (`control_window.cpp:899-902`) tự đổi sang Cmd trên Mac.
- `Qt::ControlModifier` (`control_window.cpp:3579`) mặc định được Qt hiểu là phím Cmd trên Mac.
- `audio_page.cpp:64` bỏ qua tổ hợp có Ctrl/Alt/Meta. Trên Mac, Meta chính là phím Control vật lý, nên hành vi vẫn hợp lý.

### 3.9 Chọn thiết bị âm thanh ra
- `MediaEngine::outputDevices()` dùng module aout hiện hành. Trên Mac, module đó là `auhal`, không phải `mmdevice`.
- API vẫn chạy, nhưng cần thử xem danh sách thiết bị (loa ngoài, card USB, AirPlay) có hiện đúng không.

---

## 4. Đã sửa (đợt 1)

| Mục | Sửa ở đâu |
|---|---|
| 3.1 Màn chiếu trên Mac | `src/output_window.cpp` (`showOnScreen`): trên Mac không còn gọi `showFullScreen()` mà gọi `platform::configureOutputWindow()` (`src/platform_mac.mm`): đặt level `NSMainMenuWindowLevel+1`, cửa sổ đứng yên trên mọi Space, không bị Cmd-Tab kéo đi, phủ trọn màn hình. Bản Windows giữ nguyên `showFullScreen()` |
| 3.2 App Nap và chế độ ngủ | `platform::disableAppNap()` gọi một lần trong `main.cpp`. `platform::setPresentationActive()` chặn màn hình và máy ngủ trong lúc màn chiếu mở (Mac dùng `NSProcessInfo`, Windows dùng `SetThreadExecutionState`) |
| 3.3 Live Monitor | `control_window.cpp`: trên Mac bỏ đường dự phòng `grabWindow()`, để không bật hộp thoại xin quyền Screen Recording |
| Mục 2: ffmpeg sai kiến trúc | `scripts/build-mac.sh`: chỉ dùng nguồn evermeet cho bản x86_64. Nếu ffmpeg trong cache sai kiến trúc thì tải lại. Nếu bản tải về vẫn không có `$ARCH` thì **CI báo lỗi và dừng** |
| 1.4 Font | Nhúng Inter (400/600/700/800/900) và Oswald 700 (giấy phép OFL, có kèm file license) vào `resources/fonts/`, nạp trong `main.cpp`. Thêm `Menlo` vào các chỗ đang dùng Consolas |
| 1.2 Thông báo lỗi | `media_engine.cpp:46` không còn nhắc tới `.dll` |

Chưa làm: ký Developer ID và notarization (cần tài khoản Apple), Capture trên Mac, gộp DMG universal, dùng header và thư viện VLC cùng phiên bản.

## 5. Thứ tự ưu tiên đề xuất

| Ưu tiên | Việc | Lý do |
|---|---|---|
| **P1** | Sửa cách mở màn chiếu trên Mac (3.1) | Rủi ro trực tiếp khi đang diễn |
| **P1** | Chặn App Nap và chế độ ngủ (3.2) | Fade và chuyển bài bị trễ khi app chạy nền |
| **P1** | CI kiểm tra `lipo -info` của ffmpeg và **báo lỗi** nếu sai kiến trúc (mục 2) | Tránh vô tình phát hành bản phải chạy qua Rosetta |
| **P1** | Nhúng font Inter và Oswald (giấy phép OFL) qua `QFontDatabase::addApplicationFont`, thêm `Menlo` vào chỗ đang dùng Consolas | Giao diện giống nhau trên cả hai hệ điều hành (Windows cũng được lợi) |
| P2 | Ký Developer ID và notarization trong CI (3.5) | Cần thiết nếu phân phối cho người khác |
| P2 | Thử Live Monitor và Retina trên máy Mac thật (3.3, 3.7) | Cần kiểm chứng tận mắt, không suy đoán được |
| P3 | Capture trên Mac (3.4) | Là tính năng mới, phải thêm khoá vào Info.plist |
| P3 | Gộp một DMG universal, giảm dung lượng (3.6); dùng header và thư viện VLC cùng phiên bản (mục 2) | Tối ưu thêm |

Cần thử trên máy Mac thật mới kết luận được: Live Monitor với YouTube, độ nét Retina, `avcapture`, danh sách thiết bị âm thanh qua `auhal`, và cách màn chiếu hoạt động khi bật tuỳ chọn "Displays have separate Spaces".
