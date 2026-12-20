# HTE ProPlayer — Hướng dẫn sửa cho Claude Code

File này dành cho Claude Code. Mọi chỗ cần sửa đã được viết sẵn thành cặp **Tìm / Thay bằng**, lấy đúng từ mã nguồn bạn gửi ngày 11/12/2026. Claude Code chỉ cần áp, không cần đọc lại cả dự án.

Kèm theo: `HTE_fixes.patch`, là toàn bộ 18 mục dưới đây gộp thành một bản diff (đường dẫn `src/...`, `CMakeLists.txt`, `cmake/Info.plist.in`).

> **Chưa build, chưa chạy thử.** Mình chỉ áp thử lên bản sao mã nguồn và kiểm `git apply --check` (sạch), không có Qt/libVLC để biên dịch. Hãy build và thử trên máy thật trước khi dùng cho show.

## Cách dùng (chọn một)

**Cách 1 — áp patch (nhanh, ít token nhất).** Ở thư mục gốc dự án (chỗ có `CMakeLists.txt` và `src/`):

```
git apply --check HTE_fixes.patch
git apply HTE_fixes.patch
```

Nếu báo lỗi do xuống dòng (file gốc dùng CRLF), thử `git apply --ignore-whitespace HTE_fixes.patch`. Nếu vẫn lỗi vì code đã đổi so với bản đã gửi, dùng Cách 2.

**Cách 2 — đưa file này cho Claude Code.** Gợi ý câu lệnh:

```
Làm theo FIX_HANDOFF_HTE_ProPlayer.md. Áp lần lượt từ mục 1 tới 18, đúng các cặp Tìm/Thay bằng. Không khám phá lại codebase. Mục nào không tìm thấy đoạn Tìm thì bỏ qua và ghi lại. Build ở các mốc ghi trong file và sửa lỗi biên dịch nếu có. Cuối cùng báo mục nào đã áp, mục nào bỏ qua.
```

## Quy tắc cho Claude Code

1. **Áp đúng thứ tự 1 → 18.** Vài đoạn Tìm dựa vào dòng mà mục trước vừa thêm: mục 17 dựa vào mục 6, mục 10 và 18 dùng hàm của mục 13 và 10, mục 14–15 bám vào dòng mục 13–14 thêm vào `audio_page.h/.cpp`.
2. **Không khám phá lại codebase.** Mỗi đoạn Tìm là văn bản có sẵn, xuất hiện **đúng một lần** trong file (lúc áp theo thứ tự). Dùng Edit với `old_string` = khối Tìm, `new_string` = khối Thay bằng.
3. **Xuống dòng:** các file nguồn dùng CRLF; khối trong file này viết LF. So khớp nội dung, bỏ qua khác biệt `\r`, và giữ nguyên kiểu xuống dòng của file khi ghi.
4. **Không tìm thấy đoạn Tìm → bỏ qua mục con đó**, ghi lại tên mục, làm tiếp. Không tự đoán chỗ khác để sửa.
5. **Build ở các mốc:** sau mục 9, sau mục 13, sau mục 17, sau mục 18. (Mục 10 dùng `AudioPage::isLive()` của mục 13, nên build giữa 10 và 13 sẽ lỗi; đó là bình thường.)
6. Chỉ sửa lỗi biên dịch phát sinh trực tiếp từ các thay đổi này. Không refactor thêm.

## Thử nhanh sau khi build

- **Video:** bấm GO liên tục khi đang crossfade (mục 1); cue không loop chạy hết đúng tới khung cuối (5); cue có in-point không chớp khung đầu (6); đổi Chế độ khi đang live, LED không chạy lại từ đầu (8); mở màn 2 giữa chừng, LED vào đúng vị trí (9).
- **Màn 2:** mở màn 2 xong bấm Space/phím tắt vẫn ăn, Esc trơn không tắt LED, Shift+Esc mới tắt (3); không còn vọng tiếng (2).
- **YouTube:** bấm phát, LED đen tới khi video toàn màn hình, không chớp trắng/lộ giao diện; bật Blackout rồi phát video YouTube mới, LED vẫn đen (4).
- **Âm thanh:** đang phát playlist A, bấm sang xem playlist B, bài A hết vẫn chuyển đúng bài kế của A (13); thêm 50 bài không đơ (15); bài có fade-in không bụp (7).
- **Khác:** đóng/mở lại app, các cài đặt còn nguyên (14); Xoá toàn bộ/Dự án mới/Mở dự án/Thoát khi đang chiếu đều hỏi lại (10); macOS bấm đúp `.phatnhac` mở được (18).

---

## Mục 1 — Crossfade: lambda cũ còn treo, bấm GO giữa lúc fade làm đen/đứng hình

**Vì sao:** m_xfade->stop() không phát finished nên kết nối SingleShot của lần fade trước vẫn còn; lần fade sau xong sẽ chạy CẢ lambda cũ (stop nhầm engine đang live, setSources sai). Giữ handle và ngắt nó trước mỗi lần dùng lại m_xfade.

### 1a. `src/video_stage.h`

Tìm:

```cpp
    QPropertyAnimation *m_xfade = nullptr;
```

Thay bằng:

```cpp
    QPropertyAnimation *m_xfade = nullptr;
    QMetaObject::Connection m_xfadeConn; // lambda 'finished' của lần fade hiện tại (ngắt khi fade bị cắt)
```

### 1b. `src/video_stage.cpp`

Tìm:

```cpp
    m_xfade->stop();
    m_livePaused = false;
    m_cueEndSignalled = false; // cue mới -> cho phép phát cueEnded lại
```

Thay bằng:

```cpp
    m_xfade->stop();
    QObject::disconnect(m_xfadeConn); // stop() KHÔNG phát finished -> lambda cũ còn nối, phải ngắt tay
    m_livePaused = false;
    m_cueEndSignalled = false; // cue mới -> cho phép phát cueEnded lại
```

### 1c. `src/video_stage.cpp`

Tìm:

```cpp
        m_xfade->setEndValue(1.0);
        connect(
            m_xfade, &QPropertyAnimation::finished, this,
```

Thay bằng:

```cpp
        m_xfade->setEndValue(1.0);
        m_xfadeConn = connect(
            m_xfade, &QPropertyAnimation::finished, this,
```

### 1d. `src/video_stage.cpp`

Tìm:

```cpp
void VideoStage::stopStage()
{
    m_xfade->stop();
```

Thay bằng:

```cpp
void VideoStage::stopStage()
{
    m_xfade->stop();
    QObject::disconnect(m_xfadeConn);
```

---

## Mục 2 — Mở màn 2 thì tiếng video phát hai lần trên cùng một card

**Vì sao:** Preview và màn 2 cùng ra một card (m_audioDevId gán cho cả hai) nhưng giải mã riêng, lệch vài chục ms -> vọng/rè. Tắt tiếng preview khi màn 2 đang mở, giống trang YouTube đã làm.

### 2a. `src/control_window.cpp`

Tìm:

```cpp
    // Giữ tiếng ở khung xem trước LUÔN — người dùng muốn nghe được ở máy điều khiển
    // (màn 2 thường phát ra Card âm thanh riêng nên không bị vọng tiếng).
    m_preview->setMuted(false);
```

Thay bằng:

```cpp
    // Màn 2 mở -> tiếng do màn 2 phát; preview cùng card sẽ thành 2 luồng lệch nhau
    // (vọng). Chỉ cho preview có tiếng khi màn 2 đang tắt.
    m_preview->setMuted(m_outputOpen);
```

**Lưu ý:** Nếu sau này muốn nghe thử ở máy điều khiển: thêm ô chọn card riêng cho preview (tai nghe), và chỉ bật tiếng preview khi card đó khác card màn 2.

---

## Mục 3 — Màn 2 giành focus: lỡ Esc là tắt LED, phím tắt chết khi chiếu YouTube

