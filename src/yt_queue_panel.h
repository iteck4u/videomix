// Hàng chờ YouTube (port ytQueue + logic trong control.html của bản Electron).
// Khung XEM TRƯỚC nạp thẳng youtube.com/watch (YoutubePanel::loadDirect); panel
// này quản danh sách chờ, chọn/phát/chuyển bài, xử lý khi hết video, và ra lệnh
// cho MÀN CHIẾU qua signal airLoad/airStop/airSeek.
#pragma once

#include <QWidget>

class AppState;
class YoutubePanel;
class QListWidget;
class QListWidgetItem;
class QLineEdit;
class QLabel;
class QPushButton;
class QSlider;
class QTimer;
class QKeyEvent;
class QNetworkAccessManager;
class QPixmap;

class YtQueuePanel : public QWidget
{
    Q_OBJECT
public:
    YtQueuePanel(AppState *state, YoutubePanel *preview, QWidget *parent = nullptr);

    void reload();                    // sau khi mở dự án
    void addAndPlay(const QString &idOrUrl); // tiện test / mở nhanh 1 video
    void setOutputOpen(bool open);    // đổi trạng thái màn chiếu -> mute + đồng bộ
    bool handleKey(QKeyEvent *e);     // Space=GO, S=dừng, ↑/↓=chọn
    QString currentVideoId() const;   // videoId đang live (hoặc rỗng)
    double currentTime() const { return m_cur; }
    bool hasLive() const { return !m_liveId.isEmpty(); }
    QString liveName() const;         // tên video đang live (rỗng nếu không có)
    void seekTo(double seconds);      // gọi từ thanh tiến trình dưới video
    void emitState();                 // phát lại progress/liveChanged (khi chuyển sang tab YouTube)
    // B1: Live Monitor — mirror hình đang phát ở màn chiếu, TÁCH RIÊNG khỏi
    // m_preview (duyệt/tìm) để không chiếm dụng khung duyệt khi có bài đang
    // live. control_window sở hữu timer grabWindow() (cần WId của màn chiếu,
    // YtQueuePanel không có), đẩy khung hình vào đây.
    void setLiveFrame(const QPixmap &pix);
    bool dbgLiveViewVisible() const; // TẠM (B1): m_liveView có đang show() không
    QPixmap dbgLiveViewPixmap() const; // TẠM (B1): khung hình hiện có trong Live Monitor
    bool isPlaying() const { return m_playing && !m_liveId.isEmpty(); }
    QString dbgArmedId() const { return m_armedId; } // TẠM: kiểm tra phím ↑/↓ có tới được handleKey không (đồng bộ, không phụ thuộc JS)

    // Điều khiển từ thanh CHUNG dưới video (control_window) — 1 bộ nút duy nhất.
    void uiGo();        // GO / phát-tạm dừng nếu đang là bài live
    void uiStop();      // ■ STOP
    void uiPrev();      // ◄ CUE
    void uiNext();      // CUE ►

    // B2: nguồn progress/play-state THẬT khi màn chiếu đang mở — kể từ B1,
    // m_preview không còn mirror video live nữa nên KHÔNG còn tự báo về qua
    // positionChanged/playingChanged của nó; control_window nối từ
    // OutputWindow::youtubePositionChanged/youtubePlayingChanged vào đây.
    void syncProgressFromOutput(double cur, double dur);
    void syncPlayingFromOutput(bool playing);
    void syncEndedFromOutput(); // m_yt->ended của màn chiếu -> xử lý "hết video" (loop/next/stop)
    void dbgSetEndBehavior(const QString &v) { setEndBehavior(v); } // TẠM: test loop/next/stop không cần bấm UI
    // Tái dùng ĐÚNG pattern m_seeking đã có ở audio_page.cpp: chặn
    // syncProgressFromOutput() ghi đè m_cur trong lúc VJ đang tự kéo thanh
    // tua bằng tay (control_window nối sliderPressed/sliderReleased vào đây).
    void setSeeking(bool seeking) { m_seeking = seeking; }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override; // click/dblclick/menu trên từng dòng

signals:
    void airLoad(const QString &videoId, int startSeconds); // phát/đổi bài ra màn chiếu (nạp lại)
    void airStop();
    void airSeek(double seconds);                           // CHỈ tua — không nạp lại
    void airPlay();
    void airPause();
    void status(const QString &text, bool isError);
    void progress(double cur, double dur); // -> thanh tiến trình dưới video
    void liveChanged(bool hasLive);        // -> bật/tắt thanh tiến trình
    void playingChanged(bool playing);     // -> icon nút PHÁT/DỪNG ở thanh chung
    void browseStarted();                  // bấm "Duyệt YouTube" -> monitor hiện trang duyệt

private:
    void addByLink();
    QString addToQueue(const QString &videoId, const QString &title, bool arm);
    void fetchTitle(const QString &videoId, const QString &itemId);
    void renderQueue();
    void showRowMenu(const QString &itemId, const QPoint &globalPos);
    int indexOfItem(const QString &itemId) const;
    int currentIndex() const;
    void armItem(const QString &itemId);
    void playItem(const QString &itemId);
    void stopYt();
    void nextYt();
    void prevYt();
    void bumpPriority(const QString &itemId);
    void deleteItem(const QString &itemId);
    void renameItem(const QString &itemId);
    void toggleGo();
    void togglePlayPause();
    void handleEnded();
    void setEndBehavior(const QString &v);
    void updateMute();
    void updatePlayIcon();

    AppState *m_state = nullptr;
    YoutubePanel *m_preview = nullptr;
    QNetworkAccessManager *m_net = nullptr;

    QLineEdit *m_url = nullptr;
    QListWidget *m_list = nullptr;
    QPushButton *m_endNext = nullptr;
    QPushButton *m_endLoop = nullptr;
    QPushButton *m_endStop = nullptr;
    QWidget *m_liveRow = nullptr;     // dòng đang phát (để nhấp nháy viền)
    QLabel *m_liveView = nullptr;     // B1: Live Monitor — mirror riêng, KHÔNG đụng m_preview
    QTimer *m_pulse = nullptr;
    bool m_pulseOn = false;

    QString m_armedId;
    QString m_liveId;
    QString m_endHandledFor;          // id bài đã xử lý "hết video" (chặn lặp)
    QString m_endBehavior = QStringLiteral("next");
    double m_cur = 0.0;
    double m_dur = 0.0;
    bool m_playing = false;
    bool m_aired = false;
    bool m_outputOpen = false;
    bool m_seeking = false; // B2: đang kéo tay thanh tua -> chặn syncProgressFromOutput() ghi đè
};
