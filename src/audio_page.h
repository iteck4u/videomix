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
    void playTrack(int i, Playlist *pl = nullptr); // pl = nullptr -> playlist đang xem
    void togglePlay();
    void stopPlayback();
    void nextTrack();
    void prevTrack();
    void handleTrackEnd();
    void editTrack(int i);
    void renameTrack(int i);
    void deleteTrack(int i);
    void moveTrack(int i, int d);
    void setGlobalEnd(const QString &v);
    bool handleAssignKey(QKeyEvent *e);
    // MỘT hàm seek dùng chung cho waveform + thanh tiến trình (không bao giờ lệch).
    void seekAudio(qint64 ms);
    void refreshDeviceBox(); // đổ lại danh sách card, giữ card đang chọn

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
};