**Vì sao:** Cửa sổ màn 2 được activateWindow() nên nhận bàn phím; Esc trơn đóng màn 2, và webview YouTube giữ focus làm hotkey toàn cục bị coi là 'đang gõ'. Không cho màn 2 nhận focus; đóng màn 2 bằng Shift+Esc.

### 3a. `src/output_window.cpp`

Tìm:

```cpp
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
```

Thay bằng:

```cpp
    // Màn chiếu KHÔNG BAO GIỜ nhận focus bàn phím: phím tắt luôn về cửa sổ điều khiển.
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
```

### 3b. `src/output_window.cpp`

Tìm:

```cpp
    raise();
    activateWindow();
    platform::setPresentationActive(true);
```

Thay bằng:

```cpp
    raise(); // KHÔNG activateWindow(): giữ focus ở cửa sổ điều khiển
    platform::setPresentationActive(true);
```

### 3c. `src/output_window.cpp`

Tìm:

```cpp
    if (e->key() == Qt::Key_Escape) {
        closeOutput();
```

Thay bằng:

```cpp
    // Esc trơn KHÔNG đóng màn chiếu nữa (lỡ tay là tắt LED giữa show) -> Shift+Esc.
    if (e->key() == Qt::Key_Escape && (e->modifiers() & Qt::ShiftModifier)) {
        closeOutput();
```

### 3d. `src/control_window.cpp`

Tìm:

```cpp
        if (ke->modifiers() & Qt::ControlModifier)
            return QMainWindow::eventFilter(obj, ev);
```

Thay bằng:

```cpp
        if (ke->modifiers() & Qt::ControlModifier)
            return QMainWindow::eventFilter(obj, ev);

        // Shift+Esc: tắt màn 2 (màn 2 không nhận focus nên phím luôn tới đây).
        if (ke->key() == Qt::Key_Escape && (ke->modifiers() & Qt::ShiftModifier) && m_outputOpen
            && m_listeningKey < 0) {
            toggleOutput();
            return true;
        }
```

**Lưu ý:** Thử trên macOS: platform::configureOutputWindow (platform_mac.mm, chưa xem được) có thể tự makeKeyWindow; nếu màn 2 vẫn giành focus thì bỏ đoạn đó hoặc dùng orderFront thay vì makeKeyAndOrderFront.

---

## Mục 4 — YouTube trên LED: chớp trắng, lộ giao diện web, blackout lọt hình lúc trang đang tải

**Vì sao:** Page mặc định nền trắng; trang watch hiện giao diện youtube.com vài giây trước khi JS ép toàn màn hình; cờ blackout trong DOM mất khi trang mới nạp. Nền page đen + một lớp che đen nằm trên webview cho tới khi ép toàn màn hình xong, và luôn che khi Blackout đang bật.

### 4a. `src/youtube_panel.cpp`

Tìm:

```cpp
    auto *page = new QWebEnginePage(m_profile, m_view);
    m_view->setPage(page);
```

Thay bằng:

```cpp
    auto *page = new QWebEnginePage(m_profile, m_view);
    page->setBackgroundColor(Qt::black); // mặc định trắng -> chớp trắng trên LED lúc nạp trang
    m_view->setPage(page);
```

### 4b. `src/youtube_panel.h`

Tìm:

```cpp
    void fellBackToWatchPage();
```

Thay bằng:

```cpp
    void fellBackToWatchPage();
    void fullscreenFitDone(); // trang watch đã ép toàn màn hình xong (hoặc hết lượt thử)
```

### 4c. `src/youtube_panel.cpp`

Tìm:

```cpp
        m_view->page()->runJavaScript(fullscreenFitJs(), [this](const QVariant &done) {
            if (done.toBool())
                m_fsRetry->stop();
        });
        if (++tries > 15)
            m_fsRetry->stop();
```

Thay bằng:

```cpp
        m_view->page()->runJavaScript(fullscreenFitJs(), [this](const QVariant &done) {
            if (done.toBool() && m_fsRetry->isActive()) {
                m_fsRetry->stop();
                emit fullscreenFitDone();
            }
        });
        if (++tries > 15) {
            m_fsRetry->stop();
            emit fullscreenFitDone(); // hết lượt: vẫn mở lớp che, không giữ đen mãi
        }
```

### 4d. `src/output_window.h`

Tìm:

```cpp
    void setLiveSource(LiveSource next);
```

Thay bằng:

```cpp
    void setLiveSource(LiveSource next);
    void updateYtCover(); // che đen YouTube khi chưa ép toàn màn hình xong hoặc đang Blackout
```

### 4e. `src/output_window.h`

Tìm:

```cpp
    LiveSource m_liveSource = LiveSource::None;
};
```

Thay bằng:

```cpp
    LiveSource m_liveSource = LiveSource::None;
    QWidget *m_ytCover = nullptr;
    bool m_ytReady = false;
    bool m_blackout = false;
    int m_ytGen = 0;
};
```

### 4f. `src/output_window.cpp`

Tìm:

```cpp
#include <QVBoxLayout>
#include <QWindow>
```

Thay bằng:

```cpp
#include <QGridLayout>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
```

### 4g. `src/output_window.cpp`

Tìm:

```cpp
    m_stack->addWidget(m_yt);
    lay->addWidget(m_stack);
```

Thay bằng:

```cpp
    m_stack->addWidget(m_yt);
    // Lớp che đen nằm CHỒNG lên m_stack (cùng ô lưới, tạo sau nên ở trên).
    m_ytCover = new QWidget(this);
    m_ytCover->setAttribute(Qt::WA_StyledBackground);
    m_ytCover->setStyleSheet(QStringLiteral("background-color: black;"));
    m_ytCover->setAutoFillBackground(true);
    m_ytCover->setPalette(pal);
    m_ytCover->hide();
    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->addWidget(m_stack, 0, 0);
    grid->addWidget(m_ytCover, 0, 0);
    lay->addLayout(grid);
```

### 4h. `src/output_window.cpp`

Tìm:

```cpp
    connect(m_yt, &YoutubePanel::ended, this, &OutputWindow::youtubeEnded);
}
```

Thay bằng:

```cpp
    connect(m_yt, &YoutubePanel::ended, this, &OutputWindow::youtubeEnded);
    connect(m_yt, &YoutubePanel::fullscreenFitDone, this, [this]() {
        m_ytReady = true;
        updateYtCover();
    });
}
```

### 4i. `src/output_window.cpp`

Tìm:

```cpp
    }
    m_liveSource = next;
}
```

Thay bằng:

```cpp
    }
    m_liveSource = next;
    updateYtCover();
}
```

### 4j. `src/output_window.cpp`

Tìm:

```cpp
void OutputWindow::setBlackout(bool on)
{
    m_stage->setBlackout(on); // video thường / capture (QPainter)
    m_yt->setBlackout(on);    // YouTube (tiêm <div> đen vào DOM trang)
}
```

Thay bằng:

```cpp
void OutputWindow::setBlackout(bool on)
{
    m_blackout = on;
    m_stage->setBlackout(on); // video thường / capture (QPainter)
    m_yt->setBlackout(on);    // YouTube (tiêm <div> đen vào DOM trang)
    updateYtCover();          // che cả lúc trang đang nạp (cờ trong DOM bị mất khi nạp trang mới)
}

void OutputWindow::updateYtCover()
{
    const bool cover = m_liveSource == LiveSource::YouTube && (!m_ytReady || m_blackout);
    m_ytCover->setVisible(cover);
    if (cover)
        m_ytCover->raise();
}
```

### 4k. `src/output_window.cpp`

Tìm:

```cpp
    setLiveSource(LiveSource::YouTube); // dừng sạch video thường (nếu đang chạy)
    m_stack->setCurrentWidget(m_yt);
    m_yt->loadDirectFullscreen(videoId, startSeconds);
```

Thay bằng:

