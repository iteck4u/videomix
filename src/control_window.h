// Cửa sổ điều khiển chính (thay control.html) — Giai đoạn 3: hướng Video đầy đủ.
#pragma once

#include "cue.h"

#include <QByteArray>
#include <QMainWindow>
#include <QString>
#include <functional>

class AppState;
class AudioPage;
class CueListWidget;
class GoButton;
class ModeSelect;
class OutputWindow;
class PreviewOverlay;
class SeekBar;
class Thumbnailer;
class VideoStage;
class YoutubePanel;
class YtQueuePanel;
class YtServer;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QStackedWidget;

class ControlWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit ControlWindow(QWidget *parent = nullptr);
    ~ControlWindow() override;

    void addFiles(const QStringList &paths);       // dùng cho tham số dòng lệnh / kéo-thả
    void showVideoPage();
    void demoOutput(int screenIndex);              // tiện test
    void showAudioPage(const QStringList &files);  // tiện test hướng Âm thanh
    void testSaveProject(const QString &path);     // tiện test
    void testOpenProject(const QString &path);     // tiện test
    void openProjectFile(const QString &path);     // macOS: bấm đúp file trong Finder (QFileOpenEvent)
    void skipAutoSaveRecovery() { m_skipRecovery = true; } // mở app bằng 1 file -> không hỏi khôi phục
    void showYoutube(const QString &idOrUrl);      // tiện test hướng YouTube
    void runMuteSelfTest();                        // TẠM: tự kiểm tra bug mute/unmute xem trước
    void runAudioDevSelfTest();                    // TẠM: tự kiểm tra chọn card âm thanh Program
    void testAudioPlayFirst();                     // TẠM: phát bài đầu ở trang Âm thanh
    void runAudioSyncTest();                       // TẠM: kiểm tra đồng bộ waveform/thanh tiến trình
    void runAudioFadeTest();                       // TẠM: kiểm tra fade mặc định vs fade riêng
    void runMonitorTest();
    void testOpenCueDialog();
    void runGoSpamTest();
    void runVideoEndTest();                        // TẠM: kiểm tra endBehavior video (override > mặc định)
    void runBlackoutDiag();
    void testBeginAssign();                        // TẠM: mở trạng thái chờ gán phím cho cue 0
    void runYtEndDiag();                           // TẠM: soi vòng lặp stop() khi video YouTube kết thúc
    void runYtVolTest();                           // TẠM: kiểm tra thanh volume hàng chờ YouTube
    void runYtExclTest();                          // TẠM: kiểm tra loại trừ lẫn nhau Video/YouTube ở màn 2
    void runAudioVideoIsolationTest();             // TẠM: phát nhạc KHÔNG được đụng tới hình đang live ở màn 2
    void runImageStaticTest();                     // TẠM: cue ảnh phải TĨNH, không tự next sau 10s mặc định của libVLC
    void runPreviewFloatTest();                    // TẠM: Xem trước không tự mở khi arm + nhớ vị trí/kích thước trong phiên
    void runYtOutputBlackDiag();                   // TẠM: chẩn đoán màn 2 đen khi phát YouTube
    void runYtBlackoutAndMinimizeTest();           // TẠM: Blackout bật/tắt + minimize/restore trong lúc YouTube live ở màn 2
    void runWebviewHotkeyTest();                   // TẠM: hotkey toàn cục phải TẮT khi focus đang ở trong QWebEngineView
    void runYtGrabMonitorPoc();                    // TẠM: POC master-player — loadDirect() + grabWindow() có ra ảnh thật không
    void runCueMenuRaceTest();                     // TẠM (A2): menu chuột phải cue + refresh() đua nhau không được crash
    void runDblClickStutterTest();                 // TẠM (A3): armCue() dồn dập nhiều cue có gây giật UI (I/O nặng) không
    void runCaptureDupNameTest();                  // TẠM (A4): dedupe/fallback DevicePath cho 2 thiết bị capture cùng tên
    void runLiveMonitorTest();                     // TẠM (B1): Live Monitor ra ảnh thật + m_preview không bị chiếm dụng
    void runYtSeekGuardTest();                     // TẠM (B2): setSeeking() chặn syncProgressFromOutput() ghi đè khi đang kéo
    void runYtBlankFsRetryTest();                  // TẠM (B3): blank() phải gỡ m_fallbackConn, không để fsRetry chạy dư trên about:blank
    void runYtEndedSyncTest();                     // TẠM: "hết video" (auto next/loop) phải chạy được khi màn chiếu đang mở (lỗi phát hiện thêm khi tiếp tục refactor B1)
    void runCloseOutputYtTest();                    // TẠM (BUG 1): đóng màn 2 phải dừng SẠCH YouTube đang phát (cả doStop() lẫn closeOutput())
    void runCloseOutputYtNoStopTest();               // TẠM (BUG 1): biến thể cô lập — đóng thẳng, KHÔNG qua doStop() trước
    void runCueLoopScenarioTest();                   // TẠM (BUG 2): Lặp cue video — so sánh chỉ-preview vs preview+màn2
    void runCueNextScenarioTest();                    // TẠM (BUG 2): Kế tiếp cue video — so sánh chỉ-preview vs preview+màn2
    void runControlWindowCloseTest();                  // TẠM (BUG): đóng cửa sổ điều khiển phải đóng theo màn 2 + tự thoát hẳn tiến trình
    void runYtShutdownAudioTest();                      // TẠM: recentlyAudible()/recentlyAudibleChanged() khách quan cho CẢ 2 đường tắt (toggle vs đóng app)
    void runWidescreenFitTest();                        // TẠM: chế độ Widescreen (fitMode=stretch) phải lấp đầy đúng khung, không crop
    void runYtLoopRepeatTest();                    // TẠM: "Lặp" phải lặp được NHIỀU lần (mô phỏng, nhanh/tất định) — không chỉ 1 lần rồi đứng im
    void runYtLoopRealCyclesTest();                // TẠM: giống trên nhưng phát THẬT 1 video ngắn ~19s, theo dõi 80s, không mô phỏng

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;
    // Phím tắt màn chiếu toàn hệ thống (Windows WM_HOTKEY), xem handleOutputHotkey().
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    void dragEnterEvent(class QDragEnterEvent *e) override;
    void dropEvent(class QDropEvent *e) override;
    void closeEvent(class QCloseEvent *e) override;

