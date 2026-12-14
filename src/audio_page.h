// Trang hướng Âm thanh: playlist + lưới bài + transport + waveform + phổ tần +
// chọn Card âm thanh. Nhận phím tắt từ ControlWindow qua handleKey().
#pragma once

#include "track.h"

#include <QWidget>

class AppState;
class AudioEngine;
class PlaylistPanel;
class SeekBar;
class SpectrumWidget;
class TrackGridWidget;
class WaveformWidget;
class QAction;
class QActionGroup;
class QComboBox;
class QSpinBox;
class QKeyEvent;
class QLabel;
class QPushButton;
class QSlider;
class QSplitter;
class QEvent;
class QMenu;
class QPoint;
class QToolButton;

class AudioPage : public QWidget
{
    Q_OBJECT
public:
    explicit AudioPage(AppState *state, QWidget *parent = nullptr);

    void addFiles(const QStringList &paths);
    void reloadFromState();         // sau khi mở dự án
    bool handleKey(QKeyEvent *e);   // trả true nếu đã xử lý
    void onPageShown();             // bật/tắt vẽ phổ tần theo trang đang hiện
    void onPageHidden();
    void testPlayFirst();           // TẠM: phát bài đầu (dùng cho --audioplay)
    QString testSyncReport();       // TẠM: kiểm tra waveform & thanh tiến trình không lệch
    QString testFadeReport();       // TẠM: kiểm tra ưu tiên fade riêng > fade mặc định
    bool isLive() const { return m_live >= 0; } // đang phát nhạc
    void loadAppSettings(); // QSettings nhóm "audio"
    void saveAppSettings();

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

signals:
    void status(const QString &text, bool isError);
    void backRequested();

private:
    Playlist *activePlaylist();
    Playlist *livePlaylist(); // playlist ĐANG PHÁT (nullptr nếu không phát)
    void probeTrackDurationAsync(const QString &trackId, const QString &path);
    void refreshAll();
    void armTrack(int i);
    // pl = nullptr -> playlist đang xem. startMs >= 0: phát từ đó (nút Điệp khúc).
    void playTrack(int i, Playlist *pl = nullptr, qint64 startMs = -1);
    void togglePlay();
    void stopPlayback();
    void nextTrack();
    void prevTrack();
    void handleTrackEnd();
    void editTrack(int i);
    void renameTrack(int i);
    void deleteTrack(int i);
    void moveTrack(int i, int d);
    // Kéo thả: chuyển bài `from` của playlist fromId tới trước vị trí `before` của
    // playlist toId (cùng playlist = đổi chỗ). Giữ đúng bài đang phát / đang chọn / sắp chuyển.
    void moveTrackTo(const QString &fromId, int from, const QString &trackId, const QString &toId, int before);
    void setGlobalEnd(const QString &v);
    bool handleAssignKey(QKeyEvent *e);

    // ---------------- Điều khiển một chạm (MC nói, Fade out, Điệp khúc...) ----------------
    // Thứ tự = thứ tự trong menu "Phím điều khiển". Id lưu QSettings: audio/ctlKeys/<id>.
    enum Ctl { CtlMc = 0, CtlFadeOut, CtlChorus, CtlNext, CtlPrev, CtlStop, CtlLoopList, CtlShuffle, CtlCount };
    static QString ctlId(int c);
    static QString ctlDefaultKey(int c);
    QString ctlLabel(int c) const;
    void runCtl(int c);
    bool handleAssignCtlKey(QKeyEvent *e);
    void startAssignCtl(int c);
    void refreshCtlUi();            // chữ phím trên nút + menu
    void showCtlMenu(int c, QWidget *anchor, const QPoint &globalPos);
    void toggleMcTalk();
    void startFadeOut();            // bấm lần 2 trong lúc đang nhỏ dần = hủy, nhạc lên lại
    void jumpToChorus();
    void markChorusHere();
    void clearChorusLive();
    void setLoopList(bool on);
    void setShuffle(bool on);
    int nextIndex(Playlist *pl, int cur);   // bài kế theo Lặp cả list / Trộn; -1 = hết
    void pickShuffleNext(Playlist *pl, int cur);
    void switchTo(int i, Playlist *pl);     // đổi bài bằng tay: có "Chuyển bài" mượt nếu đang phát
    void runPendingSwitch();
    void cancelPending(bool restoreGain);
    QString trackKeyOwner(const QString &key) const; // tên bài đang dùng phím này (mọi playlist)
    // MỘT hàm seek dùng chung cho waveform + thanh tiến trình (không bao giờ lệch).
    void seekAudio(qint64 ms);
    void refreshDeviceBox(); // đổ lại danh sách card, giữ card đang chọn

    void updateCountdown(qint64 posMs, qint64 lenMs); // đồng hồ đỏ: còn lại (-mm:ss) hoặc đã phát
    void toggleCountdownMode();
    void applyTopCompact(bool compact); // màn nhỏ: thu gọn khu sóng nhạc / phổ / đếm ngược
    void initTopSplit();
    void setSizeMode(bool font);        // false = Cỡ ô, true = Cỡ chữ
    void updateSizeLabels();                // đặt chiều cao khu trên lần đầu (nhỏ, hoặc theo lần kéo trước)