```cpp
    setLiveSource(LiveSource::YouTube); // dừng sạch video thường (nếu đang chạy)
    m_ytReady = false; // che đen tới khi trang ép toàn màn hình xong
    const int gen = ++m_ytGen;
    m_stack->setCurrentWidget(m_yt);
    updateYtCover();
    m_yt->loadDirectFullscreen(videoId, startSeconds);
    // Lưới an toàn: trang lỗi/không bao giờ báo xong -> sau 12s vẫn bỏ lớp che.
    QTimer::singleShot(12000, this, [this, gen]() {
        if (gen == m_ytGen && !m_ytReady) {
            m_ytReady = true;
            updateYtCover();
        }
    });
```

**Lưu ý:** Lớp che là QWidget nằm chồng lên QWebEngineView. Với Qt 6 thì widget chồng lên webview hiển thị đúng, nhưng cần thử trên máy thật (Windows và macOS). Lúc mới bấm phát YouTube, LED sẽ đen tối đa khoảng 9 giây (15 lần thử × 600ms) cho tới khi ép toàn màn hình xong.

---

## Mục 5 — Video không loop bị cắt sớm ~0,4s; loop có out-point bị giật

**Vì sao:** Biên 400ms chỉ cần cho LẶP-cả-file (để seek thắng cuộc đua với Ended). Không lặp + chạy hết file thì để endReached báo; có out-point thì cắt đúng out-point; lặp có out-point thì seek ngay khi tới out-point.

### 5a. `src/video_stage.cpp`

Tìm:

```cpp
    const qint64 outAt = m_liveCue.outPointMs >= 0 ? m_liveCue.outPointMs : len;
    if (outAt > 0 && t >= outAt - 400) {
        if (m_liveCue.loop) {
            liveEngine()->seek(m_liveCue.inPointMs > 0 ? m_liveCue.inPointMs : 0);
        } else {
            signalCueEnded();
            return;
        }
    }
```

Thay bằng:

```cpp
    const bool hasOut = m_liveCue.outPointMs >= 0;
    const qint64 outAt = hasOut ? m_liveCue.outPointMs : len;
    if (outAt > 0) {
        if (m_liveCue.loop) {
            // Biên 400ms chỉ cần khi lặp tới HẾT FILE (đua với Ended). Có out-point giữa
            // file thì không có Ended để đua -> seek đúng lúc tới out-point.
            const qint64 margin = hasOut ? 0 : 400;
            if (t >= outAt - margin)
                liveEngine()->seek(m_liveCue.inPointMs > 0 ? m_liveCue.inPointMs : 0);
        } else if (hasOut && t >= outAt) {
            signalCueEnded();
            return;
        }
        // Không lặp + chạy hết file: KHÔNG cắt sớm, để endReached tự báo hết.
    }
```

**Lưu ý:** Lặp-cả-file vẫn giữ biên 400ms như code cũ (đã đo thật ở clip 5s). Nếu muốn hết giật hẳn khi lặp cả file, cách sạch hơn là thêm option ':input-repeat=65535' lúc mở media cho cue loop.

---

## Mục 6 — In-point áp trễ, LED chớp vài khung đầu file

**Vì sao:** set_time chỉ chạy ở poll 120ms sau khi đã phát -> vài khung đầu file lọt ra LED. Cho libVLC bắt đầu thẳng ở in-point bằng option :start-time.

### 6a. `src/media_engine.cpp`

Tìm:

```cpp
    libvlc_media_add_option(media, ":image-duration=-1");
    if (m_audioOnly)
```

Thay bằng:

```cpp
    libvlc_media_add_option(media, ":image-duration=-1");
    // Bắt đầu THẲNG ở in-point (không phát vài khung đầu rồi mới nhảy).
    if (startMs > 0)
        libvlc_media_add_option(
            media, QStringLiteral(":start-time=%1").arg(startMs / 1000.0, 0, 'f', 3).toUtf8().constData());
    if (m_audioOnly)
```

### 6b. `src/media_engine.cpp`

Tìm:

```cpp
    m_volReapplied = false;
    m_pendingStartMs = startMs;
```

Thay bằng:

```cpp
    m_volReapplied = false;
    m_pendingStartMs = -1; // đã dùng :start-time ở trên
```

**Lưu ý:** Nếu gặp định dạng nào :start-time không chính xác, đổi dòng m_pendingStartMs về như cũ (= startMs) để poll seek bù thêm một lần.

---

## Mục 7 — Bài nhạc có fade-in có thể bụp to lúc bắt đầu

**Vì sao:** open() đặt âm lượng = master trước khi fade timer kịp hạ, và khi time()<in-point thì mult=1. Mở ở 0 nếu bài có fade-in, và coi trước in-point là 0.

### 7a. `src/audio_engine.cpp`

Tìm:

```cpp
    m_main->setVolume(m_master);
    m_main->open(track.filePath, startMs);
```

Thay bằng:

```cpp
    // Bài có fade-in: mở ở 0, fade timer sẽ kéo lên (tránh 'bụp' to khung đầu).
    m_main->setVolume(m_track.fadeInMs > 0 ? 0 : m_master);
    m_main->open(track.filePath, startMs);
```

### 7b. `src/audio_engine.cpp`

Tìm:

```cpp
    if (m_track.fadeInMs > 0 && elapsed >= 0 && elapsed < m_track.fadeInMs)
```

Thay bằng:

```cpp
    if (m_track.fadeInMs > 0 && elapsed < 0)
        mult = 0.0; // chưa tới in-point (libVLC chưa seek xong) -> im
    else if (m_track.fadeInMs > 0 && elapsed >= 0 && elapsed < m_track.fadeInMs)
```

---

## Mục 8 — Đổi Chế độ (fit) khi đang live làm cue trên LED chạy lại từ đầu

**Vì sao:** Preview dùng applyLiveGeometry nhưng màn 2 gọi playCue -> mở lại file từ đầu giữa show.

### 8a. `src/control_window.cpp`

Tìm:

```cpp
            m_preview->applyLiveGeometry(c);
            if (m_outputOpen)
                m_output->playCue(c, 0);
```

Thay bằng:

```cpp
            m_preview->applyLiveGeometry(c);
            if (m_outputOpen)
                m_output->applyLiveGeometry(c);
```

---

## Mục 9 — Mở màn 2 giữa lúc phát: LED hiện từ đầu rồi mới nhảy, lệch với preview

**Vì sao:** Màn 2 mở file từ đầu rồi 250ms sau mới seek tới vị trí đọc từ 450ms trước. Cho playCue nhận vị trí bắt đầu, đọc vị trí preview đúng lúc phát.

### 9a. `src/video_stage.h`

Tìm:

```cpp
    void playCue(const Cue &cue, double xfadeSec);
```

Thay bằng:

```cpp
    // startMs >= 0: bắt đầu ở vị trí này (mở màn 2 giữa chừng); -1 = theo in-point của cue.
    void playCue(const Cue &cue, double xfadeSec, qint64 startMs = -1);
```

### 9b. `src/video_stage.cpp`

Tìm:

```cpp
void VideoStage::playCue(const Cue &cue, double xfadeSec)
```

Thay bằng:

```cpp
void VideoStage::playCue(const Cue &cue, double xfadeSec, qint64 startMs)
```

### 9c. `src/video_stage.cpp`

Tìm:

```cpp
        incoming->open(cue.filePath, cue.inPointMs > 0 ? cue.inPointMs : -1);
```

Thay bằng:

```cpp
        incoming->open(cue.filePath, startMs >= 0 ? startMs : (cue.inPointMs > 0 ? cue.inPointMs : -1));
```

### 9d. `src/output_window.h`

Tìm:

```cpp
    void playCue(const Cue &cue, double xfadeSec);
```

Thay bằng:

```cpp
    void playCue(const Cue &cue, double xfadeSec, qint64 startMs = -1);
```

### 9e. `src/output_window.cpp`

Tìm:

```cpp
void OutputWindow::playCue(const Cue &cue, double xfadeSec)
```