private slots:
    void chooseFiles();
    void addCaptureCue();
    void clearCues();
    void newProject();
    void openProject();
    void saveProject();
    void saveProjectAs();
    void refreshScreens();
    void toggleOutput();
    void doGo();
    void doStop();
    void toggleBlackout();

private:
    void rebuildCueList();
    void reloadVideoFromState();
    void openPreviewForArmed(); // nút "Xem trước" — mở CHỦ ĐỘNG cho cue đang armed (không tự mở khi chọn cue)
    void updatePlayPauseIcon(); // 1 nút toggle -> icon theo trạng thái thật
    void refreshMonitor();      // Program Monitor (khung + tiêu đề + badge) BÁM nguồn ĐANG LIVE, không theo tab
    void pollLiveMonitorFrame(); // B1: grab màn chiếu -> Live Monitor (m_liveView) trong YtQueuePanel
    void refreshAudioDevices(); // đổ lại danh sách card âm thanh cho Program
    bool doSave(const QString &path);
    void armCue(int index);
    void playCue(int index);
    void moveCue(int index, int delta);
    void deleteCue(int index);
    void editCue(int index);
    void renameCue(int index);
    void beginAssignKey(int index);
    void setVideoGlobalEnd(const QString &v);        // "Khi hết video" mặc định chung
    QString resolveCueEnd(int index) const;          // endBehavior riêng > mặc định chung
    bool handleGlobalKey(class QKeyEvent *e);
    void cancelAssignKey();
    bool handleAssignKey(class QKeyEvent *e);
    void setStatus(const QString &text, bool isError = false);
    bool confirmAction(const QString &title, const QString &text); // hỏi Có/Không (test: luôn Có)
    bool isAnythingLive() const; // video, màn 2 hoặc nhạc đang chạy
    void autoSaveProject();
    void fitToScreen();     // màn nhỏ hơn giao diện (vd MacBook 2015): cuộn được + gợi ý thu nhỏ
    void askScaleToFit();
    class QScrollArea *m_fitScroll = nullptr;
    void loadAppSettings(); // QSettings: màn chiếu, card âm thanh, crossfade, âm lượng, fit, khi hết video
    void saveAppSettings();
    void recoverAutoSave();
    void updateMute();
    void setCueDuration(const QString &id, qint64 ms);
    void probeDurationAsync(const QString &id, const QString &path);

    AppState *m_state = nullptr;
    VideoStage *m_preview = nullptr;
    OutputWindow *m_output = nullptr;
    Thumbnailer *m_thumbs = nullptr;
    CueListWidget *m_cueList = nullptr;
    QStackedWidget *m_stack = nullptr;      // 0 ModeSelect · 1 Video · 2 Âm thanh
    QStackedWidget *m_srcSub = nullptr;     // trong trang Video: 0 Cue · 1 YouTube
    QStackedWidget *m_mainStack = nullptr;  // 0 sân khấu video · 1 khung YouTube
    AudioPage *m_audioPage = nullptr;
    std::function<void(int)> m_switchPage;
    std::function<void(int)> m_setSource;

    YtServer *m_ytServer = nullptr;
    YoutubePanel *m_ytPreview = nullptr;
    YtQueuePanel *m_ytQueuePanel = nullptr;

    PreviewOverlay *m_previewOverlay = nullptr;
    QPushButton *m_previewOpenBtn = nullptr; // "👁 Xem trước" — mở khung xem trước cho cue đang armed

    QComboBox *m_screenBox = nullptr;

    class UpdateChecker *m_updater = nullptr; // kiểm tra bản cập nhật (update_checker.h)
    QComboBox *m_modeBox = nullptr;
    QComboBox *m_audioDevBox = nullptr; // card âm thanh cho Program/màn 2
    QByteArray m_audioDevId;            // id libVLC thiết bị đang chọn ("" = mặc định)
    QPushButton *m_outBtn = nullptr;
    QPushButton *m_showBtn = nullptr;
    GoButton *m_goBtn = nullptr;
    QPushButton *m_ppBtn = nullptr; // 1 nút phát/tạm dừng (toggle theo trạng thái thật)
    QPushButton *m_blackoutBtn = nullptr;
    QPushButton *m_vEndNext = nullptr;  // "Khi hết video" mặc định: ⏭ Kế tiếp
    QPushButton *m_vEndLoop = nullptr;  // 🔁 Lặp
    QPushButton *m_vEndStop = nullptr;  // ⏹ Dừng
    QString m_videoGlobalEnd = QStringLiteral("next");
    QSlider *m_xfade = nullptr;
    QLabel *m_xfadeLbl = nullptr;
    QSlider *m_volume = nullptr;
    SeekBar *m_seek = nullptr; // thanh tiến trình dùng CHUNG style với hướng Âm thanh
    QLabel *m_timeLbl = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_fileLbl = nullptr;
    QLabel *m_infoLbl = nullptr;
    QLabel *m_scrBadge = nullptr;
    QLabel *m_modeBadge = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QString m_cueFilter;
    QString m_globalFit = QStringLiteral("contain");

    void logConsole(const QString &line, const QString &color = QString());

    int m_armed = -1;
    int m_live = -1;
    int m_listeningKey = -1;
    int m_lastGoIndex = -1;    // debounce GO: cue vừa GO
    qint64 m_lastGoMs = 0;     // ... lúc nào (ms)
    bool m_outputOpen = false;
    // Ctrl+Shift+0 tắt màn chiếu, Ctrl+Shift+N (1..9) bật/chuyển màn chiếu sang "Màn N"
    // (đúng số trong ô chọn màn). Bit d = Ctrl+Shift+d đã đăng ký toàn hệ thống.
    int m_outputHotkeyMask = 0;
    void handleOutputHotkey(int digit);
    bool m_blackout = false;
    bool m_ytBrowsing = false; // đang mở trang "Duyệt YouTube" -> monitor hiện webview
    bool m_userScrubbing = false;
    QString m_projectPath;
    bool m_skipRecovery = false; // đã mở 1 file dự án (Finder/menu) -> bỏ hỏi khôi phục bản nháp
    class QTimer *m_autoSaveTimer = nullptr;
    class QTimer *m_liveMonitorTimer = nullptr; // B1: bơm khung hình cho Live Monitor khi YouTube live
    bool m_readyToClose = false; // đóng app: chờ xác nhận THẬT tiếng YouTube ở màn 2 đã tắt trước khi cho thoát hẳn
};
