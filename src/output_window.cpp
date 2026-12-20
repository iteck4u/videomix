#include "output_window.h"

#include "video_stage.h"
#include "youtube_panel.h"

#include <QCloseEvent>
#include <QKeyEvent>
#include <QScreen>
#include <QStackedWidget>
#include "platform.h"

#include <QGridLayout>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

OutputWindow::OutputWindow(YtServer *ytServer, QWebEngineProfile *ytProfile, QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("HTE ProPlayer — Màn trình chiếu");
    // Màn chiếu KHÔNG BAO GIỜ nhận focus bàn phím: phím tắt luôn về cửa sổ điều khiển.
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);

    QPalette pal = palette();
    pal.setColor(QPalette::Window, Qt::black);
    setPalette(pal);
    setAutoFillBackground(true);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);

    m_stack = new QStackedWidget(this);
    m_stage = new VideoStage(nullptr, this);
    m_yt = new YoutubePanel(ytServer, ytProfile, this);
    m_yt->setObjectName("ytOutput");
    m_stack->addWidget(m_stage);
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

    connect(m_stage, &VideoStage::errorOccurred, this, &OutputWindow::errorOccurred);
    connect(m_stage, &VideoStage::debugState, this, &OutputWindow::stageDebug);
    // B2: chuyển tiếp trạng thái THẬT của player YouTube ở màn chiếu ra ngoài.
    connect(m_yt, &YoutubePanel::positionChanged, this, &OutputWindow::youtubePositionChanged);
    connect(m_yt, &YoutubePanel::playingChanged, this, &OutputWindow::youtubePlayingChanged);
    connect(m_yt, &YoutubePanel::ended, this, &OutputWindow::youtubeEnded);
    connect(m_yt, &YoutubePanel::fullscreenFitDone, this, [this]() {
        m_ytReady = true;
        updateYtCover();
    });
}

void OutputWindow::showOnScreen(QScreen *screen)
{
    if (!screen)
        screen = this->screen();
    const QRect g = screen->geometry();
    setGeometry(g);
    show();
    if (windowHandle())
        windowHandle()->setScreen(screen);
    setGeometry(g);
    if (platform::useBorderlessOutput()) {
        // macOS: KHÔNG dùng showFullScreen() (native fullscreen = Space riêng,
        // hiệu ứng trượt, Cmd-Tab/Mission Control kéo mất màn chiếu, thanh
        // menu/Dock vẫn có thể hiện đè). Cửa sổ frameless phủ trọn màn hình +
        // window level trên thanh menu.
        show();
        platform::configureOutputWindow(this);
    } else {
        showFullScreen();
    }
    raise(); // KHÔNG activateWindow(): giữ focus ở cửa sổ điều khiển
    platform::setPresentationActive(true); // giữ màn hình/máy không ngủ khi chiếu
}

void OutputWindow::setLiveSource(LiveSource next)
{
    const bool sameKind = (next == m_liveSource)
                          || ((next == LiveSource::Video || next == LiveSource::Capture)
                              && (m_liveSource == LiveSource::Video
                                  || m_liveSource == LiveSource::Capture));
    if (sameKind) {
        m_liveSource = next; // vẫn cập nhật nhãn Video<->Capture
        return;
    }

    // --- dừng SẠCH nguồn cũ trước khi phát nguồn mới ---
    switch (m_liveSource) {
    case LiveSource::Video:
    case LiveSource::Capture:
        m_stage->stopStage(); // libvlc_media_player_stop() + nhả media bên trong
        break;
    case LiveSource::YouTube:
        // Dừng THẬT player YouTube (IFrame API stopVideo / <video>.pause) RỒI nạp
        // about:blank để không còn tiếng/CPU chạy ngầm — làm CẢ HAI.
        m_yt->stopVideo();
        m_yt->blank();
        break;
    case LiveSource::None:
        break;
    }
    m_liveSource = next;
    updateYtCover();
}

void OutputWindow::playCue(const Cue &cue, double xfadeSec, qint64 startMs)
{
    setLiveSource(cue.isCapture() ? LiveSource::Capture : LiveSource::Video);
    m_stack->setCurrentWidget(m_stage);
    m_stage->playCue(cue, xfadeSec, startMs);
}

void OutputWindow::applyLiveGeometry(const Cue &cue) { m_stage->applyLiveGeometry(cue); }

void OutputWindow::stopStage()
{
    setLiveSource(LiveSource::None); // dừng nguồn nào đang chạy (Video/Capture/YouTube)
    m_stack->setCurrentWidget(m_stage);
}

void OutputWindow::seek(qint64 ms) { m_stage->seekLive(ms); }
void OutputWindow::setLivePaused(bool paused) { m_stage->setLivePaused(paused); }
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

void OutputWindow::setVolume(int percent)
{
    m_stage->setMuted(false);
    m_stage->setVolume(percent);
}