Thay bằng:

```cpp
void OutputWindow::playCue(const Cue &cue, double xfadeSec, qint64 startMs)
```

### 9f. `src/output_window.cpp`

Tìm:

```cpp
    m_stage->playCue(cue, xfadeSec);
```

Thay bằng:

```cpp
    m_stage->playCue(cue, xfadeSec, startMs);
```

### 9g. `src/control_window.cpp`

Tìm:

```cpp
        const qint64 at = m_preview->liveTimeMs();
        QTimer::singleShot(200, this, [this, c, at]() {
            if (!m_outputOpen)
                return;
            m_output->playCue(c, 0);
            if (at > 800)
                QTimer::singleShot(250, this, [this, at]() {
                    if (m_outputOpen)
                        m_output->seek(at);
                });
        });
```

Thay bằng:

```cpp
        QTimer::singleShot(200, this, [this, c]() {
            if (!m_outputOpen)
                return;
            // Đọc vị trí preview ĐÚNG LÚC phát và mở màn 2 thẳng ở đó (không phát từ đầu rồi nhảy).
            const qint64 at = c.isCapture() ? -1 : m_preview->liveTimeMs();
            m_output->playCue(c, 0, at > 0 ? at : -1);
        });
```

---

## Mục 10 — Thao tác xoá sạch/mở/thoát không hỏi lại, dừng luôn màn LED

**Vì sao:** Xoá toàn bộ cue, Dự án mới, Mở dự án và đóng app khi đang chiếu đều chạy ngay, lỡ tay là mất show. Hỏi lại một câu (bỏ qua khi chạy test/chẩn đoán, và khi đóng app không phải do người bấm).

### 10a. `src/control_window.h`

Tìm:

```cpp
    void setStatus(const QString &text, bool isError = false);
```

Thay bằng:

```cpp
    void setStatus(const QString &text, bool isError = false);
    bool confirmAction(const QString &title, const QString &text); // hỏi Có/Không (test: luôn Có)
    bool isAnythingLive() const; // video, màn 2 hoặc nhạc đang chạy
```

### 10b. `src/control_window.cpp`

Tìm:

```cpp
void ControlWindow::clearCues()
{
    doStop();
```

Thay bằng:

```cpp
bool ControlWindow::confirmAction(const QString &title, const QString &text)
{
    if (isDiagnosticRun())
        return true;
    return QMessageBox::question(this, title, text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
           == QMessageBox::Yes;
}

bool ControlWindow::isAnythingLive() const
{
    return m_live >= 0 || m_outputOpen || (m_audioPage && m_audioPage->isLive());
}

void ControlWindow::clearCues()
{
    if (!m_state->cues.isEmpty()
        && !confirmAction("Xóa toàn bộ cue",
                          QString("Xóa hết %1 cue?%2")
                              .arg(m_state->cues.size())
                              .arg(m_live >= 0 ? " Cue đang phát sẽ dừng." : "")))
        return;
    doStop();
```

### 10c. `src/control_window.cpp`

Tìm:

```cpp
void ControlWindow::newProject()
{
    m_state->cues.clear();
```

Thay bằng:

```cpp
void ControlWindow::newProject()
{
    if ((isAnythingLive() || !m_state->cues.isEmpty())
        && !confirmAction("Dự án mới", "Bỏ danh sách hiện tại để tạo dự án mới?"))
        return;
    m_state->cues.clear();
```

### 10d. `src/control_window.cpp`

Tìm:

```cpp
        "Dự án phát nhạc HTE ProPlayer (*.phatnhac *.json);;Tất cả (*.*)");
    if (path.isEmpty())
        return;
```

Thay bằng:

```cpp
        "Dự án phát nhạc HTE ProPlayer (*.phatnhac *.json);;Tất cả (*.*)");
    if (path.isEmpty())
        return;
    if (isAnythingLive()
        && !confirmAction("Mở dự án", "Đang phát/đang chiếu. Mở dự án khác sẽ thay danh sách hiện tại. Tiếp tục?"))
        return;
```

### 10e. `src/control_window.cpp`

Tìm:

```cpp
void ControlWindow::closeEvent(QCloseEvent *e)
{
    if (!m_readyToClose)
        autoSaveProject();
```

Thay bằng:

```cpp
void ControlWindow::closeEvent(QCloseEvent *e)
{
    // Chỉ hỏi khi NGƯỜI DÙNG bấm đóng (spontaneous) — close() từ code/test không bị chặn.
    if (!m_readyToClose && e->spontaneous() && isAnythingLive()
        && !confirmAction("Thoát HTE ProPlayer", "Đang phát/đang chiếu. Thoát thật không?")) {
        e->ignore();
        return;
    }
    if (!m_readyToClose)
        autoSaveProject();
```

**Lưu ý:** Mục này dùng AudioPage::isLive() — được thêm ở mục 13. Nếu áp riêng lẻ thì thêm 'bool isLive() const { return m_live >= 0; }' vào phần public của audio_page.h trước.

---

## Mục 11 — Xoá cue phía trên cue đang arm thì GO phát nhầm; đang gán phím mà xoá/di chuyển thì lệch chỉ số

**Vì sao:** deleteCue không lùi m_armed khi xoá cue nằm trên; m_listeningKey là chỉ số cue nên phải huỷ/đi theo khi xoá/đổi chỗ.

### 11a. `src/control_window.cpp`

Tìm:

```cpp
    m_state->cues.remove(index);
    if (m_armed >= m_state->cues.size())
        m_armed = m_state->cues.size() - 1;
    if (m_live > index)
        --m_live;
```

Thay bằng:

```cpp
    if (m_listeningKey >= 0)
        cancelAssignKey(); // chỉ số đang gán phím sẽ lệch sau khi xoá
    m_state->cues.remove(index);
    if (m_armed > index)
        --m_armed; // xoá cue phía trên -> cue đang arm lùi 1 chỉ số
    if (m_armed >= m_state->cues.size())
        m_armed = m_state->cues.size() - 1;
    if (m_live > index)
        --m_live;
```

### 11b. `src/control_window.cpp`

Tìm:

```cpp
    fix(m_armed);
    fix(m_live);
    rebuildCueList();
```

Thay bằng:

```cpp
    fix(m_armed);
    fix(m_live);
    fix(m_listeningKey);
    rebuildCueList();
```

---

## Mục 12 — Chọn card âm thanh/màn hình xong thì Space/GO và phím tắt không ăn

**Vì sao:** Mọi QComboBox đang giữ focus đều bị coi là 'đang gõ' -> hotkey bị bỏ qua. Chỉ combobox gõ được (editable) mới tính là gõ; khi danh sách xổ xuống đang mở thì để nó tự nhận phím.

### 12a. `src/control_window.cpp`

Tìm:

```cpp
        bool typing = fw && (fw->inherits("QLineEdit") || fw->inherits("QTextEdit")
                             || fw->inherits("QPlainTextEdit") || fw->inherits("QComboBox"));
```

Thay bằng:

```cpp
        // Danh sách xổ xuống (combobox/menu) đang mở -> để nó nhận phím.
        if (qApp->activePopupWidget())
            return QMainWindow::eventFilter(obj, ev);
        auto *combo = qobject_cast<QComboBox *>(fw);
        bool typing = fw && (fw->inherits("QLineEdit") || fw->inherits("QTextEdit")
                             || fw->inherits("QPlainTextEdit") || (combo && combo->isEditable()));
```

**Lưu ý:** Combobox không editable vẫn đổi lựa chọn bằng mũi tên khi đang focus; nếu hotkey có dùng phím mũi tên thì sau khi chọn xong nên click ra ngoài hoặc dùng Tab.

---

## Mục 13 — Trang Âm thanh dùng playlist đang XEM thay vì playlist đang PHÁT