    AppState *m_state = nullptr;
    AudioEngine *m_engine = nullptr;
    QSplitter *m_vsplit = nullptr;
    QSlider *m_tileSizeSlider = nullptr; // 1 thanh: cỡ ô HOẶC cỡ chữ (theo m_sizeModeBtn)
    QPushButton *m_sizeModeBtn = nullptr;
    QLabel *m_sizeValueLbl = nullptr;
    bool m_sizeModeFont = false;
    int m_tileWidthVal = 140;
    int m_tileFontPct = 100;      // kéo được giữa khu trên và danh sách nhạc
    QWidget *m_topWrap = nullptr;
    QLabel *m_cdLbl = nullptr;
    QWidget *m_specLogo = nullptr; // logo cạnh nút PHỔ TẦN, chỉ hiện ở kiểu Đồng hồ VU
    bool m_cdElapsed = false;      // true = đồng hồ đỏ hiện thời gian ĐÃ PHÁT; false = còn lại (số âm)
    qint64 m_cdPos = 0, m_cdLen = 0;
    QWidget *m_srKey = nullptr;
    bool m_topCompact = false;
    bool m_vsplitInit = false;
    int m_savedTopH = -1;
    PlaylistPanel *m_playlists = nullptr;
    TrackGridWidget *m_grid = nullptr;
    WaveformWidget *m_wave = nullptr;
    SpectrumWidget *m_spectrum = nullptr;
    QActionGroup *m_specStyleGroup = nullptr; // menu kiểu phổ (bấm chữ PHỔ TẦN)
    QAction *m_specPeakAct = nullptr; // "Giữ đỉnh" trong menu PHỔ TẦN
    // Đổi kiểu phổ tần ở MỘT chỗ: khung phổ, dấu chọn trong menu, "Giữ đỉnh", logo cạnh nút.
    void applySpecStyle(int style);
    QComboBox *m_deviceBox = nullptr;
    QSpinBox *m_specOffset = nullptr; // bù lệch phổ (ms) cho card có độ trễ lớn (Bluetooth)
    QPushButton *m_prevBtn = nullptr;
    QPushButton *m_playBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_nextBtn = nullptr;
    QPushButton *m_muteBtn = nullptr;
    QPushButton *m_endNext = nullptr;
    QPushButton *m_endLoop = nullptr;
    QPushButton *m_endStop = nullptr;
    QSlider *m_vol = nullptr;
    QLabel *m_volPct = nullptr; // "90%" cạnh thanh âm lượng tổng
    QSlider *m_defFadeIn = nullptr;   // Fade mặc định cho playlist (bài chưa chỉnh riêng)
    QSlider *m_defFadeOut = nullptr;
    QLabel *m_defFadeInLbl = nullptr;
    QLabel *m_defFadeOutLbl = nullptr;
    QLabel *m_timeLbl = nullptr;
    SeekBar *m_seekBar = nullptr;
    qint64 m_lenMs = 0; // độ dài bài đang phát — NGUỒN DỮ LIỆU DUY NHẤT cho cả 2 nơi
    bool m_seeking = false;
    QLabel *m_fileName = nullptr;
    QLabel *m_countdown = nullptr;
    QLabel *m_totalDur = nullptr;
    QLabel *m_sampleRate = nullptr;
    QLabel *m_endModeLbl = nullptr;

    QString m_activePlaylistId;
    QString m_livePlaylistId;
    QString m_globalEnd = QStringLiteral("next");
    int m_lastNonZeroVolume = 90;
    int m_armed = -1;
    int m_live = -1;
    int m_listeningKey = -1;

    // Điều khiển một chạm
    QPushButton *m_mcBtn = nullptr;
    QPushButton *m_fadeOutBtn = nullptr;
    QPushButton *m_chorusBtn = nullptr;
    QPushButton *m_loopListBtn = nullptr;
    QPushButton *m_shuffleBtn = nullptr;
    QToolButton *m_ctlKeysBtn = nullptr;
    QComboBox *m_xfadeBox = nullptr;   // "Chuyển bài": ms nhỏ dần khi đổi bài bằng tay (0 = tắt)
    int m_duckPct = 50;                // mức nhạc khi MC nói (thang thanh Âm lượng)
    int m_duckRampMs = 600;
    int m_fadeOutMs = 3000;
    bool m_loopList = false;
    bool m_shuffle = false;
    QStringList m_shufflePlayed;       // id bài đã phát trong vòng trộn hiện tại
    QString m_shuffleNextId;           // bài trộn kế tiếp (đã chọn sẵn, hiện viền "chọn sẵn")
    QStringList m_history;             // id bài đã phát (Bài trước khi đang trộn)
    QString m_ctlKeys[CtlCount];
    int m_listeningCtl = -1;
    enum class Pending { None, StopAfterFade, Switch, ChorusSeek };
    Pending m_pending = Pending::None;
    int m_pendingGen = 0;
    int m_pendingIndex = -1;
    QString m_pendingPlaylistId;
};