void OutputWindow::setAudioOutputDevice(const QByteArray &id) { m_stage->setAudioOutputDevice(id); }

void OutputWindow::showYoutube(const QString &videoId, int startSeconds)
{
    // "1 master player thật": nạp thẳng youtube.com/watch (loadDirectFullscreen,
    // đã xác nhận qua POC + `--testlivemonitor`/`--ytblackoutmintest`) thay vì
    // trang bọc IFrame API cũ (loadVideo) — không cần watchdog/fallback nữa vì
    // KHÔNG còn phụ thuộc việc nhúng có bị chặn hay không.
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
}

void OutputWindow::seekYoutube(double seconds)
{
    if (m_liveSource == LiveSource::YouTube)
        m_yt->seek(seconds);
}

void OutputWindow::playYoutube()
{
    if (m_liveSource == LiveSource::YouTube)
        m_yt->play();
}

void OutputWindow::pauseYoutube()
{
    if (m_liveSource == LiveSource::YouTube)
        m_yt->pause();
}

void OutputWindow::setYoutubeVolume(int percent) { m_yt->setVolume(percent); }

bool OutputWindow::dbgStagePlaying() const { return m_stage->isLivePlaying(); }
qint64 OutputWindow::dbgStageTimeMs() const { return m_stage->liveTimeMs(); }
bool OutputWindow::dbgLiveLoop() const { return m_stage->liveCue().loop; }
bool OutputWindow::dbgIsBlackout() const { return m_stage->isBlackout(); }
void OutputWindow::dbgYtProbe(std::function<void(QString)> cb) { m_yt->dbgProbe(std::move(cb)); }
void OutputWindow::dbgYtBlackout(std::function<void(QString)> cb) { m_yt->dbgBlackout(std::move(cb)); }
void OutputWindow::dbgYtVideoRect(std::function<void(QString)> cb) { m_yt->dbgVideoRect(std::move(cb)); }
bool OutputWindow::dbgYtFsRetryActive() const { return m_yt->dbgFsRetryActive(); }
int OutputWindow::dbgYtLoadDirectCount() const { return m_yt->dbgLoadDirectFullscreenCount(); }
bool OutputWindow::dbgYtIsAudible() const { return m_yt->dbgIsAudible(); }
QString OutputWindow::dbgYtCurrentUrl() const { return m_yt->dbgCurrentUrl(); }
void OutputWindow::dbgYtConnectAudibleChanged(std::function<void(bool)> cb)
{
    m_yt->dbgConnectAudibleChanged(std::move(cb));
}

void OutputWindow::dbgLoadDirectFullscreen(const QString &videoId, int startSeconds)
{
    // showYoutube() giờ CHÍNH LÀ đường này (xem ghi chú ở đó) — giữ hàm TẠM
    // này lại vì vài test hook cũ vẫn gọi thẳng tên này.
    showYoutube(videoId, startSeconds);
}

void OutputWindow::hideYoutube()
{
    setLiveSource(LiveSource::None); // stopVideo + blank bên trong nếu đang là YouTube
    m_stack->setCurrentWidget(m_stage);
}

void OutputWindow::closeOutput()
{
    // BUG 1: dừng SẠCH cả 2 khả năng đang sống bên trong TRƯỚC khi đóng, VÔ
    // ĐIỀU KIỆN — không chỉ dựa vào setLiveSource(None) (đi qua m_liveSource,
    // có thể lệch khỏi thực tế nếu có đường nào đó từng làm sai state). Dừng
    // 1 nguồn không đang chạy gì cũng an toàn, không gây lỗi.
    m_stage->stopStage();
    m_yt->stopVideo();
    m_yt->blank();
    setLiveSource(LiveSource::None);
    hide();
    platform::setPresentationActive(false);
    emit closed();
}

void OutputWindow::keyPressEvent(QKeyEvent *e)
{
    // Esc trơn KHÔNG đóng màn chiếu nữa (lỡ tay là tắt LED giữa show) -> Shift+Esc.
    if (e->key() == Qt::Key_Escape && (e->modifiers() & Qt::ShiftModifier)) {
        closeOutput();
        return;
    }
    QWidget::keyPressEvent(e);
}

void OutputWindow::closeEvent(QCloseEvent *e)
{
    // Mọi đường đóng màn 2 đều đi qua closeOutput() (dừng player + ẩn + closed).
    // Sau đó CHẤP NHẬN close: trước đây e->ignore() làm Qt 6 HỦY QCoreApplication::
    // quit() mỗi khi nó thử đóng màn 2 trước cửa sổ điều khiển (thứ tự không cố
    // định) -> app treo sống, không thoát (đo: --testytseekguard 2/4 lần). Không có
    // WA_DeleteOnClose nên accept chỉ = ẩn (đã ẩn sẵn), cửa sổ vẫn dùng lại được.
    closeOutput();
    e->accept();
}