**Vì sao:** Đang phát playlist A mà bấm sang xem playlist B thì hết bài, NEXT, out-point, xoá/đổi chỗ đều tính theo B. Thêm livePlaylist() và dùng nó cho mọi thứ thuộc bài đang phát.

### 13a. `src/audio_page.h`

Tìm:

```cpp
    QString testFadeReport();       // TẠM: kiểm tra ưu tiên fade riêng > fade mặc định
```

Thay bằng:

```cpp
    QString testFadeReport();       // TẠM: kiểm tra ưu tiên fade riêng > fade mặc định
    bool isLive() const { return m_live >= 0; } // đang phát nhạc
```

### 13b. `src/audio_page.h`

Tìm:

```cpp
    Playlist *activePlaylist();
```

Thay bằng:

```cpp
    Playlist *activePlaylist();
    Playlist *livePlaylist(); // playlist ĐANG PHÁT (nullptr nếu không phát)
```

### 13c. `src/audio_page.h`

Tìm:

```cpp
    void playTrack(int i);
```

Thay bằng:

```cpp
    void playTrack(int i, Playlist *pl = nullptr); // pl = nullptr -> playlist đang xem
```

### 13d. `src/audio_page.cpp`

Tìm:

```cpp
void AudioPage::refreshAll()
{
```

Thay bằng:

```cpp
Playlist *AudioPage::livePlaylist()
{
    if (m_live < 0)
        return nullptr;
    for (Playlist &pl : m_state->playlists)
        if (pl.id == m_livePlaylistId)
            return &pl;
    return nullptr;
}

void AudioPage::refreshAll()
{
```

### 13e. `src/audio_page.cpp`

Tìm:

```cpp
        if (m_live >= 0) {
            Playlist *pl = activePlaylist();
```

Thay bằng:

```cpp
        if (m_live >= 0) {
            Playlist *pl = livePlaylist(); // out-point theo bài ĐANG PHÁT
```

### 13f. `src/audio_page.cpp`

Tìm:

```cpp
void AudioPage::playTrack(int i)
{
    Playlist *pl = activePlaylist();
```

Thay bằng:

```cpp
void AudioPage::playTrack(int i, Playlist *pl)
{
    if (!pl)
        pl = activePlaylist();
```

### 13g. `src/audio_page.cpp`

Tìm:

```cpp
    m_livePlaylistId = pl->id;
    m_armed = qMin(i + 1, int(pl->tracks.size()) - 1);
```

Thay bằng:

```cpp
    m_livePlaylistId = pl->id;
    if (pl == activePlaylist()) // m_armed là chỉ số trong playlist đang XEM
        m_armed = qMin(i + 1, int(pl->tracks.size()) - 1);
```

### 13h. `src/audio_page.cpp`

Tìm:

```cpp
void AudioPage::nextTrack()
{
    Playlist *pl = activePlaylist();
```

Thay bằng:

```cpp
void AudioPage::nextTrack()
{
    // Đang phát -> NEXT đi theo playlist ĐANG PHÁT, không theo playlist đang xem.
    Playlist *pl = (m_live >= 0 && livePlaylist()) ? livePlaylist() : activePlaylist();
```

### 13i. `src/audio_page.cpp`

Tìm:

```cpp
    if (n >= 0 && n != m_live) {
        armTrack(n);
        playTrack(n);
    }
```

Thay bằng:

```cpp
    if (n >= 0 && n != m_live) {
        if (pl == activePlaylist())
            armTrack(n);
        playTrack(n, pl);
    }
```

### 13j. `src/audio_page.cpp`

Tìm:

```cpp
void AudioPage::prevTrack()
{
    Playlist *pl = activePlaylist();
```

Thay bằng:

```cpp
void AudioPage::prevTrack()
{
    Playlist *pl = (m_live >= 0 && livePlaylist()) ? livePlaylist() : activePlaylist();
```

### 13k. `src/audio_page.cpp`

Tìm:

```cpp
    const int n = qMax(0, base - 1);
    armTrack(n);
    playTrack(n);
```

Thay bằng:

```cpp
    const int n = qMax(0, base - 1);
    if (pl == activePlaylist())
        armTrack(n);
    playTrack(n, pl);
```

### 13l. `src/audio_page.cpp`

Tìm:

```cpp
void AudioPage::handleTrackEnd()
{
    Playlist *pl = activePlaylist();
```

Thay bằng:

```cpp
void AudioPage::handleTrackEnd()
{
    Playlist *pl = livePlaylist();
```

### 13m. `src/audio_page.cpp`

Tìm:

```cpp
        if (m_live + 1 < pl->tracks.size())
            nextTrack();
```

Thay bằng:

```cpp
        if (m_live + 1 < pl->tracks.size())
            playTrack(m_live + 1, pl);
```

### 13n. `src/audio_page.cpp`

Tìm:

```cpp
    if (i == m_live && pl->id == m_livePlaylistId)
        stopPlayback();
    pl->tracks.remove(i);
    if (m_armed >= pl->tracks.size())
```

Thay bằng:

```cpp
    const bool inLive = pl->id == m_livePlaylistId;
    if (i == m_live && inLive)
        stopPlayback();
    pl->tracks.remove(i);
    if (inLive && m_live > i)
        --m_live; // bài đang phát nằm dưới bài bị xoá -> lùi 1
    if (m_armed > i)
        --m_armed;
    if (m_armed >= pl->tracks.size())
```

### 13o. `src/audio_page.cpp`

Tìm:

```cpp
    fix(m_armed);
    fix(m_live);
    refreshAll();
```

Thay bằng:

```cpp
    fix(m_armed);
    if (pl->id == m_livePlaylistId)
        fix(m_live); // chỉ đổi chỉ số live khi đổi chỗ TRONG playlist đang phát
    fix(m_listeningKey);
    refreshAll();
```

---

## Mục 14 — Cài đặt chung không được lưu

**Vì sao:** Màn chiếu, card âm thanh, crossfade, âm lượng, chế độ fit, 'khi hết video/bài', fade mặc định đều về mặc định mỗi lần mở app. Lưu bằng QSettings (org/app đã đặt sẵn trong main.cpp), đọc lúc khởi động, ghi cùng lúc tự lưu và khi đóng.

### 14a. `src/control_window.h`

Tìm:

```cpp
    void autoSaveProject();
```

Thay bằng:

```cpp
    void autoSaveProject();
    void loadAppSettings(); // QSettings: màn chiếu, card âm thanh, crossfade, âm lượng, fit, khi hết video
    void saveAppSettings();
```

### 14b. `src/control_window.cpp`

Tìm:

```cpp
#include <QSignalBlocker>
```

Thay bằng:

```cpp
#include <QSettings>
#include <QSignalBlocker>
```

### 14c. `src/control_window.cpp`

Tìm:

```cpp
    m_switchPage(0); // bắt đầu ở màn chọn hướng
    rebuildCueList();
```

Thay bằng:

```cpp
    m_switchPage(0); // bắt đầu ở màn chọn hướng
    rebuildCueList();
    if (!isDiagnosticRun()) // test/chẩn đoán: chạy với mặc định, không đọc cài đặt người dùng
        loadAppSettings();
```

### 14d. `src/control_window.cpp`

Tìm:

```cpp
void ControlWindow::autoSaveProject()
{
    if (isDiagnosticRun())
        return; // xem isDiagnosticRun()
```

Thay bằng:

