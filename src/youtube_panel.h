// Khung phát YouTube bằng QWebEngineView + trang bọc local http (YtServer).
// Né Error 153; nếu video bị chặn nhúng thì tự chuyển sang trang xem thật
// (watchdog + fallback), lúc đó youtube_hook.js hook thẻ <video> thật.
#pragma once

#include <QWidget>

#include <functional>

class YtServer;
class QWebEngineView;
class QWebEngineProfile;
class QWebChannel;
class QTimer;

// Cầu nối JS -> C++ (thay ipcRenderer.sendToHost / postMessage).
// Được đăng ký cho CẢ trang bọc (IFrame API) LẪN trang youtube.com thật
// (youtube_hook.js) — cùng 1 object nên logic phía trên không cần biết đang ở
// chế độ nào.
class YtBridge : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
public slots:
    void onState(int state) { emit state_(state); }
    void onTime(double cur, double dur) { emit time_(cur, dur); }
    void onEnded() { emit ended_(); }
    void onError(int code) { emit error_(code); }
    void onPlay() { emit play_(); }
    void onPause() { emit pause_(); }
    void onSeeked(double cur) { emit seeked_(cur); }
    void addFromPage(const QString &videoId, const QString &title) { emit addFromPage_(videoId, title); }
    void pickFromPage(const QString &videoId, const QString &title) { emit pickFromPage_(videoId, title); }
signals:
    void state_(int state);
    void time_(double cur, double dur);
    void ended_();
    void error_(int code);
    void play_();
    void pause_();
    void seeked_(double cur);
    void addFromPage_(const QString &videoId, const QString &title);
    void pickFromPage_(const QString &videoId, const QString &title);
};

class YoutubePanel : public QWidget
{
    Q_OBJECT
public:
    YoutubePanel(YtServer *server, QWebEngineProfile *profile, QWidget *parent = nullptr);

    // TẠM — trang bọc 127.0.0.1 + watchdog kiểu IFrame API cũ. KHÔNG còn
    // đường gọi thật nào dùng nữa kể từ khi showYoutube() chuyển sang
    // loadDirectFullscreen() (xem ghi chú ở đó) — giữ lại vì hàm không gây
    // hại gì, có thể dọn sau.
    void loadVideo(const QString &videoId, int startSeconds);
    void loadDirect(const QString &videoId);                  // nạp thẳng youtube.com/watch (dùng cho XEM TRƯỚC)
    // Đường nạp CHÍNH cho MÀN CHIẾU ("1 master player thật"): loadDirect() +
    // tự áp JS fullscreenify (fullscreenFitJs()/armFullscreenFitRetry()).
    // OutputWindow::showYoutube() gọi thẳng hàm này (KHÔNG còn loadVideo()).
    void loadDirectFullscreen(const QString &videoId, int startSeconds = 0);
    void browse();                                            // mở youtube.com để duyệt/tìm kiếm
    void blank();                                             // về about:blank (dừng hẳn)
    void play();
    void pause();
    void stopVideo();
    void seek(double seconds);
    void setMuted(bool muted);
    void setVolume(int percent); // 0..100 — tự chọn IFrame API (0-100) hay <video>.volume (0-1)
    // Che đen: QWebEngineView render qua bề mặt composite riêng nên overlay QWidget
    // bên ngoài KHÔNG che chắc được -> tiêm 1 <div> đen vào chính DOM trang.
    void setBlackout(bool on);
    double currentTime() const { return m_cur; }

    // TẠM: đọc lại âm lượng THẬT của player/thẻ <video> (0..1, hoặc -1 nếu chưa có).
    void dbgReadVolume(std::function<void(double)> cb);
    // TẠM: "none" (không có <video>), "paused", "playing"
    void dbgProbe(std::function<void(QString)> cb);
    void dbgBlackout(std::function<void(QString)> cb); // "div:block" / "div:none" / "NO-DIV"
    void dbgVideoRect(std::function<void(QString)> cb); // TẠM: kích thước thật của <video>/canvas sau fit()
    QString dbgCurrentUrl() const; // TẠM (B1): xác nhận m_preview KHÔNG bị playItem() điều hướng đi mất
    bool dbgIsAudible() const; // TẠM: QWebEnginePage::recentlyAudible() — bằng chứng THẬT có đang phát ra tiếng hay không, không suy luận qua DOM
    // TẠM: nối trực tiếp QWebEnginePage::recentlyAudibleChanged(bool) — bắt
    // được TỪNG lần chuyển true/false theo thời gian thực, kể cả trong lúc
    // app đang đóng (đường closeEvent thật), không cần đoán qua polling.
    void dbgConnectAudibleChanged(std::function<void(bool)> cb);
    bool dbgFsRetryActive() const; // TẠM (B3): m_fsRetry có đang chạy không (soi retry dư thừa sau blank())
    int dbgLoadDirectFullscreenCount() const { return m_dbgLoadDirectCount; } // TẠM: đếm số lần loadDirectFullscreen() thật sự chạy (soi loop có bị chặn nhầm không)

signals:
    void stateChanged(int state);            // -1 unstarted,0 ended,1 playing,2 paused,3 buffering,5 cued
    void positionChanged(double cur, double dur);
    void ended();
    void playingChanged(bool playing);
    void seekedByUser(double seconds);       // người dùng tua ngay trong trang youtube.com
    void fellBackToWatchPage();
    void fullscreenFitDone(); // trang watch đã ép toàn màn hình xong (hoặc hết lượt thử)
    void addFromPageRequested(const QString &videoId, const QString &title);
    void pickFromPageRequested(const QString &videoId, const QString &title);

private:
    void runJs(const QString &js);
    void applyBlackoutJs(); // tiêm/ẩn <div>#__hte_blackout_overlay theo m_blackout
    void armWatchdog();
    void fallbackToWatch();
    // JS "ép fullscreen thật" cho trang youtube.com — dùng chung bởi fallbackToWatch()
    // (video chặn nhúng) VÀ loadDirectFullscreen() (POC). Tự lặp lại ~15s vì SPA
    // youtube.com có thể mount player trễ / render lại.
    static QString fullscreenFitJs();
    void armFullscreenFitRetry();

    YtServer *m_server = nullptr;
    QWebEngineProfile *m_profile = nullptr;
    QWebEngineView *m_view = nullptr;
    QWebChannel *m_channel = nullptr;
    YtBridge *m_bridge = nullptr;
    QTimer *m_watchdog = nullptr;
    QTimer *m_fsRetry = nullptr;          // lặp lại tryFullscreenify cho SPA youtube.com
    QTimer *m_volBurst = nullptr;         // đẩy volume vài lần sau khi nạp (YouTube hay tự khôi phục volume từ cookie)
    int m_volBurstLeft = 0;
    QMetaObject::Connection m_fallbackConn;
    QString m_videoId;
    int m_startSeconds = 0;
    int m_lastState = -99;
    double m_cur = 0.0;
    int m_volume = 100;                   // 0..100 — nhớ để áp lại sau mỗi lần nạp video mới
    bool m_volPending = false;            // vừa nạp video -> cần đẩy volume 1 lần khi player sẵn sàng
    bool m_blackout = false;              // che đen — tiêm lại mỗi lần trang tải xong
    bool m_gotBridgeSignal = false;       // đã nhận được tín hiệu nào từ trang bọc chưa
    bool m_fallbackDone = false;
    int m_dbgLoadDirectCount = 0; // TẠM: đếm số lần loadDirectFullscreen() thật sự chạy
};
