// Cửa sổ trình chiếu: frameless fullscreen. Chứa 1 VideoStage + 1 YoutubePanel
// (chồng qua QStackedWidget).
#pragma once

#include "cue.h"

#include <QWidget>

#include <functional>

class VideoStage;
class YoutubePanel;
class YtServer;
class QScreen;
class QStackedWidget;
class QWebEngineProfile;

class OutputWindow : public QWidget
{
    Q_OBJECT
public:
    OutputWindow(YtServer *ytServer, QWebEngineProfile *ytProfile, QWidget *parent = nullptr);

    // Nguồn ĐANG lên sóng ở màn 2 — 1 state DUY NHẤT. Mọi lệnh phát đi qua
    // setLiveSource() nên KHÔNG BAO GIỜ có 2 nguồn phát chồng nhau.
    enum class LiveSource { None, Video, Capture, YouTube };

    bool isLive() const { return isVisible(); }
    LiveSource liveSource() const { return m_liveSource; }

    // TẠM (test loại trừ lẫn nhau / blackout)
    bool dbgStagePlaying() const;
    qint64 dbgStageTimeMs() const; // TẠM (BUG 2): soi vị trí phát thật của VideoStage ở màn 2, phát hiện loop-seek
    bool dbgLiveLoop() const; // TẠM: soi cờ loop hiệu dụng của cue đang live ở màn 2
    bool dbgIsBlackout() const; // TẠM: soi cờ Blackout hiện tại của sân khấu video màn 2
    void dbgYtProbe(std::function<void(QString)> cb);
    void dbgYtBlackout(std::function<void(QString)> cb);
    void dbgYtVideoRect(std::function<void(QString)> cb);
    bool dbgYtFsRetryActive() const; // TẠM (B3): forward YoutubePanel::dbgFsRetryActive
    void dbgFireYoutubeEnded() { emit youtubeEnded(); } // TẠM: mô phỏng m_yt->ended() thật để test wiring syncEndedFromOutput
    int dbgYtLoadDirectCount() const; // TẠM: forward YoutubePanel::dbgLoadDirectFullscreenCount
    bool dbgYtIsAudible() const; // TẠM: forward YoutubePanel::dbgIsAudible (bằng chứng thật có tiếng hay không)
    QString dbgYtCurrentUrl() const; // TẠM: forward YoutubePanel::dbgCurrentUrl (assert == "about:blank" sau khi đóng)
    void dbgYtConnectAudibleChanged(std::function<void(bool)> cb); // TẠM: forward YoutubePanel::dbgConnectAudibleChanged
    // TẠM — POC refactor "1 master player thật": loadDirect() + tự fullscreen,
    // KHÔNG qua wrapper/watchdog. Dùng để thử grabWindow() trước khi làm tiếp
    // phần đồng bộ 2 chiều (xem youtube-master-player-refactor.md).
    void dbgLoadDirectFullscreen(const QString &videoId, int startSeconds = 0);

public slots:
    void showOnScreen(QScreen *screen);
    void playCue(const Cue &cue, double xfadeSec, qint64 startMs = -1);
    void applyLiveGeometry(const Cue &cue); // cập nhật loop/fit/zoom/pan cho cue đang live — KHÔNG mở lại media
    void stopStage();
    void seek(qint64 ms);
    void setLivePaused(bool paused);
    void setBlackout(bool on);
    void setVolume(int percent);
    void setAudioOutputDevice(const QByteArray &id); // card âm thanh cho màn 2
    void closeOutput();
    void showYoutube(const QString &videoId, int startSeconds);
    void seekYoutube(double seconds);
    void playYoutube();
    void pauseYoutube();
    void setYoutubeVolume(int percent);
    void hideYoutube();

signals:
    void closed();
    void errorOccurred(const QString &message);
    void stageDebug(const QString &line); // TẠM: soi player màn 2 (Bước 1)
    // B2: chuyển tiếp trạng thái THẬT của YoutubePanel ở màn chiếu ra ngoài —
    // nguồn progress/play-state đáng tin cậy DUY NHẤT khi màn chiếu đang mở
    // (m_preview ở YtQueuePanel không còn mirror video live nữa, xem B1).
    void youtubePositionChanged(double cur, double dur);
    void youtubePlayingChanged(bool playing);
    void youtubeEnded();

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

private:
    // Dừng SẠCH nguồn cũ (libVLC stop THẬT / YouTube stopVideo + blank) rồi mới
    // để caller phát nguồn mới. Không làm gì nếu nguồn không đổi loại.
    void setLiveSource(LiveSource next);
    void updateYtCover(); // che đen YouTube khi chưa ép toàn màn hình xong hoặc đang Blackout

    QStackedWidget *m_stack = nullptr;
    VideoStage *m_stage = nullptr;
    YoutubePanel *m_yt = nullptr;
    LiveSource m_liveSource = LiveSource::None;
    QWidget *m_ytCover = nullptr;
    bool m_ytReady = false;
    bool m_blackout = false;
    int m_ytGen = 0;
};