```cpp
void ControlWindow::loadAppSettings()
{
    QSettings s;
    s.beginGroup(QStringLiteral("video"));
    if (s.contains("globalEnd"))
        setVideoGlobalEnd(s.value("globalEnd").toString());
    if (m_xfade && s.contains("xfade"))
        m_xfade->setValue(s.value("xfade").toInt());
    if (m_volume && s.contains("volume"))
        m_volume->setValue(s.value("volume").toInt());
    if (m_modeBox && s.contains("fitMode")) {
        const int i = s.value("fitMode").toInt();
        if (i >= 0 && i < m_modeBox->count())
            m_modeBox->setCurrentIndex(i);
    }
    s.endGroup();
    s.beginGroup(QStringLiteral("output"));
    if (m_screenBox && s.contains("screen")) {
        const int i = m_screenBox->findData(s.value("screen").toString());
        if (i >= 0)
            m_screenBox->setCurrentIndex(i);
    }
    if (m_audioDevBox && s.contains("audioDev")) {
        const int i = m_audioDevBox->findData(s.value("audioDev").toByteArray());
        if (i >= 0)
            m_audioDevBox->setCurrentIndex(i);
    }
    s.endGroup();
    if (m_audioPage)
        m_audioPage->loadAppSettings();
}

void ControlWindow::saveAppSettings()
{
    if (isDiagnosticRun())
        return;
    QSettings s;
    s.beginGroup(QStringLiteral("video"));
    s.setValue("globalEnd", m_videoGlobalEnd);
    if (m_xfade)
        s.setValue("xfade", m_xfade->value());
    if (m_volume)
        s.setValue("volume", m_volume->value());
    if (m_modeBox)
        s.setValue("fitMode", m_modeBox->currentIndex());
    s.endGroup();
    s.beginGroup(QStringLiteral("output"));
    if (m_screenBox)
        s.setValue("screen", m_screenBox->currentData().toString());
    if (m_audioDevBox)
        s.setValue("audioDev", m_audioDevBox->currentData().toByteArray());
    s.endGroup();
    if (m_audioPage)
        m_audioPage->saveAppSettings();
}

void ControlWindow::autoSaveProject()
{
    if (isDiagnosticRun())
        return; // xem isDiagnosticRun()
    saveAppSettings();
```

### 14e. `src/audio_page.h`

Tìm:

```cpp
    bool isLive() const { return m_live >= 0; } // đang phát nhạc
```

Thay bằng:

```cpp
    bool isLive() const { return m_live >= 0; } // đang phát nhạc
    void loadAppSettings(); // QSettings nhóm "audio"
    void saveAppSettings();
```

### 14f. `src/audio_page.cpp`

Tìm:

```cpp
#include <QPushButton>
#include <QSlider>
```

Thay bằng:

```cpp
#include <QPushButton>
#include <QSettings>
#include <QSlider>
```

### 14g. `src/audio_page.cpp`

Tìm:

```cpp
void AudioPage::setGlobalEnd(const QString &v)
{
```

Thay bằng:

```cpp
void AudioPage::loadAppSettings()
{
    QSettings s;
    s.beginGroup(QStringLiteral("audio"));
    const QString ge = s.value("globalEnd").toString();
    if (ge == "next" || ge == "loop" || ge == "stop")
        setGlobalEnd(ge);
    if (m_vol && s.contains("volume"))
        m_vol->setValue(s.value("volume").toInt());
    if (m_defFadeIn && s.contains("defFadeIn"))
        m_defFadeIn->setValue(s.value("defFadeIn").toInt());
    if (m_defFadeOut && s.contains("defFadeOut"))
        m_defFadeOut->setValue(s.value("defFadeOut").toInt());
    if (m_deviceBox && s.contains("device")) {
        const int i = m_deviceBox->findData(s.value("device").toByteArray());
        if (i >= 0)
            m_deviceBox->setCurrentIndex(i);
    }
    s.endGroup();
}

void AudioPage::saveAppSettings()
{
    QSettings s;
    s.beginGroup(QStringLiteral("audio"));
    s.setValue("globalEnd", m_globalEnd);
    if (m_vol)
        s.setValue("volume", m_vol->value());
    if (m_defFadeIn)
        s.setValue("defFadeIn", m_defFadeIn->value());
    if (m_defFadeOut)
        s.setValue("defFadeOut", m_defFadeOut->value());
    if (m_deviceBox)
        s.setValue("device", m_deviceBox->currentData().toByteArray());
    s.endGroup();
}

void AudioPage::setGlobalEnd(const QString &v)
{
```

**Lưu ý:** closeEvent đã gọi autoSaveProject() nên cài đặt cũng được ghi khi đóng. Danh sách màn hình và card âm thanh phải được đổ vào combobox TRƯỚC loadAppSettings() (refreshScreens/refreshAudioDevices chạy trong constructor). Nếu card đã lưu không còn cắm thì giữ mặc định.

---

## Mục 15 — Thêm nhạc làm treo giao diện (đo độ dài đồng bộ trên luồng UI)

**Vì sao:** libvlc_media_parse() chặn luồng UI cho từng file (và đã deprecated). Đo ở thread nền bằng parse_with_options có timeout, dùng chung cho trang Âm thanh và cue video.

### 15a. `src/media_engine.h`

Tìm:

```cpp
    static libvlc_instance_t *sharedInstance(QString *errorOut = nullptr);
```

Thay bằng:

```cpp
    static libvlc_instance_t *sharedInstance(QString *errorOut = nullptr);
    // Đo độ dài file (ms), -1 nếu không đo được. CHẶN tới timeoutMs -> chỉ gọi ở thread nền.
    static qint64 probeDurationMs(const QString &filePath, int timeoutMs = 4000);
```

### 15b. `src/media_engine.cpp`

Tìm:

```cpp
#include <QDir>
#include <QFileInfo>
#include <QTimer>
```

Thay bằng:

```cpp
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QThread>
#include <QTimer>
```

### 15c. `src/media_engine.cpp`

Tìm:

```cpp
void MediaEngine::open(const QString &filePath) { open(filePath, -1); }
```

Thay bằng:

```cpp
qint64 MediaEngine::probeDurationMs(const QString &filePath, int timeoutMs)
{
    libvlc_instance_t *vlc = sharedInstance();
    if (!vlc)
        return -1;
    libvlc_media_t *m = libvlc_media_new_path(vlc, QDir::toNativeSeparators(filePath).toUtf8().constData());
    if (!m)
        return -1;
    qint64 d = -1;
    if (libvlc_media_parse_with_options(m, libvlc_media_parse_local, timeoutMs) == 0) {
        QElapsedTimer t;
        t.start();
        // 0 = chưa xong; 1 skipped, 2 failed, 3 timeout, 4 done
        while (libvlc_media_get_parsed_status(m) == 0 && t.elapsed() < timeoutMs + 500)
            QThread::msleep(20);
        d = qint64(libvlc_media_get_duration(m));
    }
    libvlc_media_release(m);
    return d > 0 ? d : -1;
}

void MediaEngine::open(const QString &filePath) { open(filePath, -1); }
```

### 15d. `src/audio_page.h`

Tìm:

```cpp
    Playlist *livePlaylist(); // playlist ĐANG PHÁT (nullptr nếu không phát)
```

Thay bằng:

```cpp
    Playlist *livePlaylist(); // playlist ĐANG PHÁT (nullptr nếu không phát)
    void probeTrackDurationAsync(const QString &trackId, const QString &path);
```

### 15e. `src/audio_page.cpp`

Tìm:

```cpp
#include <QComboBox>
#include <QDir>
```

Thay bằng:

```cpp
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
```

### 15f. `src/audio_page.cpp`

Tìm:

```cpp
#include <QPushButton>
#include <QSettings>
```

Thay bằng:

```cpp
#include <QPointer>
#include <QPushButton>
#include <QSettings>
```

### 15g. `src/audio_page.cpp`

Tìm:

```cpp
#include <QSplitter>
#include <QTime>
```

Thay bằng:

```cpp
#include <QSplitter>
#include <QThreadPool>
#include <QTime>
```

### 15h. `src/audio_page.cpp`

Tìm:

```cpp
static qint64 probeDuration(const QString &path)
{
    libvlc_instance_t *vlc = MediaEngine::sharedInstance();
    if (!vlc)
        return -1;
    libvlc_media_t *m = libvlc_media_new_path(vlc, QDir::toNativeSeparators(path).toUtf8().constData());
    if (!m)
        return -1;
    libvlc_media_parse(m);
    const libvlc_time_t d = libvlc_media_get_duration(m);
    libvlc_media_release(m);
    return d > 0 ? qint64(d) : -1;
}
```

Thay bằng:

```cpp
// (probeDuration đồng bộ cũ đã bỏ — xem AudioPage::probeTrackDurationAsync)
```

### 15i. `src/audio_page.cpp`

Tìm:

```cpp
        t.durationMs = probeDuration(p);
        pl->tracks.push_back(t);
```

Thay bằng:

```cpp
        t.durationMs = -1; // đo ở thread nền, điền vào sau (không treo UI)
        pl->tracks.push_back(t);
        probeTrackDurationAsync(t.id, p);
```

### 15j. `src/audio_page.cpp`

Tìm:

```cpp
void AudioPage::reloadFromState()
{
```

Thay bằng:

```cpp
void AudioPage::probeTrackDurationAsync(const QString &trackId, const QString &path)
{
    QPointer<AudioPage> self(this);
    QThreadPool::globalInstance()->start([self, trackId, path]() {
        const qint64 d = MediaEngine::probeDurationMs(path);
        if (d <= 0)
            return;
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, trackId, d]() {
                if (!self)
                    return;
                for (Playlist &pl : self->m_state->playlists)
                    for (Track &tr : pl.tracks)
                        if (tr.id == trackId)
                            tr.durationMs = d;
                self->refreshAll();
            },
            Qt::QueuedConnection);
    });
}

void AudioPage::reloadFromState()
{
```

### 15k. `src/control_window.cpp`

Tìm:

```cpp
    QThreadPool::globalInstance()->start([self, id, native]() {
        libvlc_instance_t *vlc = MediaEngine::sharedInstance();
        if (!vlc)
            return;
        libvlc_media_t *m = libvlc_media_new_path(vlc, native.toUtf8().constData());
        if (!m)
            return;
        libvlc_media_parse(m);
        const qint64 d = qint64(libvlc_media_get_duration(m));
        libvlc_media_release(m);
        if (d <= 0)
```

Thay bằng:

```cpp
    QThreadPool::globalInstance()->start([self, id, native]() {
        const qint64 d = MediaEngine::probeDurationMs(native); // có timeout, không treo thread mãi
        if (d <= 0)
```

**Lưu ý:** Bài mới thêm sẽ hiện '—' ở cột độ dài trong chốc lát rồi tự điền. Nếu bấm phát ngay khi chưa đo xong thì m_lenMs = 0 giống như file không đọc được độ dài (code cũ đã xử lý trường hợp này).

---

## Mục 16 — Profile YouTube cấp quyền mic/camera/thông báo, cầu nối C++ mở cho mọi trang

**Vì sao:** Trang YouTube không cần mic/camera/thông báo. qwebchannel.js được tiêm vào MỌI trang của profile, nên giới hạn trang được đi tới (YouTube/Google + trang bọc nội bộ); link ngoài mở bằng trình duyệt hệ thống.

### 16a. `src/youtube_panel.cpp`

Tìm:

```cpp
#include <QTimer>
#include <QVBoxLayout>
```

Thay bằng:

```cpp
#include <QDesktopServices>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
```

### 16b. `src/youtube_panel.cpp`

Tìm:

```cpp
YoutubePanel::YoutubePanel(YtServer *server, QWebEngineProfile *profile, QWidget *parent)
```

Thay bằng:

```cpp
namespace {
// Trang YouTube chỉ được đi tới YouTube/Google (đăng nhập, đồng ý cookie) và trang bọc nội bộ.
// Link ra ngoài -> mở bằng trình duyệt hệ thống, KHÔNG mở trong app (cầu nối C++ có trên mọi trang).
class YtPage : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame) override
    {
        if (!isMainFrame)
            return true;
        const QString scheme = url.scheme();
        if (scheme == QLatin1String("about") || scheme == QLatin1String("data")
            || scheme == QLatin1String("blob") || scheme == QLatin1String("qrc"))
            return true;
        const QString host = url.host().toLower();
        if (host == QLatin1String("127.0.0.1") || host == QLatin1String("localhost"))
            return true;
        static const char *const allowed[] = {"youtube.com", "youtu.be", "youtube-nocookie.com",
                                              "google.com", "google.com.vn", "googleusercontent.com",
                                              "gstatic.com", "ytimg.com"};
        for (const char *d : allowed) {
            const QString dom = QString::fromLatin1(d);
            if (host == dom || host.endsWith(QLatin1Char('.') + dom))
                return true;
        }
        if (type == NavigationTypeLinkClicked
            && (scheme == QLatin1String("http") || scheme == QLatin1String("https")))
            QDesktopServices::openUrl(url);
        return false;
    }
};
} // namespace

YoutubePanel::YoutubePanel(YtServer *server, QWebEngineProfile *profile, QWidget *parent)
```

### 16c. `src/youtube_panel.cpp`

Tìm:

```cpp
    auto *page = new QWebEnginePage(m_profile, m_view);
```

Thay bằng:

```cpp
    auto *page = new YtPage(m_profile, m_view);
```

### 16d. `src/youtube_panel.cpp`

Tìm:

```cpp
            [](QWebEnginePermission perm) {
                using T = QWebEnginePermission::PermissionType;
                switch (perm.permissionType()) {
                case T::MediaAudioCapture:
                case T::MediaVideoCapture:
                case T::MediaAudioVideoCapture:
                case T::Notifications:
                    perm.grant();
                    break;
                default:
                    perm.deny();
                    break;
                }
            });
```

Thay bằng:

```cpp
            [](QWebEnginePermission perm) {
                // Phát YouTube không cần mic/camera/thông báo -> từ chối hết.
                perm.deny();
            });
```

**Lưu ý:** Comment phía trên lambda quyền vẫn nói 'Cấp quyền media/notifications' — sửa comment cho khớp. Nếu cần đăng nhập Google bằng tài khoản công ty có SSO bên thứ ba (domain khác), thêm domain đó vào danh sách.

---

## Mục 17 — Tạo thumbnail có thể lọt tiếng ra loa giữa show

**Vì sao:** libVLC hay reset âm lượng khi nạp media mới, tới poll đầu (120ms) mới áp lại 0 -> có thể nghe 'tách' ra card đang chiếu. Mở thumbnail với :no-audio thì không có luồng tiếng nào cả.

### 17a. `src/media_engine.h`

Tìm:

```cpp
    void setAudioOnly(bool on) { m_audioOnly = on; }
```

Thay bằng:

```cpp
    void setAudioOnly(bool on) { m_audioOnly = on; }
    // Không giải mã/phát tiếng (thêm :no-audio khi mở): dùng cho thumbnailer.
    void setNoAudio(bool on) { m_noAudio = on; }
```

### 17b. `src/media_engine.h`

Tìm:

```cpp
    bool m_audioOnly = false;
```

Thay bằng:

```cpp
    bool m_audioOnly = false;
    bool m_noAudio = false;
```

### 17c. `src/media_engine.cpp`

Tìm:

```cpp
'f', 3).toUtf8().constData());
    if (m_audioOnly)
        libvlc_media_add_option(media, ":no-video");
    libvlc_media_player_set_media(m_player, media);
```

Thay bằng:

```cpp
'f', 3).toUtf8().constData());
    if (m_audioOnly)
        libvlc_media_add_option(media, ":no-video");
    if (m_noAudio) {
        libvlc_media_add_option(media, ":no-audio");
        libvlc_media_add_option(media, ":no-spu");
    }
    libvlc_media_player_set_media(m_player, media);
```

### 17d. `src/thumbnailer.cpp`

Tìm:

```cpp
    m_eng = new MediaEngine(this, vlc);
    m_eng->setVolume(0);
```

Thay bằng:

```cpp
    m_eng = new MediaEngine(this, vlc);
    m_eng->setNoAudio(true); // không bao giờ ra loa
    m_eng->setVolume(0);
```

---

## Mục 18 — macOS: bấm đúp file .phatnhac không mở được

**Vì sao:** macOS không truyền file qua argv mà gửi QFileOpenEvent; app không bắt event này và Info.plist không khai loại file .phatnhac. Bắt QFileOpenEvent ở main.cpp và khai UTI trong Info.plist.

### 18a. `src/control_window.h`

Tìm:

```cpp
    void testOpenProject(const QString &path);     // tiện test
```

Thay bằng:

```cpp
    void testOpenProject(const QString &path);     // tiện test
    void openProjectFile(const QString &path);     // macOS: bấm đúp file trong Finder (QFileOpenEvent)
```

### 18b. `src/control_window.cpp`

Tìm:

```cpp
void ControlWindow::testOpenProject(const QString &path)
{
```

Thay bằng:

```cpp
void ControlWindow::openProjectFile(const QString &path)
{
    const QString suf = QFileInfo(path).suffix().toLower();
    if (suf != QLatin1String("phatnhac") && suf != QLatin1String("json")) {
        addFiles({path}); // file media kéo vào icon app -> thêm cue như kéo-thả
        return;
    }
    if (isAnythingLive()
        && !confirmAction("Mở dự án", "Đang phát/đang chiếu. Mở dự án khác sẽ thay danh sách hiện tại. Tiếp tục?"))
        return;
    testOpenProject(path);
}

void ControlWindow::testOpenProject(const QString &path)
{
```

### 18c. `src/main.cpp`

Tìm:

```cpp
#include <QFileInfo>
#include <QStandardPaths>
```

Thay bằng:

```cpp
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QStandardPaths>
```

### 18d. `src/main.cpp`

Tìm:

```cpp
int main(int argc, char *argv[])
{
```

Thay bằng:

```cpp
// macOS gửi file được bấm đúp trong Finder qua QFileOpenEvent (không qua argv).
class FileOpenCatcher : public QObject
{
public:
    explicit FileOpenCatcher(ControlWindow *w) : QObject(w), m_w(w) {}

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::FileOpen) {
            const QString p = static_cast<QFileOpenEvent *>(e)->file();
            if (!p.isEmpty()) {
                ControlWindow *w = m_w;
                QTimer::singleShot(0, w, [w, p]() { w->openProjectFile(p); });
            }
            return true;
        }
        return QObject::eventFilter(o, e);
    }

private:
    ControlWindow *m_w;
};

int main(int argc, char *argv[])
{
```

### 18e. `src/main.cpp`

Tìm:

```cpp
    ControlWindow window;
    window.show();
```

Thay bằng:

```cpp
    ControlWindow window;
    window.show();
    app.installEventFilter(new FileOpenCatcher(&window));
```

### 18f. `CMakeLists.txt`

Tìm:

```cmake
        MACOSX_BUNDLE_ICON_FILE "app.icns"
```

Thay bằng:

```cmake
        MACOSX_BUNDLE_ICON_FILE "app.icns"
        # Info.plist riêng: khai loại file .phatnhac để Finder mở bằng app
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/Info.plist.in"
```

### 18g. Tạo file mới `cmake/Info.plist.in`

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key>
    <string>vi</string>
    <key>CFBundleExecutable</key>
    <string>${MACOSX_BUNDLE_EXECUTABLE_NAME}</string>
    <key>CFBundleIconFile</key>
    <string>${MACOSX_BUNDLE_ICON_FILE}</string>
    <key>CFBundleIdentifier</key>
    <string>${MACOSX_BUNDLE_GUI_IDENTIFIER}</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>${MACOSX_BUNDLE_BUNDLE_NAME}</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>${MACOSX_BUNDLE_SHORT_VERSION_STRING}</string>
    <key>CFBundleVersion</key>
    <string>${MACOSX_BUNDLE_BUNDLE_VERSION}</string>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>NSPrincipalClass</key>
    <string>NSApplication</string>
    <key>CFBundleDocumentTypes</key>
    <array>
        <dict>
            <key>CFBundleTypeName</key>
            <string>Dự án HTE ProPlayer</string>
            <key>CFBundleTypeRole</key>
            <string>Editor</string>
            <key>LSHandlerRank</key>
            <string>Owner</string>
            <key>LSItemContentTypes</key>
            <array>
                <string>com.haituevent.phatnhac</string>
            </array>
        </dict>
    </array>
    <key>UTExportedTypeDeclarations</key>
    <array>
        <dict>
            <key>UTTypeIdentifier</key>
            <string>com.haituevent.phatnhac</string>
            <key>UTTypeDescription</key>
            <string>Dự án HTE ProPlayer</string>
            <key>UTTypeConformsTo</key>
            <array>
                <string>public.json</string>
            </array>
            <key>UTTypeTagSpecification</key>
            <dict>
                <key>public.filename-extension</key>
                <array>
                    <string>phatnhac</string>
                </array>
            </dict>
        </dict>
    </array>
</dict>
</plist>
```

**Lưu ý:** Mục này dùng confirmAction/isAnythingLive của mục 10. Khi mở app bằng cách bấm đúp file, recoverAutoSave (hỏi khôi phục bản tự lưu) vẫn có thể hiện trước; nếu thấy phiền thì cho openProjectFile bỏ qua bước đó. scripts/build-mac.sh chưa xem được: nếu script tự sửa Info.plist bằng PlistBuddy thì kiểm tra không ghi đè mất CFBundleDocumentTypes.

---

## NÊN LÀM (chưa viết sẵn, làm sau khi 18 mục trên ổn)

- **Preview và màn 2 giải mã riêng nên lệch dần:** lâu dài để một engine giải mã, hai khung cùng vẽ.
- **Vẽ hình giữ khoá lâu trên luồng UI:** copy khung ra rồi nhả mutex ngay (`media_engine.cpp` cbLock/cbUnlock, `stage_compositor.cpp`, `crop_canvas.cpp`).
- **Sửa cue đang live làm cue chạy lại từ đầu** (`editCue`): dùng `applyLiveGeometry` khi chỉ đổi hình học/loop.
- **Autosave ghi đè thẳng file .phatnhac:** ghi ra file phụ, chỉ ghi file thật khi bấm Lưu.
- **Chặn chạy hai bản app** (QLocalServer chuyển file sang bản đang chạy).
- **YouTube loop nạp lại cả trang:** loop bằng JS (`video.loop = true` hoặc seek 0).
- **Ép toàn màn hình YouTube chỉ chạy một lần (~9s):** chạy lại khi có thẻ `<video>` mới hoặc quảng cáo chen, thêm nút "căn lại".
- **YtServer:** kiểm `Host` = 127.0.0.1/localhost, trả 404 đường dẫn lạ; `extractYoutubeId` kiểm `[A-Za-z0-9_-]{11}`.
- **Âm thanh:** `togglePause` dùng `set_pause` theo engine chính; `TrackGridWidget::refresh` cập nhật nhẹ; NEXT ở bài cuối nên báo.
- **Dự án:** lưu thêm đường dẫn tương đối, liệt kê file thiếu khi mở; chặn file dự án version mới hơn app.
- **Bản phát hành:** bọc mã test/`dbg*`/log tạm bằng `#ifdef HTE_SELFTEST`; một nguồn phiên bản (sinh `app.rc` bằng `configure_file`); `app.rc` đổi `040a04b0`/`0x40a` (tiếng Tây Ban Nha) sang `042a` hoặc `0409`; cập nhật `help_dialog`; bỏ `* { outline: 0; }` trong `style.qss` để thấy focus.
- **Nhỏ:** waveform chạy ffmpeg hai lần; thumbnailer chờ khung thật thay vì mốc giờ cố định; `SeekBar` dùng được bằng bàn phím; `SpectrumWidget` dừng timer khi ẩn.

Chi tiết và số dòng của từng mục nằm trong `REVIEW_HTE_ProPlayer.md`.
