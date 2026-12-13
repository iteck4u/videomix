#include "control_window.h"
#include "update_checker.h"
#include "theme.h"

#include "about_dialog.h"
#include "help_dialog.h"
#include "app_state.h"
#include "audio_page.h"
#include "cue_list_widget.h"
#include "capture_device.h"
#include "capture_device_dialog.h"
#include "cue_settings_dialog.h"
#include "preview_overlay.h"
#include "go_button.h"
#include "media_engine.h"
#include "mode_select.h"
#include "output_window.h"
#include "thumbnailer.h"
#include "video_stage.h"

#include "project_io.h"
#include "seek_bar.h"
#include "stage_compositor.h"
#include "app_icons.h"
#include "yt_profile.h"
#include "yt_queue_panel.h"
#include "yt_server.h"
#include "yt_util.h"
#include "youtube_panel.h"

#include <QWebEngineProfile>
#include <QWebEngineView>

#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include "vi_input.h"
#include "platform.h"
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QActionGroup>
#include <QMessageBox>
#include <QScrollArea>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QDebug>
#include <QImage>
#include <QPixmap>
#include <QScreen>
#include <cmath>
#include <QWindow>
#include <QSlider>
#include <QDateTime>
#include <QTextStream>
#include <QGridLayout>
#include <QPointer>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QSplitter>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QSignalBlocker>
#include <QThreadPool>
#include <QTime>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

#include <vlc/vlc.h>

// HTE_APP_VERSION do CMake định nghĩa (target_compile_definitions) — fallback
// này chỉ để IDE/lint không báo lỗi khi phân tích ngoài hệ build.
#ifndef HTE_APP_VERSION
#define HTE_APP_VERSION "0.0.0-dev"
#endif

static const QSet<QString> kReservedKeys = {
    "S", "F", "B", "Up", "Down", "Escape", "Backspace", "Delete", "Space"};

static QString fmtT(qint64 ms)
{
    if (ms <= 0)
        return QStringLiteral("0:00");
    const QTime t = QTime(0, 0).addMSecs(int(ms));
    return t.hour() > 0 ? t.toString("h:mm:ss") : t.toString("m:ss");
}

// Tên chuẩn hoá của phím để so khớp hotkey.
static QString keyName(QKeyEvent *e)
{
    const int k = e->key();
    if (k >= Qt::Key_F1 && k <= Qt::Key_F12)
        return QStringLiteral("F%1").arg(k - Qt::Key_F1 + 1);
    if (k == Qt::Key_Space)
        return QStringLiteral("Space");
    if (k == Qt::Key_Up)
        return QStringLiteral("Up");
    if (k == Qt::Key_Down)
        return QStringLiteral("Down");
    if (k == Qt::Key_Escape)
        return QStringLiteral("Escape");
    if (k == Qt::Key_Backspace)
        return QStringLiteral("Backspace");
    if (k == Qt::Key_Delete)
        return QStringLiteral("Delete");
    const QString t = e->text().trimmed().toUpper();
    if (t.size() == 1 && (t[0].isLetterOrNumber()))
        return t;
    return QString();
}

static bool isAssignable(const QString &name)
{
    if (name.isEmpty())
        return false;
    if (name.size() == 1 && name[0].isLetterOrNumber())
        return true;
    return name.startsWith('F') && name.mid(1).toInt() >= 1 && name.mid(1).toInt() <= 12;
}

// Chạy chẩn đoán/test (--test*, *diag, *test, *poc, --ytexcl): KHÔNG được đụng
// bản tự lưu của người dùng — trước đây mỗi lần test đóng app lại ghi đè
// project-autosave.phatnhac bằng dữ liệu test, lần mở app thật sau đó hỏi
// "khôi phục" dữ liệu test thay cho dự án thật.
static bool isDiagnosticRun()
{
    static const bool diag = []() {
        const QStringList args = QCoreApplication::arguments();
        for (int i = 1; i < args.size(); ++i) {
            const QString &a = args[i];
            if (a.startsWith(QLatin1String("--test")) || a.endsWith(QLatin1String("diag"))
                || a.endsWith(QLatin1String("test")) || a.endsWith(QLatin1String("poc"))
                || a == QLatin1String("--ytexcl"))
                return true;
        }
        return false;
    }();
    return diag;
}

static QString autoSaveCachePath()
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return appData.isEmpty() ? QString() : QDir(appData).filePath("project-autosave.phatnhac");
}

static bool isAutoSaveCachePath(const QString &path)
{
    return !path.isEmpty() && QFileInfo(path).absoluteFilePath() == autoSaveCachePath();
}

static bool hasProjectContent(const AppState &state)
{
    if (!state.cues.isEmpty() || !state.ytQueue.isEmpty() || state.playlists.size() > 1)
        return true;
    for (const Playlist &playlist : state.playlists) {
        if (!playlist.tracks.isEmpty() || playlist.name != QStringLiteral("Danh sách 1"))
            return true;
    }
    return false;
}

static QString clearAutoSaveCache()
{
    // Chạy test/chẩn đoán: không ghi (autoSaveProject) và cũng KHÔNG xóa bản tự
    // lưu thật của người dùng — vd test mở 1 .phatnhac sẽ đi qua nhánh xóa này.
    if (isDiagnosticRun())
        return QString();
    const QString path = autoSaveCachePath();
    if (path.isEmpty() || !QFile::exists(path) || QFile::remove(path))
        return QString();
    return QString("Không xóa được bản tự lưu tạm: %1").arg(path);
}

ControlWindow::ControlWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle("HTE ProPlayer  v" HTE_APP_VERSION);
    const QRect available = QGuiApplication::primaryScreen()
                                ? QGuiApplication::primaryScreen()->availableGeometry()
                                : QRect(0, 0, 1240, 780);
    resize(qMin(1240, available.width() * 95 / 100),
           qMin(780, available.height() * 90 / 100));

    m_state = new AppState(this);
    m_ytServer = new YtServer(this);
    if (!m_ytServer->listen())
        qWarning("YtServer: khong mo duoc cong noi bo");
    QWebEngineProfile *ytProf = hteYoutubeProfile();

    m_stack = new QStackedWidget;
    setCentralWidget(m_stack);

    // =========================== Trang 0: chọn hướng ======================
    auto *mode = new ModeSelect;
    m_stack->addWidget(mode);

    // =========================== Trang 1: hướng Video =====================
    auto *videoDash = new QWidget;
    auto *dashLay = new QHBoxLayout(videoDash);
    dashLay->setContentsMargins(0, 0, 0, 0);
    dashLay->setSpacing(0);

    // ---- Cột trái: bảng cue ----
    auto *cuePanel = new QWidget;
    cuePanel->setObjectName("cuePanel");
    cuePanel->setMinimumWidth(220);
    auto *cpv = new QVBoxLayout(cuePanel);
    cpv->setContentsMargins(0, 0, 0, 0);
    cpv->setSpacing(0);

    auto *brandRow = new QHBoxLayout;
    brandRow->setContentsMargins(theme::kSp12, theme::kSp12, theme::kSp8, theme::kSp8);
    auto *brand = new QLabel("HTE ProPlayer");
    brand->setObjectName("brandMark");
    auto *backBtn = new QPushButton("Đổi hướng");
    backBtn->setObjectName("ghostBtn");
    setUiIcon(backBtn, "arrow-left");
    brandRow->addWidget(brand);
    brandRow->addStretch();
    brandRow->addWidget(backBtn);
    cpv->addLayout(brandRow);

    auto *srcTabRow = new QHBoxLayout;
    srcTabRow->setContentsMargins(theme::kSp8, 0, theme::kSp8, 0);
    srcTabRow->setSpacing(theme::kSp4); // 2 tab dinh lien nhau (gach duoi), khong phai 2 nut roi
    auto *tabCue = new QPushButton("Cue video");
    auto *tabYt = new QPushButton("YouTube");
    setUiIcon(tabCue, "clapperboard");
    setUiIcon(tabYt, "tv");
    for (auto *b : {tabCue, tabYt}) {
        b->setObjectName("srcTab");
        b->setCheckable(true);
    }
    tabCue->setChecked(true);
    srcTabRow->addWidget(tabCue);
    srcTabRow->addWidget(tabYt);
    cpv->addLayout(srcTabRow);

    m_srcSub = new QStackedWidget;
    // -- sub 0: danh sách cue --
    auto *cueSub = new QWidget;
    auto *csv = new QVBoxLayout(cueSub);
    csv->setContentsMargins(0, 0, 0, 0);
    csv->setSpacing(0);

    // Lọc theo loại (Tất cả / Video / Ảnh / Nhạc)
    auto *filterRow = new QHBoxLayout;
    filterRow->setContentsMargins(theme::kSp8, theme::kSp8, theme::kSp8, theme::kSp8);
    filterRow->setSpacing(theme::kSp8);
    struct { const char *label; const char *type; } cats[] = {
        {"Tất cả", ""}, {"Video", "video"}, {"Ảnh", "image"}, {"Nhạc", "audio"}};
    // QButtonGroup loại trừ: Qt tự lo việc bỏ chọn nút cũ khi bấm nút mới, khỏi
    // tự loop (bản trước capture vector nút theo giá trị KHI NÓ CHƯA ĐỦ 4 phần tử
    // -> handler của "Video"/"Tất cả" không biết các nút sau nên không bỏ chọn
    // được -> nhìn như bị kẹt ở "Nhạc").
    auto *catGroup = new QButtonGroup(this);
    catGroup->setExclusive(true);
    for (auto &cat : cats) {
        auto *b = new QPushButton(cat.label);
        b->setObjectName("catBtn");
        b->setCheckable(true);
        catGroup->addButton(b);
        const QString type = QString::fromUtf8(cat.type);
        connect(b, &QPushButton::clicked, this, [this, type]() {
            m_cueFilter = type;      // "" = tất cả · "video" · "image" · "audio"
            rebuildCueList();        // chỉ ẩn/hiện, KHÔNG xóa cue khỏi m_state->cues
        });
        if (type.isEmpty())
            b->setChecked(true);     // "Tất cả" là mặc định
        filterRow->addWidget(b);
    }
    csv->addLayout(filterRow);

    m_cueList = new CueListWidget;
    csv->addWidget(m_cueList, 1);
    auto *addRow = new QHBoxLayout;
    addRow->setContentsMargins(theme::kSp8, theme::kSp8, theme::kSp8, theme::kSp8);
    addRow->setSpacing(theme::kSp8);
    auto *addBtn = new QPushButton("Thêm media");
    addBtn->setObjectName("primaryBtn");
    setUiIcon(addBtn, "file-plus");
    auto *clearBtn = new QPushButton("Xóa");
    clearBtn->setObjectName("dangerBtn");
    setUiIcon(clearBtn, "trash");
    addRow->addWidget(addBtn, 1);
    addRow->addWidget(clearBtn);
    csv->addLayout(addRow);

    auto *addCapBtn = new QPushButton("Nguồn Capture (card thu hình)");
    addCapBtn->setObjectName("ghostBtn");
    setUiIcon(addCapBtn, "video");
    addCapBtn->setToolTip("Thêm nguồn sống từ card thu hình USB/UVC");
    auto *capRow = new QHBoxLayout;
    capRow->setContentsMargins(theme::kSp8, 0, theme::kSp8, theme::kSp12);
    capRow->addWidget(addCapBtn);
    csv->addLayout(capRow);
    connect(addCapBtn, &QPushButton::clicked, this, &ControlWindow::addCaptureCue);
    m_srcSub->addWidget(cueSub);
    // -- sub 1: hàng chờ YouTube (YtQueuePanel gắn vào sau khi có m_ytPreview) --
    auto *ytSub = new QWidget;
    auto *ysv = new QVBoxLayout(ytSub);
    ysv->setContentsMargins(0, 0, 0, 0);
    m_srcSub->addWidget(ytSub);
    cpv->addWidget(m_srcSub, 1);
    // ---- Cột phải: top bar + sân khấu + transport + log ----
    auto *mainCol = new QWidget;
    auto *mcv = new QVBoxLayout(mainCol);
    mcv->setContentsMargins(0, 0, 0, 0);
    mcv->setSpacing(0);

    // === Top bar (SHOW · MODE · NDI · MÀN 2) ===
    auto *topBar = new QWidget;
    topBar->setObjectName("topBar");
    auto *tbh = new QHBoxLayout(topBar);
    tbh->setContentsMargins(theme::kSp12, theme::kSp8, theme::kSp12, theme::kSp8);
    tbh->setSpacing(theme::kSp8);
    m_showBtn = new QPushButton("SHOW");
    m_showBtn->setObjectName("showBtn");
    setUiIcon(m_showBtn, "eye");
    m_showBtn->setCheckable(true);
    m_showBtn->setChecked(true);
    m_showBtn->setToolTip("Hiện / che nội dung ra màn chiếu (Blackout)");
    tbh->addWidget(m_showBtn);
    tbh->addSpacing(6);
    m_previewOpenBtn = new QPushButton("Xem trước");
    m_previewOpenBtn->setObjectName("showBtn");
    setUiIcon(m_previewOpenBtn, "eye");
    m_previewOpenBtn->setToolTip("Mở khung XEM TRƯỚC nổi cho cue đang chọn (không tự mở khi chọn cue)");
    connect(m_previewOpenBtn, &QPushButton::clicked, this, &ControlWindow::openPreviewForArmed);
    tbh->addWidget(m_previewOpenBtn);
    tbh->addSpacing(6);
    tbh->addWidget(new QLabel("Chế độ"));
    m_modeBox = new QComboBox;
    m_modeBox->addItems({"Vừa khung hình", "Lấp đầy & crop", "Widescreen (giãn hình, không crop)"});
    m_modeBox->setToolTip("Widescreen: kéo giãn ảnh/video lấp đầy toàn bộ khung, không crop mất mép,\n"
                          "nhưng có thể làm hình bị méo (co giãn không đều tỉ lệ gốc).");
    m_modeBox->setMinimumWidth(120);
    tbh->addWidget(m_modeBox);
    tbh->addStretch();
    auto *helpBtn = new QPushButton("Hướng dẫn");
    helpBtn->setObjectName("ghostBtn");
    setUiIcon(helpBtn, "circle-question-mark");
    helpBtn->setToolTip("Xem hướng dẫn sử dụng giao diện Video");
    connect(helpBtn, &QPushButton::clicked, this,
            [this]() { showHelp(this, "Hướng dẫn — Video", helpHtmlVideo()); });
    tbh->addWidget(helpBtn);
    auto *ndiBtn = new QPushButton("NDI");
    ndiBtn->setEnabled(false);
    ndiBtn->setToolTip("Xuất NDI — cần NDI SDK, bổ sung sau");
    tbh->addWidget(ndiBtn);
    tbh->addSpacing(4);
    tbh->addWidget(new QLabel("Màn 2:"));
    m_screenBox = new QComboBox;
    m_screenBox->setSizeAdjustPolicy(QComboBox::AdjustToContents); // không cắt "Màn N — WxH"
    tbh->addWidget(m_screenBox);
    m_outBtn = new QPushButton("MÀN 2 : TẮT");
    m_outBtn->setObjectName("out2Btn");
    setUiIcon(m_outBtn, "monitor-up");
    m_outBtn->setCheckable(true);
    tbh->addWidget(m_outBtn);
    mcv->addWidget(topBar);

    // === Tên file phía trên khung xem trước ===
    m_fileLbl = new QLabel("— chưa có nội dung —");
    m_fileLbl->setObjectName("fileLbl");
    m_fileLbl->setAlignment(Qt::AlignCenter);
    mcv->addWidget(m_fileLbl);

    // === Khung xem trước + nhãn góc ===
    auto *stageHost = new QWidget;
    stageHost->setObjectName("stageHost");
    auto *shg = new QGridLayout(stageHost);
    shg->setContentsMargins(10, 6, 10, 6);
    m_mainStack = new QStackedWidget;

    auto *videoWrap = new QWidget;
    auto *vwg = new QGridLayout(videoWrap);
    vwg->setContentsMargins(0, 0, 0, 0);
    m_preview = new VideoStage(nullptr, videoWrap);
    vwg->addWidget(m_preview, 0, 0);
    m_scrBadge = new QLabel("XEM TRƯỚC");
    m_scrBadge->setObjectName("cornerBadge");
    m_modeBadge = new QLabel("CANVAS");
    m_modeBadge->setObjectName("cornerBadge");
    vwg->addWidget(m_scrBadge, 0, 0, Qt::AlignTop | Qt::AlignLeft);
    vwg->addWidget(m_modeBadge, 0, 0, Qt::AlignBottom | Qt::AlignLeft);
    m_mainStack->addWidget(videoWrap);

    // Overlay XEM TRƯỚC (kiểu Preview/Program) — cửa sổ NỔI, con của cả trang Video
    // (videoDash = cuePanel + mainCol) chứ không phải chỉ videoWrap, để kéo/thả được
    // ra khắp trang (đè lên danh sách cue, transport...), không giới hạn trong khung
    // sân khấu. KHÔNG tự mở khi chọn/armed cue — chỉ mở khi bấm nút "👁 Xem trước".
    m_previewOverlay = new PreviewOverlay(MediaEngine::sharedInstance(), videoDash);
    m_previewOverlay->hide();
    // ✕ chỉ ĐÓNG khung xem trước hiện tại (đã dừng engine trong closeOverlay).
    // Chọn cue khác hoặc bấm lại "👁 Xem trước" sau đó vẫn mở lại bình thường.
    connect(m_previewOverlay, &PreviewOverlay::closed, this,
            [this]() { setStatus("Đã đóng khung xem trước."); });

    m_ytPreview = new YoutubePanel(m_ytServer, ytProf, this);
    m_ytPreview->setObjectName("ytPreview");
    m_mainStack->addWidget(m_ytPreview);
    m_ytQueuePanel = new YtQueuePanel(m_state, m_ytPreview, this);
    ysv->addWidget(m_ytQueuePanel);

    // B1: Live Monitor — grab màn chiếu định kỳ, bơm vào YtQueuePanel qua
    // setLiveFrame(). ~12fps đủ mượt cho 1 khung nhỏ theo dõi, tự bỏ qua khi
    // không cần (màn chiếu chưa mở hoặc chưa có bài YouTube nào live) thay vì
    // canh start/stop timer ở từng nơi setOutputOpen()/liveChanged được gọi.
    m_liveMonitorTimer = new QTimer(this);
    m_liveMonitorTimer->setInterval(80);
    connect(m_liveMonitorTimer, &QTimer::timeout, this, &ControlWindow::pollLiveMonitorFrame);
    m_liveMonitorTimer->start();
    shg->addWidget(m_mainStack, 0, 0);
    mcv->addWidget(stageHost, 1);

    // === Dòng thông tin video ===
    m_infoLbl = new QLabel("—");
    m_infoLbl->setObjectName("mono");
    m_infoLbl->setAlignment(Qt::AlignCenter);
    mcv->addWidget(m_infoLbl);

    // === Thanh transport ===
    auto *transport = new QWidget;
    transport->setObjectName("transportBar");
    auto *tv = new QVBoxLayout(transport);
    tv->setContentsMargins(theme::kSp16, theme::kSp8, theme::kSp16, theme::kSp8);
    tv->setSpacing(theme::kSp8);

    auto *tl = new QHBoxLayout;
    m_seek = new SeekBar; // gradient + chấm tròn kéo được — CÙNG style thanh Âm thanh
    m_timeLbl = new QLabel("0:00 / 0:00");
    m_timeLbl->setObjectName("mono");
    m_timeLbl->setMinimumWidth(96);
    m_timeLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    tl->addWidget(m_seek, 1);
    tl->addWidget(m_timeLbl);
    tv->addLayout(tl);

    auto *cr = new QHBoxLayout;
    cr->setSpacing(theme::kSp8);
    auto *slidePrev = new QPushButton("CUE");
    setUiIcon(slidePrev, "skip-back");
    // 1 nút phát/tạm dừng dạng toggle (thay 2 nút PHÁT + DỪNG cũ) — icon tự đổi
    // theo TRẠNG THÁI THẬT của player.
    m_ppBtn = new QPushButton("PHÁT");
    m_ppBtn->setObjectName("playBtn");
    setUiIcon(m_ppBtn, "play");
    auto *stopBtn = new QPushButton("STOP");
    stopBtn->setObjectName("stopBtn");
    setUiIcon(stopBtn, "square");
    auto *slideNext = new QPushButton("CUE");
    setUiIcon(slideNext, "skip-forward");
    m_blackoutBtn = new QPushButton;
    m_blackoutBtn->setObjectName("tbtn");
    m_blackoutBtn->setCheckable(true);
    setUiIcon(m_blackoutBtn, "eye-off", 18);
    m_blackoutBtn->setToolTip("Che / hiện nội dung");
    m_blackoutBtn->setAccessibleName("Che / hiện nội dung");
    cr->addWidget(slidePrev);
    cr->addWidget(m_ppBtn);
    cr->addWidget(stopBtn);
    cr->addWidget(slideNext);
    cr->addSpacing(theme::kSp8);
    cr->addWidget(m_blackoutBtn);
    cr->addSpacing(theme::kSp8);
    m_goBtn = new GoButton;
    cr->addWidget(m_goBtn);
    cr->addStretch();

    // 4 nhom cai dat xep LUOI 2x2 ben phai GO (truoc day 1 hang dai ~1100px ->
    // cot phai qua rong, ep cot cue ve muc toi thieu o man nho; nhan CROSSFADE bi cat).
    //   [CROSSFADE   ] [AM LUONG     ]
    //   [KHI HET VIDEO] [CARD AM THANH]
    auto *settingsGrid = new QGridLayout;
    settingsGrid->setContentsMargins(0, 0, 0, 0);
    settingsGrid->setHorizontalSpacing(theme::kSp16);
    settingsGrid->setVerticalSpacing(theme::kSp8);

    auto sliderGroup = [](const QString &lbl, QSlider *s, QLabel *val) {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(theme::kSp4);
        auto *h = new QHBoxLayout;
        auto *l = new QLabel(lbl);
        l->setObjectName("sectionLabel");
        h->addWidget(l);
        h->addStretch();
        if (val) {
            val->setObjectName("dimLabel");
            h->addWidget(val);
        }
        v->addLayout(h);
        v->addWidget(s);
        w->setMinimumWidth(140);
        return w;
    };
    m_xfade = new QSlider(Qt::Horizontal);
    m_xfade->setRange(0, 50);
    m_xfade->setValue(15);
    m_xfadeLbl = new QLabel("1.5s");
    m_volume = new QSlider(Qt::Horizontal);
    m_volume->setRange(0, 100);
    m_volume->setValue(80);
    settingsGrid->addWidget(sliderGroup("CROSSFADE", m_xfade, m_xfadeLbl), 0, 0);
    settingsGrid->addWidget(sliderGroup("ÂM LƯỢNG", m_volume, nullptr), 0, 1);

    // --- "Khi hết video" MẶC ĐỊNH chung (3 nút icon, như hướng Âm thanh) ---
    {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(theme::kSp4);
        auto *cap = new QLabel("KHI HẾT VIDEO");
        cap->setObjectName("sectionLabel");
        v->addWidget(cap);
        auto *h = new QHBoxLayout;
        h->setSpacing(theme::kSp8);
        // Match the audio end-of-track controls and let each button size to its content.
        m_vEndNext = new QPushButton("Kế tiếp");
        m_vEndLoop = new QPushButton("Lặp");
        m_vEndStop = new QPushButton("Dừng");
        setUiIcon(m_vEndNext, "skip-forward", 16);
        setUiIcon(m_vEndLoop, "refresh-cw", 16);
        setUiIcon(m_vEndStop, "square", 16);
        for (auto *b : {m_vEndNext, m_vEndLoop, m_vEndStop}) {
            b->setCheckable(true);
            h->addWidget(b);
        }
        v->addLayout(h);
        settingsGrid->addWidget(w, 1, 0);
    }
    connect(m_vEndNext, &QPushButton::clicked, this, [this]() { setVideoGlobalEnd("next"); });
    connect(m_vEndLoop, &QPushButton::clicked, this, [this]() { setVideoGlobalEnd("loop"); });
    connect(m_vEndStop, &QPushButton::clicked, this, [this]() { setVideoGlobalEnd("stop"); });

    // --- Card âm thanh (audio output device) cho Program / màn 2 ---
    auto *audioCol = new QWidget;
    {
        auto *v = new QVBoxLayout(audioCol);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(theme::kSp4);
        auto *cap = new QLabel("CARD ÂM THANH");
        cap->setObjectName("sectionLabel");
        v->addWidget(cap);
        auto *h = new QHBoxLayout;
        h->setSpacing(theme::kSp8);
        m_audioDevBox = new QComboBox;
        m_audioDevBox->setMinimumWidth(100);
        m_audioDevBox->setToolTip("Thiết bị phát tiếng cho Program / màn 2");
        auto *refBtn = new QPushButton;
        refBtn->setObjectName("ghostBtn");
        refBtn->setFixedWidth(theme::kControlH);
        refBtn->setAccessibleName("Làm mới thiết bị âm thanh");
        setUiIcon(refBtn, "refresh-cw", 16);
        refBtn->setToolTip("Làm mới danh sách thiết bị âm thanh");
        connect(refBtn, &QPushButton::clicked, this, [this]() { refreshAudioDevices(); });
        h->addWidget(m_audioDevBox, 1);
        h->addWidget(refBtn);
        v->addLayout(h);
        audioCol->setMinimumWidth(160);
    }
    settingsGrid->addWidget(audioCol, 1, 1);
    cr->addLayout(settingsGrid);
    connect(m_audioDevBox, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        m_audioDevId = m_audioDevBox->currentData().toByteArray();
        m_preview->setAudioOutputDevice(m_audioDevId);
        if (m_outputOpen)
            m_output->setAudioOutputDevice(m_audioDevId);
        logConsole("Card âm thanh: " + m_audioDevBox->currentText(), theme::hex(theme::C::success));
    });

    tv->addLayout(cr);

    m_status = new QLabel("Sẵn sàng.");
    m_status->setObjectName("statusLabel");
    m_status->setWordWrap(true);
    tv->addWidget(m_status);

    m_log = new QPlainTextEdit;
    m_log->setObjectName("logConsole");
    m_log->setReadOnly(true);
    m_log->setFixedHeight(86);
    m_log->setFrameShape(QFrame::NoFrame);
    tv->addWidget(m_log);

    mcv->addWidget(transport);
    auto *videoColumns = new QSplitter(Qt::Horizontal, videoDash);
    videoColumns->setChildrenCollapsible(false);
    videoColumns->setHandleWidth(12);
    videoColumns->addWidget(cuePanel);
    videoColumns->addWidget(mainCol);
    videoColumns->setStretchFactor(1, 1);
    videoColumns->setSizes({360, 880});
    videoColumns->handle(1)->setToolTip("Kéo để thay đổi độ rộng cột");
    dashLay->addWidget(videoColumns);
    m_stack->addWidget(videoDash);

    logConsole("HTE ProPlayer sẵn sàng.", theme::hex(theme::C::success));

    // --- wiring top bar / transport mới ---
    connect(m_showBtn, &QPushButton::toggled, this, [this](bool on) {
        if (m_blackout == on) { // đang che mà bật SHOW, hoặc ngược lại
            m_blackout = !on;
            m_blackoutBtn->setChecked(m_blackout);
            m_preview->setBlackout(m_blackout);
            m_ytPreview->setBlackout(m_blackout);
            if (m_outputOpen)
                m_output->setBlackout(m_blackout);
        }
        m_showBtn->setText(on ? "SHOW" : "BLACKOUT");
        setUiIcon(m_showBtn, on ? "eye" : "eye-off");
    });
    connect(m_modeBox, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        m_globalFit = i == 1 ? QStringLiteral("cover") : i == 2 ? QStringLiteral("stretch")
                                                                : QStringLiteral("contain");
        m_modeBadge->setText(i == 1 ? "LẤP ĐẦY" : i == 2 ? "WIDESCREEN" : "CANVAS");
        if (m_live >= 0 && m_live < m_state->cues.size()) {
            Cue c = m_state->cues[m_live];
            c.fitMode = m_globalFit;
            // m_state->cues[i].loop không tự cập nhật khi theo mặc định chung -> resolve
            // lại, nếu không đổi fit mode giữa chừng sẽ vô tình TẮT loop đang chạy.
            c.loop = (resolveCueEnd(m_live) == QLatin1String("loop"));
            m_preview->applyLiveGeometry(c);
            if (m_outputOpen)
                m_output->applyLiveGeometry(c);
        }
    });
    // Thanh điều khiển DUY NHẤT: khi đang ở tab YouTube thì các nút này lái hàng
    // chờ YouTube; ngược lại lái cue-video như cũ.
    auto onYt = [this]() { return m_srcSub && m_srcSub->currentIndex() == 1; };
    connect(slidePrev, &QPushButton::clicked, this, [this, onYt]() {
        if (onYt()) { m_ytQueuePanel->uiPrev(); return; }
        if (!m_state->cues.isEmpty())
            armCue(qMax(0, (m_live < 0 ? m_armed : m_live) - 1));
    });
    connect(slideNext, &QPushButton::clicked, this, [this, onYt]() {
        if (onYt()) { m_ytQueuePanel->uiNext(); return; }
        if (!m_state->cues.isEmpty())
            armCue(qMin(int(m_state->cues.size()) - 1, (m_live < 0 ? m_armed : m_live) + 1));
    });
    // Nút toggle phát/tạm dừng — TÁI SỬ DỤNG đúng setLivePaused() (fix bug 2 tiếng).
    connect(m_ppBtn, &QPushButton::clicked, this, [this, onYt]() {
        if (onYt()) { m_ytQueuePanel->uiGo(); return; }
        if (m_live < 0) {
            doGo(); // chưa có gì đang phát -> coi như GO cue đang chọn
            return;
        }
        const bool nowPlaying = m_preview->isLivePlaying(); // trạng thái THẬT
        m_preview->setLivePaused(nowPlaying);               // đang phát -> dừng; đang dừng -> phát
        if (m_outputOpen)
            m_output->setLivePaused(nowPlaying);
        logConsole(nowPlaying ? "Tạm dừng." : "Phát tiếp.", nowPlaying ? theme::hex(theme::C::warn) : theme::hex(theme::C::success));
        updatePlayPauseIcon();
    });
    // Icon bám TRẠNG THÁI THẬT: player tự dừng (hết file / lỗi) -> tự về ▶.
    connect(m_preview, &VideoStage::livePlayingChanged, this,
            [this](bool) { updatePlayPauseIcon(); });
    connect(stopBtn, &QPushButton::clicked, this, [this, onYt]() {
        if (onYt()) { m_ytQueuePanel->uiStop(); return; }
        doStop();
    });

    // =========================== Trang 2: hướng Âm thanh ==================
    m_audioPage = new AudioPage(m_state, this);
    m_stack->addWidget(m_audioPage);
    connect(m_audioPage, &AudioPage::status, this, &ControlWindow::setStatus);
    connect(m_audioPage, &AudioPage::backRequested, this, [this]() { m_switchPage(0); });

    // =========================== Điều hướng ==============================
    m_switchPage = [this](int idx) {
        if (idx != 1)
            cancelAssignKey(); // rời trang Video -> hủy chờ gán phím (như đổi tab nguồn)
        m_stack->setCurrentIndex(idx);
        if (idx == 2)
            m_audioPage->onPageShown();
        else
            m_audioPage->onPageHidden();
    };
    m_setSource = [this, tabCue, tabYt](int s) {
        // CHỈ đổi danh sách bên trái. Program Monitor (khung phải + tiêu đề + thanh
        // tiến trình) KHÔNG đổi theo tab — nó luôn bám nguồn ĐANG LIVE (xem
        // refreshMonitor). Chuyển tab chỉ để duyệt/thêm bài.
        tabCue->setChecked(s == 0);
        tabYt->setChecked(s == 1);
        m_srcSub->setCurrentIndex(s);
        // Đang chờ gán phím cho cue mà rời danh sách cue -> hủy chờ. Trước đây
        // chế độ chờ treo ngầm: phím bấm ở tab YouTube đi vào hàng chờ YouTube
        // (không gán, không hủy được), viền đứt nét vẫn còn khi quay lại.
        if (s != 0)
            cancelAssignKey();
        if (s == 1) {
            m_ytPreview->setVolume(m_volume->value()); // áp âm lượng hiện tại cho YouTube
            if (m_outputOpen)
                m_output->setYoutubeVolume(m_volume->value());
        } else {
            m_ytBrowsing = false; // rời tab YouTube -> kết thúc chế độ "đang duyệt"
        }
        m_ytQueuePanel->emitState();
        refreshMonitor();
    };
    connect(mode, &ModeSelect::pickVideo, this, [this]() { m_switchPage(1); });
    connect(mode, &ModeSelect::pickAudio, this, [this]() { m_switchPage(2); });
    connect(backBtn, &QPushButton::clicked, this, [this]() { m_switchPage(0); });
    connect(tabCue, &QPushButton::clicked, this, [this]() { m_setSource(0); });
    connect(tabYt, &QPushButton::clicked, this, [this]() { m_setSource(1); });

    // ----- Wiring YouTube (hàng chờ) -----
    connect(m_ytPreview, &YoutubePanel::fellBackToWatchPage, this,
            [this]() { setStatus("YouTube: video bị chặn nhúng — đã chuyển sang trang xem thật.", false); });
    connect(m_ytQueuePanel, &YtQueuePanel::status, this, &ControlWindow::setStatus);
    // Hàng chờ ra lệnh cho MÀN CHIẾU:
    connect(m_ytQueuePanel, &YtQueuePanel::airLoad, this, [this](const QString &vid, int startSec) {
        if (m_outputOpen)
            m_output->showYoutube(vid, startSec);
    });
    connect(m_ytQueuePanel, &YtQueuePanel::airStop, this, [this]() {
        if (m_outputOpen)
            m_output->hideYoutube();
    });
    connect(m_ytQueuePanel, &YtQueuePanel::airSeek, this, [this](double s) {
        if (m_outputOpen)
            m_output->seekYoutube(s);
    });
    connect(m_ytQueuePanel, &YtQueuePanel::airPlay, this, [this]() {
        if (m_outputOpen)
            m_output->playYoutube();
    });
    connect(m_ytQueuePanel, &YtQueuePanel::airPause, this, [this]() {
        if (m_outputOpen)
            m_output->pauseYoutube();
    });
    // Thanh tiến trình + nhãn giờ CHỈ bám YouTube khi YouTube LÀ nguồn đang live
    // (không phụ thuộc tab). Nguồn cue-video thì do VideoStage::positionChanged lo.
    connect(m_ytQueuePanel, &YtQueuePanel::progress, this, [this](double cur, double dur) {
        if (!m_ytQueuePanel->hasLive())
            return;
        if (!m_userScrubbing)
            m_seek->setPlayhead(qint64(cur * 1000), qint64(dur * 1000));
        m_timeLbl->setText(fmtT(qint64(cur * 1000)) + " / " + fmtT(qint64(dur * 1000)));
        m_goBtn->setProgress(dur > 0 ? cur / dur : 0.0);
    });
    connect(m_ytQueuePanel, &YtQueuePanel::liveChanged, this, [this](bool hasLive) {
        // LOẠI TRỪ LẪN NHAU (chiều YouTube -> Video): YouTube vừa lên sóng thì cue
        // video thường ở khung xem trước phải TẮT HẲN (màn 2 do OutputWindow::
        // setLiveSource lo qua airLoad). Không để 2 nguồn phát chồng.
        if (hasLive && (m_live >= 0 || m_preview->isLive())) {
            m_preview->stopStage();
            m_live = -1;
            rebuildCueList();
            setStatus("Chuyển sang nguồn YouTube — đã dừng cue video.");
        }
        if (hasLive)
            m_ytBrowsing = false; // YouTube đã live -> không còn ở chế độ "đang duyệt"
        refreshMonitor();         // Program Monitor bám nguồn live mới (title/badge/khung)
    });
    connect(m_ytQueuePanel, &YtQueuePanel::playingChanged, this, [this](bool) {
        if (m_srcSub && m_srcSub->currentIndex() == 1)
            updatePlayPauseIcon();
    });
    connect(m_ytQueuePanel, &YtQueuePanel::browseStarted, this, [this]() {
        m_ytBrowsing = true;
        refreshMonitor(); // Program Monitor chuyển sang hiện trang duyệt youtube.com
    });

    // ---------- engine / cửa sổ phụ ----------
    QString vlcErr;
    const bool vlcOk = MediaEngine::sharedInstance(&vlcErr) != nullptr;
    if (!vlcOk) {
        setStatus(vlcErr, true);
        addBtn->setEnabled(false);
        m_goBtn->setEnabledGo(false);
        m_outBtn->setEnabled(false);
    }
    m_thumbs = new Thumbnailer(MediaEngine::sharedInstance(), this);
    connect(m_thumbs, &Thumbnailer::ready, this, [this](const QString &id, const QPixmap &pix) {
        const int i = m_state->indexOfId(id);
        if (i >= 0) {
            m_state->cues[i].thumb = pix;
            rebuildCueList();
        }
    });

    // KHÔNG truyền `this` làm parent: dù OutputWindow đã có cờ Qt::Window (top-level
    // thật), một QWidget con có parent vẫn được Windows gắn làm "owner" ở tầng
    // Win32 (GWL_HWNDPARENT) — và Windows TỰ ĐỘNG ẩn cửa sổ "owned" khi owner của
    // nó minimize (hành vi chuẩn của hệ điều hành, không phải code nào chủ động ẩn).
    // Đó là lý do bấm icon taskbar thu nhỏ ControlWindow lại kéo màn 2 tắt theo.
    // parent = nullptr -> màn 2 là cửa sổ top-level ĐỘC LẬP HOÀN TOÀN.
    m_output = new OutputWindow(m_ytServer, ytProf, nullptr);
    connect(m_output, &OutputWindow::errorOccurred, this,
            [this](const QString &m) { setStatus("Màn chiếu: " + m, true); });
    connect(m_output, &OutputWindow::stageDebug, this,
            [this](const QString &l) { logConsole("MÀN2 " + l, theme::hex(theme::C::armed)); });
    // B2: nguồn progress/play-state THẬT của YouTube khi màn chiếu đang mở
    // (thay cho m_ytPreview->positionChanged/playingChanged — kể từ B1,
    // m_ytPreview không còn mirror video live nữa). PHẢI đặt SAU khi m_output
    // đã new xong (connect() cần sender khác null ngay tại thời điểm gọi).
    connect(m_output, &OutputWindow::youtubePositionChanged, m_ytQueuePanel,
            &YtQueuePanel::syncProgressFromOutput);
    connect(m_output, &OutputWindow::youtubePlayingChanged, m_ytQueuePanel,
            &YtQueuePanel::syncPlayingFromOutput);
    connect(m_output, &OutputWindow::youtubeEnded, m_ytQueuePanel, &YtQueuePanel::syncEndedFromOutput);
    connect(m_preview, &VideoStage::debugState, this,
            [this](const QString &l) { logConsole("XT " + l, theme::hex(theme::C::textDim)); });
    connect(m_output, &OutputWindow::closed, this, [this]() {
        m_outputOpen = false;
        m_outBtn->setChecked(false);
        m_outBtn->setText("MÀN 2 : TẮT");
        if (m_scrBadge)
            m_scrBadge->setText("XEM TRƯỚC");
        updateMute();
        m_ytQueuePanel->setOutputOpen(false);
        setStatus("Màn 2 TẮT.");
    });

    connect(m_preview, &VideoStage::errorOccurred, this,
            [this](const QString &m) { setStatus(m, true); });
    connect(m_preview, &VideoStage::positionChanged, this, [this](qint64 t, qint64 len) {
        // Nguồn cue-video KHÔNG còn là nguồn live (YouTube đã chiếm) -> đừng đụng
        // vào tiêu đề/thanh tiến trình của Program Monitor.
        if (m_ytQueuePanel && m_ytQueuePanel->hasLive())
            return;
        const bool cap = m_live >= 0 && m_live < m_state->cues.size() && m_state->cues[m_live].isCapture();
        const QString info = m_preview->liveInfoLine();
        if (cap) {
            // Nguồn sống: không có tổng thời lượng -> giữ thanh tua khóa + nhãn TRỰC TIẾP.
            m_infoLbl->setText(info == "—" ? "● TRỰC TIẾP" : info + "   ·   ● TRỰC TIẾP");
            return;
        }
        if (!m_userScrubbing)
            m_seek->setPlayhead(t, len);
        m_timeLbl->setText(fmtT(t) + " / " + fmtT(len));
        m_goBtn->setProgress(len > 0 ? double(t) / len : 0.0);
        m_infoLbl->setText(info == "—" ? "—" : info + "   ·   " + fmtT(t) + " / " + fmtT(len));
    });
    connect(m_preview, &VideoStage::cueEnded, this, [this]() {
        // "loop" đã được VideoStage tự xử lý (seek về đầu). Ở đây chỉ còn "next" / "stop".
        if (resolveCueEnd(m_live) == QLatin1String("stop")) {
            doStop();
            return;
        }
        // "next": chuyển cue kế (đã arm sẵn khi GO), hết danh sách thì dừng.
        if (m_armed >= 0 && m_armed < m_state->cues.size() && m_armed != m_live)
            playCue(m_armed);
        else
            doStop();
    });

    // ---------- kết nối ----------
    connect(addBtn, &QPushButton::clicked, this, &ControlWindow::chooseFiles);
    connect(clearBtn, &QPushButton::clicked, this, &ControlWindow::clearCues);
    connect(m_goBtn, &GoButton::clicked, this, [this]() {
        if (m_srcSub && m_srcSub->currentIndex() == 1)
            m_ytQueuePanel->uiGo();
        else
            doGo();
    });
    connect(m_blackoutBtn, &QPushButton::clicked, this, &ControlWindow::toggleBlackout);
    connect(m_outBtn, &QPushButton::clicked, this, &ControlWindow::toggleOutput);
    connect(mode, &ModeSelect::showAbout, this, [this]() { AboutDialog(this).exec(); });
    connect(m_xfade, &QSlider::valueChanged, this,
            [this](int v) { m_xfadeLbl->setText(QString::number(v / 10.0, 'g', 2) + "s"); });
    connect(m_volume, &QSlider::valueChanged, this, [this](int v) {
        if (m_srcSub && m_srcSub->currentIndex() == 1) {
            // Nguồn YouTube: chỉnh volume qua webview (IFrame API / <video>), KHÔNG
            // phải libVLC. Preview + màn 2 đều theo.
            m_ytPreview->setVolume(v);
            if (m_outputOpen)
                m_output->setYoutubeVolume(v);
            return;
        }
        m_preview->setVolume(v);
        if (m_outputOpen)
            m_output->setVolume(v);
    });
    // Giữ hành vi cũ: kéo -> chỉ cập nhật nhãn giờ; TUA THẬT khi thả tay (hoặc click).
    connect(m_seek, &SeekBar::seekPressed, this, [this]() {
        m_userScrubbing = true;
        m_ytQueuePanel->setSeeking(true); // B2: chặn syncProgressFromOutput() ghi đè trong lúc kéo
    });
    connect(m_seek, &SeekBar::seekRequested, this, [this](qint64 ms) {
        if (m_userScrubbing)
            m_timeLbl->setText(fmtT(ms) + " / " + fmtT(m_seek->lengthMs()));
    });
    connect(m_seek, &SeekBar::seekReleased, this, [this]() {
        m_userScrubbing = false;
        m_ytQueuePanel->setSeeking(false);
        const qint64 ms = m_seek->timeMs();
        // Tua NGUỒN ĐANG LIVE (thứ thanh này đang hiển thị), không theo tab.
        if (m_ytQueuePanel->hasLive()) {
            m_ytQueuePanel->seekTo(ms / 1000.0); // giây
            return;
        }
        m_preview->seekLive(ms);
        if (m_outputOpen)
            m_output->seek(ms);
    });

    connect(m_cueList, &CueListWidget::armRequested, this, &ControlWindow::armCue);
    connect(m_cueList, &CueListWidget::goRequested, this, [this](int i) { armCue(i); playCue(i); });
    connect(m_cueList, &CueListWidget::editRequested, this, &ControlWindow::editCue);
    connect(m_cueList, &CueListWidget::assignKeyRequested, this, &ControlWindow::beginAssignKey);
    connect(m_cueList, &CueListWidget::loopToggled, this, [this](int i, bool on) {
        if (i < 0 || i >= m_state->cues.size())
            return;
        // Nút 🔁 trên dòng = bật/tắt override "Lặp" cho cue. Tắt -> quay về mặc định chung.
        m_state->cues[i].endBehavior = on ? QStringLiteral("loop") : QString();
        m_state->cues[i].loop = on;
        if (i == m_live) {
            Cue eff = m_state->cues[i];
            eff.loop = (resolveCueEnd(i) == QLatin1String("loop"));
            m_preview->applyLiveGeometry(eff);
            // Màn 2 mirror cue đang live -> cập nhật NGAY, không chỉ ở lần GO kế,
            // và KHÔNG restart media (applyLiveGeometry chỉ đổi cờ loop, không mở lại).
            if (m_outputOpen)
                m_output->applyLiveGeometry(eff);
        }
        rebuildCueList();
    });
    connect(m_cueList, &CueListWidget::moveRequested, this, &ControlWindow::moveCue);
    connect(m_cueList, &CueListWidget::deleteRequested, this, &ControlWindow::deleteCue);
    connect(m_cueList, &CueListWidget::renameRequested, this, &ControlWindow::renameCue);

    connect(qApp, &QGuiApplication::screenAdded, this, &ControlWindow::refreshScreens);
    connect(qApp, &QGuiApplication::screenRemoved, this, &ControlWindow::refreshScreens);
    refreshScreens();
    refreshAudioDevices();

    // ---------- Menu Tệp ----------
    QMenu *fileMenu = menuBar()->addMenu("&Tệp");
    QAction *actNew = fileMenu->addAction("Dự án mới");
    QAction *actOpen = fileMenu->addAction("Mở dự án…");
    QAction *actSave = fileMenu->addAction("Lưu dự án");
    QAction *actSaveAs = fileMenu->addAction("Lưu thành…");
    actNew->setShortcut(QKeySequence::New);
    actOpen->setShortcut(QKeySequence::Open);
    actSave->setShortcut(QKeySequence::Save);
    actSaveAs->setShortcut(QKeySequence::SaveAs);
    connect(actNew, &QAction::triggered, this, &ControlWindow::newProject);
    connect(actOpen, &QAction::triggered, this, &ControlWindow::openProject);
    connect(actSave, &QAction::triggered, this, &ControlWindow::saveProject);
    connect(actSaveAs, &QAction::triggered, this, &ControlWindow::saveProjectAs);

    // Cập nhật: hỏi server LedChase; có bản mới -> báo + nút mở link tải (không tự cài).
    m_updater = new UpdateChecker(this);
    connect(m_updater, &UpdateChecker::statusMessage, this,
            [this](const QString &t, bool err) { setStatus(t, err); });
    // Cỡ giao diện: lưu % rồi áp ở lần mở app sau (QT_SCALE_FACTOR, xem main.cpp).
    fileMenu->addSeparator();
    {
        QMenu *scaleMenu = fileMenu->addMenu("Cỡ giao diện");
        const int cur = QSettings().value(QStringLiteral("ui/scalePercent"), 100).toInt();
        auto *grp = new QActionGroup(scaleMenu);
        grp->setExclusive(true);
        for (int pct : {60, 67, 75, 80, 90, 100, 110, 125}) {
            QAction *a = scaleMenu->addAction(pct == 100 ? QStringLiteral(
#ifdef Q_OS_MACOS
                                                             "100% (theo macOS)"
#else
                                                             "100% (theo Windows)"
#endif
                                                             )
                                                         : QStringLiteral("%1%").arg(pct));
            a->setCheckable(true);
            a->setChecked(pct == cur);
            grp->addAction(a);
            connect(a, &QAction::triggered, this, [this, pct]() {
                QSettings().setValue(QStringLiteral("ui/scalePercent"), pct);
                QMessageBox::information(this, "Cỡ giao diện",
                                         QStringLiteral("Đã chọn cỡ %1%. Đóng rồi mở lại app để áp dụng.").arg(pct));
            });
        }
    }
    QAction *actUpdate = fileMenu->addAction("Kiểm tra cập nhật…");
    connect(actUpdate, &QAction::triggered, this, [this]() { m_updater->check(false); });

    setAcceptDrops(true);

    qApp->installEventFilter(this);
    // Phím tắt màn chiếu toàn hệ thống: đăng ký SAU khi cửa sổ đã hiện (có HWND thật).
    QTimer::singleShot(0, this, [this]() {
        m_outputHotkeyMask = platform::registerOutputHotkeys(this);
        if (m_outputHotkeyMask != 0x3FF)
            logConsole(QStringLiteral("Phím tắt màn chiếu: Ctrl+Shift+0..9 chỉ chạy khi app đang được chọn "
                                      "(một số tổ hợp đã bị app khác giữ)."),
                       theme::hex(theme::C::textDim));
    });
    m_preview->setVolume(m_volume->value());
    setVideoGlobalEnd("next"); // khởi tạo trạng thái checked của 3 nút "Khi hết video"
    m_setSource(0);
    m_switchPage(0); // bắt đầu ở màn chọn hướng
    rebuildCueList();
    if (!isDiagnosticRun()) // test/chẩn đoán: chạy với mặc định, không đọc cài đặt người dùng
        loadAppSettings();

    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setInterval(3 * 60 * 1000);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &ControlWindow::autoSaveProject);
    m_autoSaveTimer->start();
    if (QCoreApplication::arguments().size() == 1) {
#ifdef Q_OS_MACOS
        // macOS: file bấm đúp trong Finder tới SAU khi app chạy (QFileOpenEvent) chứ
        // không qua argv -> chờ 1 chút để biết người dùng có đang mở 1 file không,
        // tránh hỏi "Khôi phục bản tự lưu" đè lên file họ vừa bấm.
        QTimer::singleShot(1200, this, &ControlWindow::recoverAutoSave);
#else
        QTimer::singleShot(0, this, &ControlWindow::recoverAutoSave);
#endif
    }
    if (!isDiagnosticRun()) // test/chẩn đoán: không gọi mạng
        QTimer::singleShot(4000, this, [this]() { m_updater->check(true); });
    // Màn hình nhỏ hơn giao diện (MacBook 2015 1280x800, laptop 1366x768 để 125%...):
    // cửa sổ không được tràn ra ngoài màn. Bọc nội dung trong khung cuộn + hỏi 1 lần
    // có thu nhỏ giao diện cho vừa không (Tệp > Cỡ giao diện).
    fitToScreen();
    if (!isDiagnosticRun())
        QTimer::singleShot(1500, this, &ControlWindow::askScaleToFit);
#ifdef Q_OS_WIN
    // Màn phóng to (vd 1920x1080 để Windows 150% -> chỉ còn 1280x720 cho app) và
    // chưa chọn cỡ giao diện: gợi ý 1 lần ở thanh trạng thái, không tự đổi gì.
    if (!isDiagnosticRun()) {
        QTimer::singleShot(2500, this, [this]() {
            QSettings st;
            if (m_fitScroll || st.contains(QStringLiteral("ui/scalePercent"))
                || st.value(QStringLiteral("ui/scaleHintShown")).toBool())
                return;
            const QScreen *sc = screen();
            if (!sc)
                return;
            const qreal dpr = sc->devicePixelRatio();
            if (dpr < 1.24 || sc->availableGeometry().height() > 800)
                return;
            const int suggest = qBound(60, int(std::lround(100.0 / dpr)), 90);
            st.setValue(QStringLiteral("ui/scaleHintShown"), true);
            setStatus(QStringLiteral("Windows đang phóng to %1%, app thấy chật. Thử Tệp > Cỡ giao diện > %2% "
                                     "rồi mở lại app.")
                          .arg(int(std::lround(dpr * 100)))
                          .arg(suggest),
                      false);
        });
    }
#endif
}

// Chiều cao thanh tiêu đề cửa sổ (macOS ~28 px, Windows ~31 px) — availableGeometry
// đã trừ thanh menu/Dock/taskbar nhưng chưa trừ khung cửa sổ.
static constexpr int kWindowFrameH = 32;

void ControlWindow::fitToScreen()
{
    QScreen *sc = screen() ? screen() : QGuiApplication::primaryScreen();
    if (!sc)
        return;
    const QRect av = sc->availableGeometry();
    const QSize need = minimumSizeHint();
    if (need.width() <= av.width() && need.height() + kWindowFrameH <= av.height())
        return;
    if (!m_fitScroll) {
        // Nội dung giữ nguyên cỡ tối thiểu, cửa sổ thì vừa màn: phần dư cuộn được
        // thay vì nút/khung bị đẩy ra ngoài màn hình (không bấm tới được).
        QWidget *content = takeCentralWidget();
        m_fitScroll = new QScrollArea;
        m_fitScroll->setObjectName(QStringLiteral("fitScroll"));
        m_fitScroll->setFrameShape(QFrame::NoFrame);
        m_fitScroll->setWidgetResizable(true);
        m_fitScroll->setStyleSheet(QStringLiteral("QScrollArea#fitScroll { background: transparent; border: none; }"));
        m_fitScroll->viewport()->setAutoFillBackground(false);
        m_fitScroll->setWidget(content);
        setCentralWidget(m_fitScroll);
    }
    resize(qMin(width(), av.width()), qMin(height(), av.height() - kWindowFrameH));
    move(av.left() + (av.width() - width()) / 2, av.top());
    logConsole(QStringLiteral("Màn hình %1x%2 nhỏ hơn giao diện (%3x%4): bật cuộn. Tệp > Cỡ giao diện để thu nhỏ.")
                   .arg(av.width()).arg(av.height()).arg(need.width()).arg(need.height()),
               theme::hex(theme::C::textDim));
}

void ControlWindow::askScaleToFit()
{
    if (!m_fitScroll)
        return; // vừa màn rồi
    QSettings st;
    if (st.value(QStringLiteral("ui/scaleFitAsked")).toBool())
        return;
    QScreen *sc = screen() ? screen() : QGuiApplication::primaryScreen();
    if (!sc)
        return;
    const QRect av = sc->availableGeometry();
    QWidget *content = m_fitScroll->widget();
    const QSize need = content ? content->minimumSizeHint() + QSize(0, menuBar()->sizeHint().height())
                               : minimumSizeHint();
    if (need.isEmpty())
        return;
    const int cur = st.value(QStringLiteral("ui/scalePercent"), 100).toInt();
    const double ratio = qMin(double(av.width()) / need.width(),
                              double(av.height() - kWindowFrameH) / need.height());
    int pick = 0;
    for (int p : {60, 67, 75, 80, 90})
        if (p <= cur * ratio)
            pick = p;
    if (pick == 0)
        pick = 60;
    if (pick >= cur)
        return;
    st.setValue(QStringLiteral("ui/scaleFitAsked"), true);
    QMessageBox box(QMessageBox::Question, "Cỡ giao diện",
                    QStringLiteral("Màn hình này nhỏ hơn giao diện app nên một phần bị khuất (đang cho cuộn tạm).\n\n"
                                   "Thu nhỏ giao diện còn %1% cho vừa màn hình? Áp dụng khi mở lại app. "
                                   "Đổi lại lúc nào cũng được ở Tệp > Cỡ giao diện.")
                        .arg(pick),
                    QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::Yes);
    box.button(QMessageBox::Yes)->setText(QStringLiteral("Thu nhỏ còn %1%").arg(pick));
    box.button(QMessageBox::No)->setText("Để nguyên");
    if (QMessageBox::StandardButton(box.exec()) != QMessageBox::Yes)
        return;
    st.setValue(QStringLiteral("ui/scalePercent"), pick);
    setStatus(QStringLiteral("Đã chọn cỡ giao diện %1%. Đóng rồi mở lại app để áp dụng.").arg(pick), false);
}

ControlWindow::~ControlWindow()
{
    platform::unregisterOutputHotkeys(this);
    // BUG: `m_output` cố ý dựng với parent=nullptr (fix cũ cho lỗi minimize
    // control window làm ẩn theo màn 2 — Win32 owned-window: widget con có cờ
    // Qt::Window vẫn bị gán GWL_HWNDPARENT, Windows tự ẩn owned window khi chủ
    // minimize) — nghĩa là Qt KHÔNG tự huỷ m_output khi ControlWindow bị huỷ
    // nữa (không còn nằm trong cây cha-con QObject). Hệ quả: khi main() thoát,
    // `window` (ControlWindow, biến cục bộ) huỷ TRƯỚC `app` (QApplication) —
    // nhưng vì m_output không phải con của window, nó KHÔNG được huỷ ở bước
    // này, chỉ mất theo khi tiến trình chấm dứt hẳn — TRỄ HƠN lúc `app` huỷ
    // `ytProf` (QWebEngineProfile, parent=qApp, xem yt_profile.cpp) — làm
    // profile bị giải phóng trong khi YoutubePanel/QWebEnginePage bên trong
    // OutputWindow (đã leak) vẫn còn sống ("Release of profile requested but
    // WebEnginePage still not deleted" — log thật bắt được lúc đóng app) ->
    // WebEngine dọn dẹp process render không đúng thứ tự, có thể còn sót
    // tiếng/treo. Huỷ THẲNG m_output ở đây — chạy TRƯỚC khi `app` huỷ ytProf,
    // đúng thứ tự, không đụng gì tới fix minimize (m_output vẫn parent=nullptr
    // suốt vòng đời sống của nó).
    delete m_output;
    m_output = nullptr;
}

// ---------------------------------------------------------------- cue list ---

void ControlWindow::rebuildCueList()
{
    m_cueList->refresh(m_state->cues, m_armed, m_live, m_listeningKey, m_cueFilter, m_videoGlobalEnd);
    m_goBtn->setEnabledGo(m_armed >= 0 && m_armed < m_state->cues.size());
}

void ControlWindow::armCue(int index)
{
    if (index < 0 || index >= m_state->cues.size())
        return;
    m_armed = index;
    // A3: KHÔNG gọi rebuildCueList() (đo thật cho thấy rebuild+restyle toàn bộ
    // danh sách, kể cả scale lại thumbnail, tốn ~140ms/lần — đủ để double-click
    // bị giật). armRequested (Release đầu, chạy TRƯỚC goRequested/DblClick) chỉ
    // cần đổi highlight 2 dòng liên quan — dùng đường NHẸ setArmedIndex().
    m_cueList->setArmedIndex(index);
    m_goBtn->setEnabledGo(true);
    // KHÔNG tự mở khung xem trước ở đây nữa — chỉ đánh dấu armed. Xem trước giờ
    // là hành động CHỦ ĐỘNG qua nút "👁 Xem trước" (openPreviewForArmed()).
}

void ControlWindow::refreshMonitor()
{
    if (!m_mainStack)
        return;
    const bool ytLive = m_ytQueuePanel && m_ytQueuePanel->hasLive();
    const bool cueLive = m_live >= 0 && m_live < m_state->cues.size();
    // Khung phải hiện webview khi: YouTube đang live, HOẶC đang bấm "Duyệt YouTube".
    // Chuyển tab bên trái KHÔNG ảnh hưởng — Program Monitor bám nguồn đang live.
    m_mainStack->setCurrentIndex((ytLive || m_ytBrowsing) ? 1 : 0);

    QString name, kind, color;
    if (ytLive) {
        name = m_ytQueuePanel->liveName();
        if (name.isEmpty())
            name = QStringLiteral("YouTube");
        kind = QStringLiteral("YOUTUBE");
        color = theme::hex(theme::C::live);
    } else if (m_ytBrowsing) {
        name = QStringLiteral("Duyệt YouTube — chọn 1 video để thêm vào hàng chờ");
    } else if (cueLive) {
        const Cue &c = m_state->cues[m_live];
        name = c.name;
        kind = c.isCapture() ? QStringLiteral("CAPTURE · TRỰC TIẾP") : QStringLiteral("VIDEO THƯỜNG");
        color = c.isCapture() ? theme::hex(theme::C::go) : theme::hex(theme::C::armed);
    } else {
        name = QStringLiteral("— chưa có nội dung —");
    }
    if (m_fileLbl) {
        m_fileLbl->setTextFormat(Qt::RichText);
        m_fileLbl->setText(
            kind.isEmpty()
                ? name.toHtmlEscaped()
                : QString("%1&nbsp;&nbsp;<span style='color:%2; font-size:11px; font-weight:700'>· %3</span>")
                      .arg(name.toHtmlEscaped(), color, kind));
    }

    if (ytLive) {
        m_seek->setEnabled(true);
        if (m_infoLbl)
            m_infoLbl->setText("●  YOUTUBE");
    } else if (cueLive) {
        const bool cap = m_state->cues[m_live].isCapture();
        m_seek->setEnabled(!cap);
        if (cap) {
            m_seek->setPlayhead(0, 0);
            m_timeLbl->setText("● TRỰC TIẾP");
        }
    } else {
        m_seek->setEnabled(false);
        m_seek->setPlayhead(0, 0);
        m_timeLbl->setText("0:00 / 0:00");
        m_goBtn->setProgress(0.0);
        if (m_infoLbl)
            m_infoLbl->setText("—");
    }
    updatePlayPauseIcon();
}

void ControlWindow::pollLiveMonitorFrame()
{
    // B1: chỉ grab khi THẬT SỰ cần — màn chiếu đang mở VÀ có bài YouTube đang
    // live (đúng lúc m_liveView đang show()). Bỏ qua rẻ ở đây thay vì phải
    // canh start/stop timer đúng ở mọi nơi m_outputOpen/hasLive() đổi.
    if (!m_outputOpen || !m_output || !m_ytQueuePanel->hasLive())
        return;
    // QWidget::grab() là đường CHÍNH — đo thật (--testlivemonitor) lúc
    // showYoutube() còn dùng loadVideo() (IFrame nhúng trong trang bọc local)
    // cho thấy QScreen::grabWindow(winId) ra ẢNH ĐEN dù <video> thật sự đang
    // playing (DOM rect xác nhận đúng), trong khi grab() ra ảnh thật — 2 cách
    // grab không tương đương nhau tuỳ cách trang render. showYoutube() từ đó
    // đã chuyển hẳn sang loadDirectFullscreen() (xem OutputWindow::showYoutube),
    // grab() vẫn tiếp tục đúng qua regression test — giữ nguyên làm đường
    // chính; grabWindow() chỉ giữ làm fallback phòng khi grab() thất bại.
    QPixmap grab = m_output->grab();
#ifndef Q_OS_MACOS
    // macOS: grabWindow() cần quyền "Screen Recording" — gọi nó sẽ bật hộp
    // thoại xin quyền giữa buổi diễn và (chưa cấp) chỉ ra ảnh nền desktop.
    if (grab.isNull()) {
        QScreen *scr = m_output->windowHandle() ? m_output->windowHandle()->screen() : nullptr;
        if (!scr)
            scr = QGuiApplication::primaryScreen();
        grab = scr ? scr->grabWindow(m_output->winId()) : QPixmap();
    }
#endif
    if (!grab.isNull())
        m_ytQueuePanel->setLiveFrame(grab);
}

void ControlWindow::updatePlayPauseIcon()
{
    if (!m_ppBtn)
        return;
    const bool onYt = m_srcSub && m_srcSub->currentIndex() == 1;
    const bool playing = onYt ? m_ytQueuePanel->isPlaying()
                              : (m_live >= 0 && m_preview->isLivePlaying());
    m_ppBtn->setText(playing ? "TẠM DỪNG" : "PHÁT");
    setUiIcon(m_ppBtn, playing ? "pause" : "play");
    const QString want = playing ? "pauseBtn" : "playBtn"; // vàng khi đang phát / xanh khi dừng
    if (m_ppBtn->objectName() != want) {
        m_ppBtn->setObjectName(want);
        m_ppBtn->style()->unpolish(m_ppBtn);
        m_ppBtn->style()->polish(m_ppBtn);
    }
}

void ControlWindow::openPreviewForArmed()
{
    if (!m_previewOverlay)
        return;
    if (m_armed < 0 || m_armed >= m_state->cues.size()) {
        setStatus("Chưa chọn cue nào để xem trước.", true);
        return;
    }
    m_previewOverlay->showCue(m_state->cues[m_armed]);
}

void ControlWindow::playCue(int index)
{
    if (index < 0 || index >= m_state->cues.size())
        return;

    // DEBOUNCE: bỏ qua lệnh GO trùng cho CÙNG 1 cue tới quá nhanh (giữ phím
    // auto-repeat / bấm liên tục) — mở lại media A/B chồng nhau gây MÀN ĐEN.
    // GO cho cue KHÁC vẫn cho qua (chuyển cue liên tục là hợp lệ).
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (index == m_lastGoIndex && now - m_lastGoMs < 300) {
        m_lastGoMs = now; // dời mốc -> giữ phím lâu vẫn chỉ GO 1 lần
        return;
    }
    m_lastGoIndex = index;
    m_lastGoMs = now;

    // LOẠI TRỪ LẪN NHAU (chiều Video -> YouTube): cue video thường lên sóng thì
    // TẮT HẲN YouTube (xem trước + màn 2). Idempotent — không có YouTube live thì
    // uiStop() tự thoát ngay.
    m_ytQueuePanel->uiStop();

    const double xf = m_xfade->value() / 10.0;
    const Cue &cue = m_state->cues[index];

    Cue eff = cue;
    // Cue chưa override riêng (còn ở "contain" mặc định) -> áp mặc định
    // chung, dù đó là cover HAY stretch (Widescreen).
    if (eff.fitMode == QLatin1String("contain") && m_globalFit != QLatin1String("contain"))
        eff.fitMode = m_globalFit;
    // "Khi hết video": endBehavior riêng của cue > mặc định chung. VideoStage chỉ
    // hiểu cờ loop -> quy đổi; "next"/"stop" xử lý ở cueEnded.
    eff.loop = (resolveCueEnd(index) == QLatin1String("loop"));

    m_preview->playCue(eff, xf);
    if (m_outputOpen)
        m_output->playCue(eff, xf);

    m_live = index;
    m_armed = qMin(index + 1, int(m_state->cues.size()) - 1);

    // Khả năng TUA phải tính lại theo ĐÚNG cue vừa GO — cue file thì tua được,
    // cue capture (nguồn sống) thì khóa thanh tiến trình. Không giữ trạng thái
    // sót lại từ cue trước.
    const bool cap = cue.isCapture();
    m_seek->setEnabled(!cap);
    if (cap) {
        m_userScrubbing = false;
        m_seek->setPlayhead(0, 0);
        m_timeLbl->setText("● TRỰC TIẾP");
        m_goBtn->setProgress(0.0);
    }

    updateMute();
    rebuildCueList();
    m_ytBrowsing = false;
    refreshMonitor(); // cue-video là nguồn live -> khung/tiêu đề/badge/thanh tua bám theo
    setStatus(QString("GO — %1%2").arg(cue.name, m_outputOpen ? "  (ra màn chiếu)" : ""));
}

void ControlWindow::moveCue(int index, int delta)
{
    const int j = index + delta;
    if (index < 0 || j < 0 || index >= m_state->cues.size() || j >= m_state->cues.size())
        return;
    m_state->cues.swapItemsAt(index, j);
    auto fix = [&](int &v) { if (v == index) v = j; else if (v == j) v = index; };
    fix(m_armed);
    fix(m_live);
    fix(m_listeningKey);
    rebuildCueList();
}

void ControlWindow::deleteCue(int index)
{
    if (index < 0 || index >= m_state->cues.size())
        return;
    if (index == m_live)
        doStop();
    if (m_listeningKey >= 0)
        cancelAssignKey(); // chỉ số đang gán phím sẽ lệch sau khi xoá
    m_state->cues.remove(index);
    if (m_armed > index)
        --m_armed; // xoá cue phía trên -> cue đang arm lùi 1 chỉ số
    if (m_armed >= m_state->cues.size())
        m_armed = m_state->cues.size() - 1;
    if (m_live > index)
        --m_live;
    rebuildCueList();
}

void ControlWindow::editCue(int index)
{
    if (index < 0 || index >= m_state->cues.size())
        return;
    CueSettingsDialog dlg(MediaEngine::sharedInstance(), m_state->cues[index], m_videoGlobalEnd, this);
    // Canvas crop vẽ đúng tỉ lệ màn đang chọn ở ô "Màn 2" (chỉ để xem trước).
    if (m_screenBox) {
        const QString scrName = m_screenBox->currentData().toString();
        for (QScreen *s : QGuiApplication::screens())
            if (s->name() == scrName)
                dlg.setOutputSize(s->geometry().size() * s->devicePixelRatio());
    }
    if (dlg.exec() == QDialog::Accepted) {
        const QString keepThumbId = m_state->cues[index].id;
        Cue updated = dlg.result();
        updated.thumb = m_state->cues[index].thumb; // giữ thumbnail
        m_state->cues[index] = updated;
        Q_UNUSED(keepThumbId);
        if (index == m_live)
            playCue(index); // áp dụng lại ngay
        rebuildCueList();
    }
}

void ControlWindow::renameCue(int index)
{
    if (index < 0 || index >= m_state->cues.size())
        return;
    bool ok = false;
    const QString nn = viinput::getText(this, "Đổi tên hiển thị",
                                             "Tên hiển thị mới (không đổi tên file gốc):", m_state->cues[index].name, &ok);
    if (ok && !nn.trimmed().isEmpty()) {
        m_state->cues[index].name = nn.trimmed();
        rebuildCueList();
    }
}

void ControlWindow::setVideoGlobalEnd(const QString &v)
{
    m_videoGlobalEnd = (v == "loop" || v == "stop") ? v : QStringLiteral("next");
    if (m_vEndNext)
        m_vEndNext->setChecked(m_videoGlobalEnd == "next");
    if (m_vEndLoop)
        m_vEndLoop->setChecked(m_videoGlobalEnd == "loop");
    if (m_vEndStop)
        m_vEndStop->setChecked(m_videoGlobalEnd == "stop");
    // Cue đang live mà THEO mặc định -> cập nhật ngay hành vi loop cho cả khung
    // xem trước LẪN màn 2 (nếu đang mở). Cue đã override thì không đụng.
    if (m_live >= 0 && m_live < m_state->cues.size() && m_state->cues[m_live].endBehavior.isEmpty()) {
        Cue eff = m_state->cues[m_live];
        eff.loop = (m_videoGlobalEnd == "loop");
        m_preview->applyLiveGeometry(eff);
        if (m_outputOpen)
            m_output->applyLiveGeometry(eff);
    }
    rebuildCueList(); // cập nhật icon "khi hết video" trên các dòng
}

QString ControlWindow::resolveCueEnd(int index) const
{
    if (index < 0 || index >= m_state->cues.size())
        return m_videoGlobalEnd;
    const QString &b = m_state->cues[index].endBehavior;
    return b.isEmpty() ? m_videoGlobalEnd : b;
}

void ControlWindow::beginAssignKey(int index)
{
    if (index < 0 || index >= m_state->cues.size())
        return;
    m_listeningKey = index;
    rebuildCueList();
    setStatus("Nhấn phím muốn gán cho cue “" + m_state->cues[index].name +
              "” … (Esc hủy, Backspace xóa phím)");
}

// ---------------------------------------------------------------- media add --

void ControlWindow::setCueDuration(const QString &id, qint64 ms)
{
    const int i = m_state->indexOfId(id);
    if (i >= 0 && ms > 0 && m_state->cues[i].durationMs != ms) {
        m_state->cues[i].durationMs = ms;
        rebuildCueList();
    }
}

// Parse độ dài file ở thread nền — ném 50 video vào không làm treo UI.
void ControlWindow::probeDurationAsync(const QString &id, const QString &path)
{
    const QString native = QDir::toNativeSeparators(path);
    QPointer<ControlWindow> self(this);
    QThreadPool::globalInstance()->start([self, id, native]() {
        const qint64 d = MediaEngine::probeDurationMs(native); // có timeout, không treo thread mãi
        if (d <= 0)
            return;
        QMetaObject::invokeMethod(
            qApp, [self, id, d]() { if (self) self->setCueDuration(id, d); }, Qt::QueuedConnection);
    });
}

void ControlWindow::addFiles(const QStringList &paths)
{
    static const QStringList audioExt = {"mp3", "wav", "aac", "flac", "m4a", "ogg", "opus", "wma"};
    static const QStringList imageExt = {"jpg", "jpeg", "png", "bmp", "gif", "webp", "tif", "tiff"};
    int added = 0;
    for (const QString &p : paths) {
        if (p.isEmpty() || !QFileInfo::exists(p))
            continue;
        const QString ext = QFileInfo(p).suffix().toLower();
        Cue c;
        c.id = QUuid::createUuid().toString(QUuid::Id128);
        c.filePath = p;
        c.name = QFileInfo(p).fileName();
        c.type = audioExt.contains(ext) ? "audio" : (imageExt.contains(ext) ? "image" : "video");
        c.durationMs = -1;
        m_state->cues.push_back(c);
        // Ảnh tĩnh không có "thời lượng" thật — bỏ qua probe để khỏi hiện nhầm 10s
        // (giá trị image-duration mặc định của libVLC, không phải thời lượng thật).
        if (c.type != "image")
            probeDurationAsync(c.id, p);
        if (c.type == "video")
            m_thumbs->request(c.id, p);
        ++added;
    }
    if (added && m_armed < 0)
        m_armed = 0;
    rebuildCueList();
    if (added)
        setStatus(QString("Đã thêm %1 media.").arg(added));
}

void ControlWindow::chooseFiles()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, "Chọn media", QString(),
        "Media (*.mp4 *.mov *.mkv *.avi *.wmv *.webm *.m4v *.ts *.mp3 *.wav *.aac *.flac *.m4a *.ogg);;Tất cả (*.*)");
    if (!files.isEmpty())
        addFiles(files);
}

void ControlWindow::addCaptureCue()
{
    CaptureDeviceDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QString vdev = dlg.videoDevice();
    if (vdev.isEmpty()) {
        setStatus("Không thấy thiết bị thu hình nào — cắm card rồi bấm “Làm mới danh sách”.", true);
        return;
    }
    Cue c;
    c.id = QUuid::createUuid().toString(QUuid::Id128);
    c.type = "capture";
    c.name = vdev;
    c.captureVideoDev = vdev;
    c.captureAudioDev = dlg.audioDevice();
    c.captureVideoDevId = dlg.videoDeviceId();
    c.captureAudioDevId = dlg.audioDeviceId();
    m_state->cues.push_back(c);
    m_armed = m_state->cues.size() - 1;
    rebuildCueList();
    setStatus("Đã thêm nguồn Capture: " + vdev + (c.captureAudioDev.isEmpty() ? "" : "  + tiếng"));
}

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
    m_state->cues.clear();
    m_armed = m_live = -1;
    rebuildCueList();
    setStatus("Đã xóa toàn bộ cue.");
}

// ---------------------------------------------------------------- transport --

void ControlWindow::doGo()
{
    if (m_armed >= 0)
        playCue(m_armed);
}

void ControlWindow::doStop()
{
    // Chỉ log/loan báo khi THỰC SỰ có thứ đang chạy để dừng — nếu không, các lệnh
    // stop lặp (vd cueEnded bắn nhiều lần trước đây) sẽ spam "Đã dừng." mỗi giây.
    const bool wasLive = m_live >= 0 || m_preview->isLive();

    m_preview->stopStage();
    if (m_outputOpen)
        m_output->stopStage();
    m_live = -1;
    m_lastGoIndex = -1; // sau STOP: bấm lại hotkey cùng cue phải GO được ngay
    m_userScrubbing = false;
    updateMute();
    rebuildCueList();
    refreshMonitor(); // hết nguồn live -> tiêu đề "— chưa có nội dung —", thanh tua trống
    if (wasLive)
        setStatus("Đã dừng.");
}

void ControlWindow::toggleBlackout()
{
    m_blackout = !m_blackout;
    m_blackoutBtn->setChecked(m_blackout);
    m_preview->setBlackout(m_blackout);
    m_ytPreview->setBlackout(m_blackout); // YouTube xem trước cũng che (tiêm div đen)
    if (m_outputOpen)
        m_output->setBlackout(m_blackout);
    setStatus(m_blackout ? "BLACKOUT bật (màn hình đen, tiếng vẫn chạy)." : "Blackout tắt.");
}

void ControlWindow::updateMute()
{
    // Màn 2 mở -> tiếng do màn 2 phát; preview cùng card sẽ thành 2 luồng lệch nhau
    // (vọng). Chỉ cho preview có tiếng khi màn 2 đang tắt.
    m_preview->setMuted(m_outputOpen);
    m_preview->setVolume(m_volume->value());
}

// ---------------------------------------------------------------- output -----

void ControlWindow::refreshScreens()
{
    if (!m_screenBox)
        return;
    const QString prev = m_screenBox->currentData().toString();
    m_screenBox->clear();
    const auto screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); ++i) {
        QScreen *s = screens[i];
        const QRect g = s->geometry();
        const bool primary = s == QGuiApplication::primaryScreen();
        // Nhãn ngắn để ô không bị cắt chữ; đủ thông tin nằm ở tooltip.
        // Dữ liệu (s->name()) giữ nguyên -> chọn màn chiếu không đổi.
        QString label = QString("Màn %1 — %2×%3").arg(i + 1).arg(g.width()).arg(g.height());
        if (primary)
            label += " (chính)";
        m_screenBox->addItem(label, s->name());
        m_screenBox->setItemData(m_screenBox->count() - 1,
                                 QString("%1 — %2×%3 tại (%4,%5)%6")
                                     .arg(s->name()).arg(g.width()).arg(g.height())
                                     .arg(g.x()).arg(g.y()).arg(primary ? "  [màn chính]" : ""),
                                 Qt::ToolTipRole);
    }
    int pick = m_screenBox->findData(prev);
    if (pick < 0) {
        for (int i = 0; i < m_screenBox->count(); ++i) {
            const auto scr = QGuiApplication::screens();
            if (i < scr.size() && scr[i] != QGuiApplication::primaryScreen()) {
                pick = i;
                break;
            }
        }
    }
    m_screenBox->setCurrentIndex(pick < 0 ? 0 : pick);
    // Layout không được ép ô hẹp hơn nhãn dài nhất (trước đây bị cắt "1920×10").
    m_screenBox->setMinimumWidth(m_screenBox->sizeHint().width());
}

void ControlWindow::refreshAudioDevices()
{
    if (!m_audioDevBox || !m_preview)
        return;
    const QByteArray keep = m_audioDevBox->currentData().toByteArray();

    QSignalBlocker block(m_audioDevBox); // đổ lại danh sách -> đừng bắn currentIndexChanged
    m_audioDevBox->clear();
    m_audioDevBox->addItem("Mặc định hệ thống", QByteArray());
    const auto devs = m_preview->audioOutputDevices();
    int realCount = 0;
    for (const auto &d : devs) {
        if (d.first.isEmpty())
            continue; // libVLC cũng trả 1 mục "Default" id rỗng -> trùng, bỏ qua
        // vài module trả về nhãn rỗng -> hiện tạm id cho đỡ trống
        m_audioDevBox->addItem(d.second.isEmpty() ? QString::fromUtf8(d.first) : d.second, d.first);
        ++realCount;
    }
    if (realCount == 0)
        setStatus("Không lấy được danh sách thiết bị âm thanh từ libVLC (chỉ còn 'Mặc định hệ thống').",
                  true);

    const int idx = m_audioDevBox->findData(keep);
    if (idx >= 0) {
        m_audioDevBox->setCurrentIndex(idx);
    } else {
        m_audioDevBox->setCurrentIndex(0);
        if (!keep.isEmpty()) { // thiết bị đang chọn vừa bị rút ra
            m_audioDevId.clear();
            m_preview->setAudioOutputDevice({});
            if (m_outputOpen)
                m_output->setAudioOutputDevice({});
            setStatus("Thiết bị âm thanh đã chọn không còn — đã chuyển về mặc định hệ thống.", true);
        }
    }
}

void ControlWindow::toggleOutput()
{
    if (m_outputOpen) {
        m_output->closeOutput();
        return;
    }
    const QString name = m_screenBox->currentData().toString();
    QScreen *target = nullptr;
    for (QScreen *s : QGuiApplication::screens())
        if (s->name() == name)
            target = s;
    if (!target) {
        setStatus("Chưa chọn được màn hình trình chiếu.", true);
        return;
    }
    m_output->showOnScreen(target);
    m_output->setVolume(m_volume->value());
    m_output->setAudioOutputDevice(m_audioDevId); // card âm thanh đang chọn cho màn 2
    m_output->setBlackout(m_blackout);
    m_outputOpen = true;
    m_outBtn->setChecked(true);
    m_outBtn->setText("MÀN 2 : BẬT");
    if (m_scrBadge)
        m_scrBadge->setText(m_screenBox->currentText().section("—", 0, 0).trimmed().toUpper());
    updateMute();
    m_ytQueuePanel->setOutputOpen(true);
    if (m_live >= 0) {
        // Đợi cửa sổ màn 2 vào fullscreen xong mới phát -> tránh đen khung đầu.
        Cue c = m_state->cues[m_live];
        // m_state->cues[i].loop KHÔNG tự cập nhật khi cue đang "theo mặc định
        // chung" (endBehavior rỗng) — phải resolve lại như playCue(), nếu không
        // màn 2 mở giữa chừng 1 cue đang Lặp-theo-mặc-định sẽ KHÔNG lặp.
        c.loop = (resolveCueEnd(m_live) == QLatin1String("loop"));
        QTimer::singleShot(200, this, [this, c]() {
            if (!m_outputOpen)
                return;
            // Đọc vị trí preview ĐÚNG LÚC phát và mở màn 2 thẳng ở đó (không phát từ đầu rồi nhảy).
            const qint64 at = c.isCapture() ? -1 : m_preview->liveTimeMs();
            m_output->playCue(c, 0, at > 0 ? at : -1);
        });
    }
    setStatus("Màn 2 BẬT — " + m_screenBox->currentText());
}

void ControlWindow::showVideoPage()
{
    if (m_switchPage)
        m_switchPage(1);
    if (m_setSource)
        m_setSource(0);
}

void ControlWindow::runAudioDevSelfTest()
{
    auto logf = [](const QString &line) {
        QFile f(QDir::tempPath() + "/audiodevtest_result.txt");
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(line.toUtf8() + "\n");
    };
    QFile::remove(QDir::tempPath() + "/audiodevtest_result.txt");

    m_switchPage(1);
    if (m_state->cues.isEmpty()) {
        logf("AUDIODEVTEST: FAIL - khong co cue");
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        return;
    }
    const auto devs = m_preview->audioOutputDevices();
    logf(QString("AUDIODEVTEST: libVLC liet ke %1 thiet bi").arg(devs.size()));
    for (const auto &d : devs)
        logf(QString("  - [%1] %2").arg(QString::fromUtf8(d.first), d.second));
    logf(QString("AUDIODEVTEST: combo co %1 muc (gom 'Mac dinh')").arg(m_audioDevBox->count()));

    armCue(0);
    playCue(0);

    // t=1.5s: doi cho player phat, doi sang thiet bi khac
    QTimer::singleShot(1500, this, [this, logf]() {
        const bool playingBefore = m_preview->isLivePlaying();
        if (m_audioDevBox->count() >= 3) {
            m_audioDevBox->setCurrentIndex(2); // 0=mac dinh, 1..=that
            logf(QString("AUDIODEVTEST: doi sang '%1'").arg(m_audioDevBox->currentText()));
        } else if (m_audioDevBox->count() == 2) {
            m_audioDevBox->setCurrentIndex(1);
            logf(QString("AUDIODEVTEST: doi sang '%1' (chi co 1 thiet bi that)")
                     .arg(m_audioDevBox->currentText()));
        } else {
            logf("AUDIODEVTEST: khong co thiet bi that de doi");
        }
        QTimer::singleShot(1200, this, [this, logf, playingBefore]() {
            const bool playingAfter = m_preview->isLivePlaying();
            logf(QString("AUDIODEVTEST: playing truoc=%1 sau khi doi=%2 (khong duoc dung/mo lai)")
                     .arg(playingBefore).arg(playingAfter));
            // ve lai mac dinh
            m_audioDevBox->setCurrentIndex(0);
            QTimer::singleShot(600, this, [this, logf, playingBefore, playingAfter]() {
                refreshAudioDevices();
                logf(QString("AUDIODEVTEST: sau refresh combo co %1 muc")
                         .arg(m_audioDevBox->count()));
                const bool ok = playingBefore && playingAfter && m_audioDevBox->count() >= 2;
                logf(QString("AUDIODEVTEST: %1").arg(ok ? "PASS" : "CHECK"));
                QTimer::singleShot(300, qApp, &QCoreApplication::quit);
            });
        });
    });
}

void ControlWindow::showAudioPage(const QStringList &files)
{
    if (m_switchPage)
        m_switchPage(2);
    if (!files.isEmpty())
        m_audioPage->addFiles(files);
}

void ControlWindow::testAudioPlayFirst() { m_audioPage->testPlayFirst(); }

void ControlWindow::runImageStaticTest()
{
    const QString out = QDir::tempPath() + "/imagestatic_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(0);
    if (m_state->cues.isEmpty() || !m_state->cues[0].isImage()) {
        logf("FAIL - cue dau tien khong phai anh (truyen 1 file .jpg/.png qua --testimagestatic)");
        QTimer::singleShot(300, qApp, &QCoreApplication::quit);
        return;
    }
    logf(QString("cue0.durationMs sau addFiles = %1 (mong -1 = khong probe nham 'thoi luong' ảnh)")
             .arg(m_state->cues[0].durationMs));
    armCue(0);
    playCue(0);
    // libVLC mặc định tự "hết" ảnh sau 10s (--image-duration=10) -> đợi 12s, quá mốc
    // đó, để chắc chắn cue KHÔNG tự next/loop/stop do hết hạn giả của VLC.
    QTimer::singleShot(12000, this, [this, logf]() {
        const bool stillLive = (m_live == 0);
        const bool stillPlaying = m_preview->isLivePlaying();
        logf(QString("sau 12s: m_live=%1 (mong 0)  isLivePlaying=%2 (mong 1)")
                 .arg(m_live).arg(stillPlaying));
        logf(stillLive && stillPlaying ? "=> PASS (anh dung yen, khong tu chuyen)"
                                       : "=> FAIL (anh da bi tu dong ket thuc/chuyen cue)");
        QTimer::singleShot(300, qApp, &QCoreApplication::quit);
    });
}

void ControlWindow::runYtOutputBlackDiag()
{
    const QString out = QDir::tempPath() + "/ytoutblack_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(1);
    // ĐÚNG THỨ TỰ nghi vấn: phát YouTube TRƯỚC (ở khung xem trước, màn 2 CHƯA mở),
    // rồi MỚI bật màn 2 — đây là lúc toggleOutput() phải tự đẩy nguồn YouTube đang
    // live ra sân khấu màn 2 (giống hệt nhánh "if (m_live >= 0)" nó đã làm cho
    // cue-video); nếu thiếu nhánh này, màn 2 mở lên sẽ đứng ở trang VideoStage
    // rỗng mặc định = ĐEN, trong khi YouTube vẫn chạy bình thường ở xem trước.
    // dQw4w9WgXcQ: video CHẶN NHÚNG thật (kích hoạt fallbackToWatch() — nhánh JS
    // phức tạp nhất, nghi vấn cao nhất cho "đen xì"). aqz-KE-bpKQ (nhúng được,
    // không rớt fallback) đã test riêng và XÁC NHẬN phát bình thường ở màn 2.
    m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));
    logf("Da GO YouTube (video CHAN NHUNG) o khung xem truoc (man 2 CHUA mo).");

    QTimer::singleShot(3000, this, [this, logf]() {
        const bool ytLiveBeforeOpen = m_ytQueuePanel->hasLive();
        logf(QString("truoc khi mo man 2: YT queue hasLive=%1 (mong 1)").arg(ytLiveBeforeOpen));

        if (m_screenBox->count() > 0)
            m_screenBox->setCurrentIndex(0);
        toggleOutput(); // <-- mở màn 2 SAU KHI YouTube đã live
        logf(QString("sau toggleOutput(): m_outputOpen=%1  liveSource=%2")
                 .arg(m_outputOpen)
                 .arg(m_output->liveSource() == OutputWindow::LiveSource::YouTube ? "YouTube"
                                                                                  : "KHONG PHAI YouTube (=> DEN)"));

        // Cho WebEngine đủ thời gian điều hướng + player IFrame API sẵn sàng +
        // fallback (nếu có) điều hướng sang youtube.com thật + fit() retry.
        QTimer::singleShot(14000, this, [this, logf]() {
            const bool blackoutFlagOff = !m_output->dbgIsBlackout();
            logf(QString("9s sau: OutputWindow::dbgIsBlackout()=%1 (mong 0 — CHUA TUNG bam Blackout)")
                     .arg(m_output->dbgIsBlackout()));
            // So sánh XEM TRƯỚC (m_ytPreview) với MÀN 2 (m_output) — nếu xem trước
            // phát bình thường mà chỉ màn 2 bị kẹt thì lỗi nằm ở OutputWindow/webview
            // riêng của nó; nếu CẢ HAI đều kẹt thì lỗi nằm ở khâu tải/phát YouTube
            // dùng chung (không liên quan gì tới OutputWindow parent/LiveSource).
            m_ytPreview->dbgProbe([this, logf, blackoutFlagOff](QString prevProbe) {
                logf(QString("dbgProbe XEM TRUOC (m_ytPreview) = '%1'").arg(prevProbe));
                m_output->dbgYtProbe([this, logf, blackoutFlagOff, prevProbe](QString probe) {
                    logf(QString("dbgYtProbe MAN 2 (m_output) = '%1' (mong 'playing')").arg(probe));
                    m_output->dbgYtBlackout([this, logf, blackoutFlagOff, probe, prevProbe](QString bk) {
                        logf(QString("dbgYtBlackout (div overlay den DOM man 2) = '%1' (mong 'div:none' hoac 'NO-DIV')")
                                 .arg(bk));
                        m_output->dbgYtVideoRect([this, logf, blackoutFlagOff, probe, prevProbe](QString vr) {
                            logf("dbgYtVideoRect MAN 2 = " + vr);
                            if (prevProbe == "playing" && probe != "playing")
                                logf("=> KET LUAN: XEM TRUOC OK, chi MAN 2 bi ket -> loi rieng OutputWindow/webview cua no.");
                            else if (prevProbe != "playing" && probe != "playing")
                                logf("=> KET LUAN: CA HAI deu ket -> loi o khau tai/phat YouTube dung chung, "
                                     "KHONG lien quan OutputWindow parent/LiveSource.");
                            else
                                logf("=> KET LUAN: playing=true theo API nhung xem VideoRect+screenshot de biet co that su HIEN HINH khong.");
                            // Giu tien trinh song them de chup man hinh xac nhan truc quan.
                            QTimer::singleShot(8000, qApp, &QCoreApplication::quit);
                        });
                    });
                });
            });
        });
    });
}

void ControlWindow::runWebviewHotkeyTest()
{
    const QString out = QDir::tempPath() + "/webviewhotkey_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    // Dùng phím ↑/↓ (armItem — cập nhật m_armedId NGAY, đồng bộ, không qua JS/
    // YouTube) thay vì Space (togglePlayPause phụ thuộc round-trip JS thật của
    // youtube.com qua youtube_hook.js, độ trễ thất thường, không hợp để làm mốc
    // đo chính xác). Cần ≥2 mục trong hàng chờ để ↑/↓ thực sự đổi mục đang armed.
    m_switchPage(1);
    m_setSource(1); // tab YouTube
    m_ytQueuePanel->addAndPlay(QStringLiteral("aqz-KE-bpKQ"));
    QTimer::singleShot(500, this, [this, logf]() {
        m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ")); // giờ đang live+armed (mục 2)

        QTimer::singleShot(500, this, [this, logf]() {
            // --- A) Đối chứng: focus CHƯA từng vào webview -> phím ↑ phải đổi
            // được mục đang armed như bình thường (xác nhận sửa lần này không
            // tắt hotkey vĩnh viễn). ---
            const QString armedBefore1 = m_ytQueuePanel->dbgArmedId();
            QWidget *fw0 = qApp->focusWidget();
            QKeyEvent evUp1(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
            qApp->notify(fw0 ? fw0 : this, &evUp1);
            const QString armedAfter1 = m_ytQueuePanel->dbgArmedId();
            const bool control_ok = !armedAfter1.isEmpty() && armedBefore1 != armedAfter1;
            logf(QString("A) truoc khi cham webview: armed truoc='%1' sau='%2' (mong KHAC, hotkey binh thuong) => %3")
                     .arg(armedBefore1, armedAfter1, control_ok ? "PASS" : "FAIL"));
            // Đưa lại về mục 2 (live) cho bước B/C có trạng thái xác định.
            QKeyEvent evDown1(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
            qApp->notify(fw0 ? fw0 : this, &evDown1);

            QWebEngineView *view = m_ytPreview->findChild<QWebEngineView *>();
            if (!view) {
                logf("FAIL - khong tim thay QWebEngineView con trong m_ytPreview");
                QTimer::singleShot(300, qApp, &QCoreApplication::quit);
                return;
            }
            // --- B) Giả lập người dùng CLICK vào khung duyệt (webview) ---
            view->setFocus(Qt::MouseFocusReason);
            QTimer::singleShot(200, this, [this, logf, control_ok, view]() {
                QWidget *fw = qApp->focusWidget();
                bool inWebView = false;
                for (QWidget *w = fw; w; w = w->parentWidget())
                    if (qobject_cast<QWebEngineView *>(w)) { inWebView = true; break; }
                logf(QString("B) sau setFocus(webview): qApp focusWidget nam trong QWebEngineView? %1")
                         .arg(inWebView));

                // --- C) Gõ ↑ TRONG lúc webview focus -> KHÔNG được đổi mục
                // armed (phải để trang tự nhận phím). ---
                const QString armedBefore2 = m_ytQueuePanel->dbgArmedId();
                QKeyEvent evUp2(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
                qApp->notify(fw ? fw : view, &evUp2);
                const QString armedAfter2 = m_ytQueuePanel->dbgArmedId();
                const bool webview_ok = inWebView && armedBefore2 == armedAfter2;
                logf(QString("C) phim ↑ luc webview focus: armed truoc='%1' sau='%2' (mong GIONG NHAU) => %3")
                         .arg(armedBefore2, armedAfter2, webview_ok ? "PASS" : "FAIL"));

                // --- D) Rời focus khỏi webview (về slider Âm lượng) -> hotkey
                // phải hoạt động lại bình thường, không bị tắt luôn. ---
                m_volume->setFocus(Qt::OtherFocusReason);
                QTimer::singleShot(200, this, [this, logf, control_ok, webview_ok]() {
                    QWidget *fwBack = qApp->focusWidget();
                    // Dùng Key_S (stopYt — hasLive() luôn về false, KHÔNG phụ thuộc
                    // thứ tự/độ dài hàng chờ) thay vì Up/Down: Up/Down dựa vào INDEX
                    // trong hàng chờ, dễ "false-negative" nếu armed đã ở đúng biên
                    // (0 hoặc cuối) từ bước trước — không phản ánh đúng việc hotkey có
                    // hoạt động lại hay không.
                    const bool liveBefore3 = m_ytQueuePanel->hasLive();
                    QKeyEvent evS3(QEvent::KeyPress, Qt::Key_S, Qt::NoModifier);
                    qApp->notify(fwBack ? fwBack : this, &evS3);
                    const bool liveAfter3 = m_ytQueuePanel->hasLive();
                    const bool restored_ok = liveBefore3 && !liveAfter3;
                    logf(QString("D) roi khoi webview, bam S: hasLive truoc=%1 sau=%2 (mong 1 -> 0, hotkey hoat dong lai) => %3")
                             .arg(liveBefore3).arg(liveAfter3).arg(restored_ok ? "PASS" : "FAIL"));
                    const bool ok = control_ok && webview_ok && restored_ok;
                    logf(ok ? "=> TONG PASS" : "=> TONG FAIL - xem dong nao FAIL o tren");
                    QTimer::singleShot(300, qApp, &QCoreApplication::quit);
                });
            });
        });
    });
}

void ControlWindow::runCloseOutputYtTest()
{
    // TẠM — BUG report: đóng màn 2 không dừng được YouTube đang phát, tiếng
    // vẫn chạy. Test ĐÚNG kịch bản tái hiện: phát cue video thường -> phát
    // YouTube (cue tự dừng) -> bấm "■ Dừng" chung (doStop(), nghi ngờ #1:
    // không đụng gì tới YouTube) -> đóng hẳn màn 2 (toggleOutput() ->
    // closeOutput(), nghi ngờ #2: theo đọc code, setLiveSource(None) ở đây
    // NÊN dừng đúng nếu m_liveSource vẫn là YouTube lúc đó). Dùng
    // dbgYtProbe() (đọc DOM thật của webview MÀN 2, không phụ thuộc cửa sổ
    // ẩn/hiện) làm bằng chứng — "none" nghĩa là trang đã về about:blank
    // (không còn <video>, không thể còn tiếng); "playing"/"paused" nghĩa là
    // vẫn còn <video> thật (nghi vấn tiếng vẫn phát).
    const QString out = QDir::tempPath() + "/closeoutputyt_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    addFiles({QDir::tempPath() + "/ve_a.mp4"});
    m_setSource(0);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput(); // mo man 2

    QTimer::singleShot(1000, this, [this, logf]() {
        armCue(0);
        playCue(0);
        logf("Da phat cue video thuong ra man 2.");

        QTimer::singleShot(1500, this, [this, logf]() {
            m_setSource(1);
            m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));
            logf("Da phat YouTube (cue thuong phai tu dung - loai tru lan nhau).");

            QTimer::singleShot(15000, this, [this, logf]() {
                m_output->dbgYtProbe([this, logf](QString p0) {
                    logf("Truoc khi bam Dung: dbgYtProbe MAN 2 = '" + p0 + "' (mong 'playing')");

                    doStop(); // "■ Dung" chung - NGHI VAN #1: khong dung YouTube
                    logf(QString("Sau doStop(): m_ytQueuePanel->hasLive()=%1 (nghi van: van con 1 -> bug)")
                             .arg(m_ytQueuePanel->hasLive()));

                    m_output->dbgYtProbe([this, logf](QString p1) {
                        logf("Sau doStop(): dbgYtProbe MAN 2 = '" + p1
                             + "' (neu con 'playing' -> doStop() KHONG dung YouTube)");

                        toggleOutput(); // dong han man 2 - NGHI VAN #2: setLiveSource(None) co dung that khong
                        logf(QString("Da goi toggleOutput() (dong man 2). m_outputOpen=%1").arg(m_outputOpen));

                        QTimer::singleShot(1500, this, [this, logf]() {
                            m_output->dbgYtProbe([this, logf](QString p2) {
                                const bool stoppedForReal = (p2 == "none");
                                // Assert THEM theo dung yeu cau: liveSource() PHAI ve None,
                                // va URL webview PHAI dung la "about:blank" (khong chi suy
                                // luan qua DOM/"none").
                                const bool liveSourceOk =
                                    (m_output->liveSource() == OutputWindow::LiveSource::None);
                                const QString url = m_output->dbgYtCurrentUrl();
                                const bool urlOk = (url == QLatin1String("about:blank"));
                                logf("SAU khi dong man 2: dbgYtProbe MAN 2 = '" + p2
                                     + "'  " + (stoppedForReal
                                                    ? "=> PASS (ve about:blank that, khong con <video> = khong con tieng)"
                                                    : "=> FAIL (van con <video> that - nghi ngo con tieng)"));
                                logf(QString("liveSource()==None? %1  %2")
                                         .arg(liveSourceOk)
                                         .arg(liveSourceOk ? "PASS" : "FAIL"));
                                logf(QString("url webview man 2 = '%1'  mong 'about:blank'  %2")
                                         .arg(url)
                                         .arg(urlOk ? "PASS" : "FAIL"));
                                // recentlyAudible() co do tre an toan (grace period) rieng cua
                                // Chromium de tranh giat icon loa - doi them truoc khi doc, neu
                                // khong co the bao FAIL GIA dù am thanh da tat that.
                                QTimer::singleShot(1800, this, [this, logf, stoppedForReal, liveSourceOk, urlOk]() {
                                    const bool audible = m_output->dbgYtIsAudible();
                                    logf(QString("recentlyAudible() (sau tong ~3.3s) = %1  (mong 0)  %2")
                                             .arg(audible)
                                             .arg(!audible ? "PASS" : "FAIL"));
                                    const bool ok = stoppedForReal && liveSourceOk && urlOk && !audible;
                                    logf(ok ? "TONG KET: PASS" : "TONG KET: FAIL");
                                    QTimer::singleShot(300, qApp, &QCoreApplication::quit);
                                });
                            });
                        });
                    });
                });
            });
        });
    });
}

void ControlWindow::runCloseOutputYtNoStopTest()
{
    // TẠM — biến thể CÔ LẬP của runCloseOutputYtTest(): KHÔNG bấm doStop()
    // truoc, di thang tu "YouTube dang phat" sang "dong man 2" — vi
    // doStop() cua ban test truoc GOI m_output->stopStage() (setLiveSource
    // generic, dung ca YouTube) nen co the che mat bug that su nam RIENG o
    // closeOutput(), neu co.
    const QString out = QDir::tempPath() + "/closeoutputyt_nostop_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput();

    QTimer::singleShot(1000, this, [this, logf]() {
        m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));
        logf("Da phat YouTube.");

        QTimer::singleShot(15000, this, [this, logf]() {
            m_output->dbgYtProbe([this, logf](QString p0) {
                logf("Truoc khi dong man 2 (KHONG bam Dung): dbgYtProbe = '" + p0 + "' (mong 'playing')");

                toggleOutput(); // dong thang, khong qua doStop()
                logf(QString("Da goi toggleOutput() (dong man 2 truc tiep). m_outputOpen=%1").arg(m_outputOpen));

                // recentlyAudible() co do tre tat tu nhien cua Chromium (tranh
                // giat icon loa tren tab) - doi du lau de khong bi false-negative.
                QTimer::singleShot(3000, this, [this, logf]() {
                    m_output->dbgYtProbe([this, logf](QString p1) {
                        const bool stoppedForReal = (p1 == "none");
                        const bool outAudible = m_output->dbgYtIsAudible();
                        const bool previewAudible = m_ytPreview->dbgIsAudible();
                        logf("SAU khi dong man 2: dbgYtProbe = '" + p1 + "'  "
                             + (stoppedForReal ? "=> PASS (ve about:blank that)"
                                              : "=> FAIL (van con <video> that - dung nghi ngo cua bug report)"));
                        logf(QString("dbgYtIsAudible() MAN 2 (m_output) = %1 (mong 0)").arg(outAudible));
                        logf(QString("dbgIsAudible() KHUNG DUYET (m_ytPreview) = %1 (mong 0)").arg(previewAudible));
                        logf(QString("hasLive() sau khi dong = %1").arg(m_ytQueuePanel->hasLive()));
                        const bool ok = stoppedForReal && !outAudible && !previewAudible;
                        logf(ok ? "TONG KET: PASS" : "TONG KET: FAIL");
                        QTimer::singleShot(300, qApp, &QCoreApplication::quit);
                    });
                });
            });
        });
    });
}

void ControlWindow::runCueLoopScenarioTest()
{
    // TẠM (BUG 2) — theo đúng phương pháp người dùng yêu cầu: chạy Kịch bản A
    // (CHỈ Program Monitor/preview, KHÔNG mở màn 2) rồi Kịch bản B (preview +
    // màn 2 cùng mở), đếm số lần "Lặp" thật sự xảy ra (vị trí phát giảm đột
    // ngột = vừa seek về đầu) ở CẢ HAI kịch bản để xác định đúng Nghi phạm 1
    // (m_cueEndSignalled/loop-seek tự nó kẹt, không liên quan preview/output)
    // hay Nghi phạm 2 (chỉ lỗi khi màn 2 đang mở). Dùng video ngắn ~5s
    // (ve_short.mp4, cắt từ ve_a.mp4 bằng ffmpeg) để thấy được NHIỀU vòng lặp
    // trong thời gian ngắn.
    const QString out = QDir::tempPath() + "/cueloopscenario_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };

    showVideoPage();
    addFiles({QDir::tempPath() + "/ve_short.mp4"});
    if (m_state->cues.isEmpty()) {
        logf("FAIL - khong co cue (thieu file ve_short.mp4 o %TEMP%?)");
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        return;
    }
    m_state->cues[0].endBehavior = QStringLiteral("loop");

    armCue(0);
    playCue(0);
    logf("Kich ban A (CHI preview, KHONG mo man 2): theo doi 40s...");

    auto *dropsA = new int(0);
    auto *lastA = new qint64(0);
    auto *elapsedA = new QElapsedTimer;
    elapsedA->start();
    auto *pollA = new QTimer(this);
    pollA->setInterval(200);
    connect(pollA, &QTimer::timeout, this, [this, logf, dropsA, lastA, pollA, elapsedA]() {
        const qint64 t = m_preview->liveTimeMs();
        if (t < *lastA - 1000) // giam dot ngot -> vua loop-seek ve dau
            ++*dropsA;
        *lastA = t;
        if (elapsedA->elapsed() >= 40000) {
            pollA->stop();
            const int a = *dropsA;
            logf(QString("Kich ban A: so lan loop trong 40s = %1 (~5s/video -> mong >= 6)").arg(a));

            if (m_screenBox->count() > 0)
                m_screenBox->setCurrentIndex(0);
            toggleOutput();
            QTimer::singleShot(500, this, [this, logf, a]() {
                playCue(0); // phat lai tu dau - lan nay ca preview LAN output
                logf("Kich ban B (preview + man 2 cung mo): theo doi 40s...");

                auto *dropsBPrev = new int(0);
                auto *lastBPrev = new qint64(0);
                auto *dropsBOut = new int(0);
                auto *lastBOut = new qint64(0);
                auto *elapsedB = new QElapsedTimer;
                elapsedB->start();
                auto *pollB = new QTimer(this);
                pollB->setInterval(200);
                connect(pollB, &QTimer::timeout, this,
                        [this, logf, a, dropsBPrev, lastBPrev, dropsBOut, lastBOut, pollB, elapsedB]() {
                            const qint64 tp = m_preview->liveTimeMs();
                            if (tp < *lastBPrev - 1000)
                                ++*dropsBPrev;
                            *lastBPrev = tp;
                            const qint64 to = m_output->dbgStageTimeMs();
                            if (to < *lastBOut - 1000)
                                ++*dropsBOut;
                            *lastBOut = to;
                            if (elapsedB->elapsed() >= 40000) {
                                pollB->stop();
                                const int bPrev = *dropsBPrev, bOut = *dropsBOut;
                                logf(QString("Kich ban B: so lan loop PREVIEW=%1  OUTPUT=%2 trong 40s")
                                         .arg(bPrev)
                                         .arg(bOut));
                                const bool aOk = a >= 3;
                                const bool bOk = bPrev >= 3 && bOut >= 3;
                                logf(aOk ? "Kich ban A: PASS (lap nhieu lan)" : "Kich ban A: FAIL (dung som/chi 1 lan)");
                                logf(bOk ? "Kich ban B: PASS (lap nhieu lan ca 2 ben)"
                                        : "Kich ban B: FAIL (dung som/chi 1 lan o it nhat 1 ben)");
                                if (aOk && !bOk)
                                    logf("=> KET LUAN: Nghi pham 2 (chi loi khi mo man 2) - sua signal wiring");
                                else if (!aOk && !bOk)
                                    logf("=> KET LUAN: Nghi pham 1 (loi ca khi KHONG mo man 2, "
                                         "khong lien quan preview/output) - sua trong VideoStage/loop guard");
                                else if (aOk && bOk)
                                    logf("=> KET LUAN: KHONG tai hien duoc bug - ca 2 kich ban deu lap dung binh thuong");
                                else
                                    logf("=> KET LUAN: A cung fail nhe (khong hoan toan sach) - can xem xet ca 2 nghi pham");
                                logf((aOk && bOk) ? "TONG KET: PASS" : "TONG KET: FAIL");
                                QTimer::singleShot(300, qApp, &QCoreApplication::quit);
                            }
                        });
                pollB->start();
            });
        }
    });
    pollA->start();
}

void ControlWindow::runCueNextScenarioTest()
{
    // TẠM (BUG 2, phần 3 theo yêu cầu) — xác nhận "Kế tiếp" vẫn đúng ở CẢ 2
    // kịch bản (chỉ preview, và preview+màn2) sau khi sửa biên an toàn ở
    // onLivePosition() — nhánh "next" không đụng gì tới sửa đổi đó nhưng vẫn
    // cần xác nhận lại đủ theo đúng yêu cầu, không suy diễn.
    const QString out = QDir::tempPath() + "/cuenextscenario_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };

    showVideoPage();
    addFiles({QDir::tempPath() + "/ve_short.mp4", QDir::tempPath() + "/ve_short.mp4"});
    if (m_state->cues.size() < 2) {
        logf("FAIL - khong du 2 cue");
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        return;
    }
    m_state->cues[0].endBehavior = QStringLiteral("next");
    m_state->cues[1].endBehavior = QStringLiteral("next");

    armCue(0);
    playCue(0);
    logf("Kich ban A (CHI preview): da GO cue 0, doi tu chuyen sang cue 1...");

    QTimer::singleShot(7000, this, [this, logf]() {
        const bool aOk = (m_live == 1);
        logf(QString("Kich ban A: m_live=%1 (mong 1)  %2").arg(m_live).arg(aOk ? "PASS" : "FAIL"));

        if (m_screenBox->count() > 0)
            m_screenBox->setCurrentIndex(0);
        toggleOutput();
        QTimer::singleShot(500, this, [this, logf, aOk]() {
            armCue(0);
            playCue(0);
            logf("Kich ban B (preview+man2): da GO lai cue 0, doi tu chuyen sang cue 1...");

            QTimer::singleShot(7000, this, [this, logf, aOk]() {
                const bool bOk = (m_live == 1) && (m_output->dbgStageTimeMs() >= 0)
                    && m_output->liveSource() == OutputWindow::LiveSource::Video;
                logf(QString("Kich ban B: m_live=%1 (mong 1) output.liveSource=Video? %2  %3")
                         .arg(m_live)
                         .arg(m_output->liveSource() == OutputWindow::LiveSource::Video)
                         .arg(bOk ? "PASS" : "FAIL"));
                logf((aOk && bOk) ? "TONG KET: PASS" : "TONG KET: FAIL");
                QTimer::singleShot(300, qApp, &QCoreApplication::quit);
            });
        });
    });
}

void ControlWindow::runControlWindowCloseTest()
{
    // TẠM — BUG report: đóng CỬA SỔ ĐIỀU KHIỂN (không phải nút tắt màn 2)
    // trong khi màn 2 đang mở + phát YouTube -> trước fix, tiến trình sống
    // mồ côi vô thời hạn (OutputWindow là cửa sổ top-level riêng vẫn hiển thị
    // -> quitOnLastWindowClosed không kích hoạt). Log trạng thái TRƯỚC khi
    // đóng rồi gọi close() thật (đúng đường closeEvent()) — bằng chứng THẬT
    // là tiến trình có tự thoát hẳn hay không, kiểm tra từ BÊN NGOÀI qua
    // tasklist (không thể log "sau" bên trong nếu tiến trình đã thoát).
    const QString out = QDir::tempPath() + "/controlwindowclose_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput();

    QTimer::singleShot(1200, this, [this, logf]() {
        m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));
        QTimer::singleShot(3000, this, [this, logf]() {
            logf(QString("Truoc khi dong ControlWindow: m_outputOpen=%1 hasLive=%2 output.isVisible=%3")
                     .arg(m_outputOpen)
                     .arg(m_ytQueuePanel->hasLive())
                     .arg(m_output->isVisible()));
            logf("Goi close() that (dung duong closeEvent that su nguoi dung bam X)...");
            close();
        });
    });
}

void ControlWindow::runYtShutdownAudioTest()
{
    // TẠM — dùng ĐÚNG API khách quan QWebEnginePage::recentlyAudible +
    // recentlyAudibleChanged(bool) (không suy luận qua "còn tiến trình hay
    // không", không dựa vào tai người test) cho CẢ 2 con đường tắt màn 2:
    //   A) toggle "Mở màn trình chiếu" trong lúc app vẫn chạy (đã test PASS
    //      trước đó — verify lại cho chắc).
    //   B) đóng SẠCH CẢ APP CHÍNH (gọi close() thật, đúng đường người dùng
    //      bấm X) — CON ĐƯỜNG CHƯA TỪNG được đo bằng API này trước đó.
    // Nối trực tiếp signal recentlyAudibleChanged TRƯỚC khi đóng, để bắt
    // được TỪNG lần chuyển đổi THẬT trong lúc app đang tắt dần, ghi ra file
    // NGAY LẬP TỨC (không đợi tiến trình sống sót mới ghi được).
    const QString out = QDir::tempPath() + "/ytshutdownaudio_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    auto *elapsed = new QElapsedTimer;
    elapsed->start();

    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput();

    QTimer::singleShot(1200, this, [this, logf, elapsed]() {
        m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));

        // 15s: mốc thời gian ĐÃ XÁC NHẬN đủ cho loadDirectFullscreen() thật
        // sự vào trạng thái playing (xem Round 26 --testlivemonitor) — dùng
        // đúng mốc này, không đoán lại từ đầu.
        QTimer::singleShot(15000, this, [this, logf, elapsed]() {
            const bool audibleBefore = m_output->dbgYtIsAudible();
            logf(QString("[t=%1ms] Truoc Kich ban A: recentlyAudible() = %2 (mong 1)")
                     .arg(elapsed->elapsed())
                     .arg(audibleBefore));

            // --- Kịch bản A: toggle tắt màn trình chiếu, app VẪN CHẠY ---
            toggleOutput();
            // 3s: mốc đã xác nhận đủ cho recentlyAudible() rã grace period
            // riêng của Chromium (Round 28 --testcloseoutputytnostop).
            QTimer::singleShot(3000, this, [this, logf, elapsed, audibleBefore]() {
                const bool audibleAfterA = m_output->dbgYtIsAudible();
                logf(QString("[t=%1ms] SAU Kich ban A (toggle tat man, app van chay): "
                             "recentlyAudible() = %2 (mong 0)  %3")
                         .arg(elapsed->elapsed())
                         .arg(audibleAfterA)
                         .arg(!audibleAfterA ? "PASS" : "FAIL"));

                // --- Kịch bản B: mở lại, phát lại, rồi ĐÓNG SẠCH CẢ APP ---
                if (m_screenBox->count() > 0)
                    m_screenBox->setCurrentIndex(0);
                toggleOutput();
                QTimer::singleShot(500, this, [this, logf, elapsed, audibleBefore, audibleAfterA]() {
                    m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));
                    QTimer::singleShot(15000, this, [this, logf, elapsed, audibleBefore, audibleAfterA]() {
                        const bool audibleBeforeB = m_output->dbgYtIsAudible();
                        logf(QString("[t=%1ms] Truoc Kich ban B: recentlyAudible() = %2 (mong 1)")
                                 .arg(elapsed->elapsed())
                                 .arg(audibleBeforeB));

                        // Nối signal TRƯỚC khi đóng - bắt mọi lần chuyển đổi THẬT trong
                        // lúc app đang tắt dần, ghi thẳng ra file (không đợi tiến trình
                        // sống sót).
                        m_output->dbgYtConnectAudibleChanged([logf, elapsed](bool a) {
                            logf(QString("[t=%1ms] *** recentlyAudibleChanged(%2) *** (bat duoc TRONG luc dong app)")
                                     .arg(elapsed->elapsed())
                                     .arg(a));
                        });

                        logf(QString("[t=%1ms] Goi close() THAT (dung duong nguoi dung bam X dong ca app)...")
                                 .arg(elapsed->elapsed()));
                        logf(QString("TOM TAT: KichBanA_truoc=%1 KichBanA_sau=%2(mong0) KichBanB_truoc=%3(mong1) "
                                     "-> xem cac dong *** ben tren de biet KichBanB co tat dung khong")
                                 .arg(audibleBefore)
                                 .arg(audibleAfterA)
                                 .arg(audibleBeforeB));
                        close();
                    });
                });
            });
        });
    });
}

void ControlWindow::runWidescreenFitTest()
{
    // TẠM — kiểm tra chế độ "Widescreen" (fitMode="stretch") mới thêm: phải
    // LẤP ĐẦY đúng khung (không viền đen như contain, không cắt bớt như
    // cover) bất kể tỉ lệ khung hình gốc khác tỉ lệ khung chiếu thế nào. Test
    // thuần hình học qua StageCompositor::dbgTargetRect(), không cần phát
    // media thật (contain/cover/stretch đều là hàm xác định, không phụ
    // thuộc trạng thái runtime).
    const QString out = QDir::tempPath() + "/widescreenfit_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };

    bool allOk = true;
    // Khung chiếu 1920x1080 (16:9), khung hình gốc 4:3 (640x480) - lệch tỉ lệ
    // rõ rệt, đúng kiểu tình huống "widescreen" cần dùng tới.
    const QSize frame4x3(640, 480);
    const QRect box1080p(0, 0, 1920, 1080);
    Cue c;

    c.fitMode = "stretch";
    const QRectF rStretch = StageCompositor::dbgTargetRect(frame4x3, box1080p, c);
    const bool stretchOk = qFuzzyCompare(rStretch.width(), 1920.0) && qFuzzyCompare(rStretch.height(), 1080.0)
        && qFuzzyCompare(rStretch.x(), 0.0) && qFuzzyCompare(rStretch.y(), 0.0);
    logf(QString("stretch: rect=(%1,%2 %3x%4)  mong (0,0 1920x1080)  %5")
             .arg(rStretch.x()).arg(rStretch.y()).arg(rStretch.width()).arg(rStretch.height())
             .arg(stretchOk ? "PASS" : "FAIL"));
    allOk = allOk && stretchOk;

    // Doi chieu: contain phai ra 1 anh NHO HON box (co vien den), cover phai
    // TRAN box nhung phai CAT bot (kich thuoc mot chieu > box).
    c.fitMode = "contain";
    const QRectF rContain = StageCompositor::dbgTargetRect(frame4x3, box1080p, c);
    const bool containOk = rContain.width() < 1920.0 && qFuzzyCompare(rContain.height(), 1080.0);
    logf(QString("contain (doi chieu): rect=%1x%2  mong rong<1920, cao=1080  %3")
             .arg(rContain.width()).arg(rContain.height()).arg(containOk ? "PASS" : "FAIL"));
    allOk = allOk && containOk;

    c.fitMode = "cover";
    const QRectF rCover = StageCompositor::dbgTargetRect(frame4x3, box1080p, c);
    const bool coverOk = qFuzzyCompare(rCover.width(), 1920.0) && rCover.height() > 1080.0;
    logf(QString("cover (doi chieu): rect=%1x%2  mong rong=1920, cao>1080 (bi crop)  %3")
             .arg(rCover.width()).arg(rCover.height()).arg(coverOk ? "PASS" : "FAIL"));
    allOk = allOk && coverOk;

    // Khung 16:9 khop dung tren khung chieu 16:9 - stretch/contain/cover phai
    // ra CUNG 1 ket qua (khong meo, khong crop, khong vien den) vi ty le trung khop.
    const QSize frame16x9(1280, 720);
    c.fitMode = "stretch";
    const QRectF rMatch = StageCompositor::dbgTargetRect(frame16x9, box1080p, c);
    const bool matchOk = qFuzzyCompare(rMatch.width(), 1920.0) && qFuzzyCompare(rMatch.height(), 1080.0);
    logf(QString("stretch (ty le khop 16:9->16:9): rect=%1x%2  mong dung 1920x1080  %3")
             .arg(rMatch.width()).arg(rMatch.height()).arg(matchOk ? "PASS" : "FAIL"));
    allOk = allOk && matchOk;

    logf(allOk ? "TONG KET: PASS" : "TONG KET: FAIL");
    QTimer::singleShot(200, qApp, &QCoreApplication::quit);
}

void ControlWindow::runYtLoopRepeatTest()
{
    // TẠM: sửa bug "Lặp chỉ chạy 1 lần rồi đứng im" — handleEnded() nhánh loop
    // không đổi m_liveId (vẫn cùng video) nên guard chặn-trùng (so theo
    // videoId) coi lần "hết video" THẬT TIẾP THEO là bản lặp của lần trước,
    // im lặng bỏ qua mãi mãi. Fix: xoá m_endHandledFor sau 1.5s (đủ để vẫn
    // chặn được 'ended' bắn trùng lặp tức thời thật). Đếm số lần
    // loadDirectFullscreen() thật sự chạy (dbgLoadDirectFullscreenCount) để
    // biết đúng lúc nào bị chặn / không bị chặn, không đoán qua currentVideoId
    // (vốn không đổi khi loop nên không phân biệt được reload hay bị chặn).
    const QString out = QDir::tempPath() + "/ytlooprepeat_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput();

    QTimer::singleShot(1200, this, [this, logf]() {
        m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));
        m_ytQueuePanel->dbgSetEndBehavior(QStringLiteral("loop"));

        QTimer::singleShot(1000, this, [this, logf]() {
            const int base = m_output->dbgYtLoadDirectCount();
            logf(QString("Base: dbgYtLoadDirectCount=%1").arg(base));

            // Lan 1: "het video" that -> phai reload (loop lan 1).
            m_output->dbgFireYoutubeEnded();
            QTimer::singleShot(300, this, [this, logf, base]() {
                const int c1 = m_output->dbgYtLoadDirectCount();
                const bool ok1 = c1 == base + 1;
                logf(QString("Sau ended lan 1: count=%1 (mong %2)  %3")
                         .arg(c1).arg(base + 1).arg(ok1 ? "PASS" : "FAIL"));

                // Lan 2: ban trung lap TUC THOI (<1.5s) - PHAI van bi chan
                // (giu dung tac dung goc cua guard, khong pha no).
                m_output->dbgFireYoutubeEnded();
                QTimer::singleShot(300, this, [this, logf, base, ok1, c1]() {
                    const int c2 = m_output->dbgYtLoadDirectCount();
                    const bool ok2 = c2 == c1; // khong tang - van bi chan
                    logf(QString("Sau ended lan 2 (tuc thoi, <1.5s): count=%1 (mong %2 - van bi chan)  %3")
                             .arg(c2).arg(c1).arg(ok2 ? "PASS" : "FAIL"));

                    // Lan 3: doi qua 1.5s (chu ky lap that tiep theo) - PHAI
                    // duoc xu ly, KHONG con bi chan nham nua (day la bug vua sua).
                    QTimer::singleShot(1800, this, [this, logf, base, ok1, ok2, c2]() {
                        m_output->dbgFireYoutubeEnded();
                        QTimer::singleShot(300, this, [this, logf, base, ok1, ok2, c2]() {
                            const int c3 = m_output->dbgYtLoadDirectCount();
                            const bool ok3 = c3 == c2 + 1;
                            logf(QString("Sau ended lan 3 (cach lan 2 >1.5s): count=%1 (mong %2 - KHONG con bi "
                                         "chan nham)  %3")
                                     .arg(c3).arg(c2 + 1).arg(ok3 ? "PASS" : "FAIL"));
                            const bool allOk = ok1 && ok2 && ok3;
                            logf(allOk ? "TONG KET: PASS" : "TONG KET: FAIL");
                            QTimer::singleShot(300, qApp, &QCoreApplication::quit);
                        });
                    });
                });
            });
        });
    });
}

void ControlWindow::runYtLoopRealCyclesTest()
{
    // TẠM: test THẬT (không mô phỏng) cho fix "Lặp chỉ chạy 1 lần" — phát 1
    // video YouTube NGẮN thật (jNQXAC9IVRw "Me at the zoo", ~19s, vĩnh viễn
    // còn trên YouTube), để 'ended' tự bắn ra THẬT qua nhiều vòng lặp liên
    // tiếp KHÔNG can thiệp gì, theo dõi dbgYtLoadDirectCount() mỗi 250ms để
    // biết CHÍNH XÁC lúc nào 1 lần reload thật sự xảy ra. Nếu bug cũ còn:
    // đúng 1 lần reload rồi đứng im mãi. Nếu có double-fire (rủi ro do
    // youtube_hook.js tự kiểm tra lại <video> mỗi 1s, SPA có thể thay thẻ):
    // sẽ thấy 2 lần reload cách nhau RẤT GẦN (<< 19s thật) ngay sau nhau.
    const QString out = QDir::tempPath() + "/ytloopreal_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput();

    QTimer::singleShot(1200, this, [this, logf]() {
        m_ytQueuePanel->addAndPlay(QStringLiteral("jNQXAC9IVRw"));
        m_ytQueuePanel->dbgSetEndBehavior(QStringLiteral("loop"));
        logf("Da phat jNQXAC9IVRw (~19s), endBehavior=loop. Theo doi 80s...");

        auto *elapsed = new QElapsedTimer;
        elapsed->start();
        auto *lastCount = new int(-1);
        auto *lastChangeMs = new qint64(0);
        auto *transitions = new QVector<qint64>; // khoang cach (ms) giua cac lan reload lien tiep
        auto *poll = new QTimer(this);
        poll->setInterval(250);
        connect(poll, &QTimer::timeout, this, [this, logf, elapsed, lastCount, lastChangeMs, transitions, poll]() {
            const int c = m_output->dbgYtLoadDirectCount();
            const qint64 now = elapsed->elapsed();
            if (*lastCount < 0) {
                *lastCount = c; // mốc ban đầu (lần load đầu tiên lúc addAndPlay)
                *lastChangeMs = now;
            } else if (c != *lastCount) {
                const qint64 gap = now - *lastChangeMs;
                transitions->push_back(gap);
                logf(QString("[t=%1ms] reload lan thu %2 - cach lan truoc %3ms")
                         .arg(now).arg(transitions->size() + 1).arg(gap));
                *lastCount = c;
                *lastChangeMs = now;
            }
            if (now >= 80000) {
                poll->stop();
                const int totalReloads = transitions->size() + 1; // +1 cho lan phat dau tien
                // Video ~19s -> ky vong khoang 80/19 ~ 4 lan (dung sai +-1).
                // Neu co double-fire (bug cu chua sua het hoac guard qua yeu):
                // se thay >=1 khoang cach RAT NGAN (<5s, qua xa so voi ~19s that).
                bool anyTooShort = false;
                for (qint64 gap : *transitions)
                    if (gap < 5000)
                        anyTooShort = true;
                const bool notStuck = transitions->size() >= 2; // phai lap duoc >=3 lan tong cong (>=2 chuyen tiep sau lan dau)
                logf(QString("Tong so lan reload trong 80s: %1 (mong ~4, dao dong +-1)").arg(totalReloads));
                logf(notStuck ? "=> PASS: Lap duoc NHIEU lan lien tiep (khong dung lai sau 1 lan nhu bug cu)"
                              : "=> FAIL: Lap chi chay <=1 lan roi dung im (bug cu VAN CON)");
                logf(!anyTooShort ? "=> PASS: khong co khoang cach reload nao qua ngan (khong thay double-fire)"
                                  : "=> FAIL: co khoang cach reload << 19s that -> nghi double-fire that");
                logf((notStuck && !anyTooShort) ? "TONG KET: PASS" : "TONG KET: FAIL");
                QTimer::singleShot(300, qApp, &QCoreApplication::quit);
            }
        });
        poll->start();
    });
}

void ControlWindow::runYtEndedSyncTest()
{
    // TẠM: B1 làm m_preview thôi mirror video live -> handleEnded() (auto
    // next/loop khi hết video) trước đây CHỈ nghe m_preview->ended() sẽ KHÔNG
    // BAO GIỜ chạy khi màn chiếu đang mở nữa (mất hẳn tự next/loop khi live
    // qua output — lỗi phát hiện thêm trong lúc tiếp tục refactor, không nằm
    // trong 7 mục consolidated-fixes.md, sửa cùng lúc vì cùng nguyên nhân
    // gốc B1). Test wiring thật (OutputWindow::youtubeEnded ->
    // YtQueuePanel::syncEndedFromOutput -> handleEnded()) bằng
    // dbgFireYoutubeEnded(), không cần đợi video phát hết thật.
    const QString out = QDir::tempPath() + "/ytendedsync_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput();

    QTimer::singleShot(1200, this, [this, logf]() {
        m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ")); // queue=[video1], live=video1 (idx 0)
        // Thêm thẳng 1 mục thứ 2 vào hàng chờ (KHÔNG qua addAndPlay - addAndPlay
        // luôn phát NGAY nên video vừa thêm sẽ thành live, không phải "bài tiếp
        // theo" nữa) - để nextYt() có chỗ mà tiến tới (idx 1).
        YtItem second;
        second.id = QUuid::createUuid().toString(QUuid::Id128);
        second.name = QStringLiteral("Me at the zoo (test)");
        second.videoId = QStringLiteral("jNQXAC9IVRw");
        m_state->ytQueue.push_back(second);

        QTimer::singleShot(2000, this, [this, logf]() {
            // --- Kich ban NEXT: het video phai chuyen sang bai tiep theo ---
            m_ytQueuePanel->dbgSetEndBehavior(QStringLiteral("next"));
            const QString beforeId = m_ytQueuePanel->currentVideoId();
            logf("Truoc ended (endBehavior=next): currentVideoId=" + beforeId);
            m_output->dbgFireYoutubeEnded();

            QTimer::singleShot(800, this, [this, logf, beforeId]() {
                const QString afterId = m_ytQueuePanel->currentVideoId();
                const bool hasLiveNow = m_ytQueuePanel->hasLive();
                const bool advanced = hasLiveNow && afterId != beforeId;
                logf(QString("SAU ended (next): currentVideoId=%1 hasLive=%2  %3")
                         .arg(afterId)
                         .arg(hasLiveNow)
                         .arg(advanced ? "=> PASS (da tu chuyen bai tiep theo)"
                                      : "=> FAIL (khong tu chuyen bai - mat sync ended)"));

                // --- Kich ban STOP: het video phai dung han, khong con live ---
                // (yeu cau kiem tra them tu nguoi dung khi doi mat fix "loop"
                // — xac nhan nhanh stop/next KHONG bi anh huong, chi dung
                // dung nhanh "loop" trong handleEnded()).
                m_ytQueuePanel->dbgSetEndBehavior(QStringLiteral("stop"));
                m_output->dbgFireYoutubeEnded();
                QTimer::singleShot(800, this, [this, logf, advanced]() {
                    const bool stopped = !m_ytQueuePanel->hasLive();
                    logf(QString("SAU ended (stop): hasLive=%1  %2")
                             .arg(m_ytQueuePanel->hasLive())
                             .arg(stopped ? "=> PASS (da dung han)" : "=> FAIL (van con live)"));
                    logf((advanced && stopped) ? "TONG KET: PASS" : "TONG KET: FAIL");
                    QTimer::singleShot(300, qApp, &QCoreApplication::quit);
                });
            });
        });
    });
}

void ControlWindow::runYtBlankFsRetryTest()
{
    // TẠM (B3): loadDirectFullscreen() gắn m_fallbackConn (loadFinished ->
    // armFullscreenFitRetry() -> khởi động m_fsRetry). Gọi hideYoutube() (dẫn
    // tới blank()) rồi đợi about:blank load xong — TRƯỚC fix, listener cũ vẫn
    // sống nên bắn nhầm armFullscreenFitRetry() lần nữa trên trang trống ->
    // m_fsRetry chạy lại vô ích ~4.5s. SAU fix, listener đã bị gỡ ngay trong
    // blank() -> m_fsRetry phải đứng yên.
    const QString out = QDir::tempPath() + "/ytblankfsretry_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput();

    QTimer::singleShot(1200, this, [this, logf]() {
        m_output->dbgLoadDirectFullscreen(QStringLiteral("dQw4w9WgXcQ"));
        logf("Da goi dbgLoadDirectFullscreen() - gan m_fallbackConn.");

        // Đợi đủ để fsRetry tự chạy xong vòng đầu (tìm thấy #movie_player, fit
        // xong, tự stop) trước khi blank() — mô phỏng đúng tình huống thật
        // (phát xong rồi mới Stop), không phải bắt lúc retry còn dở dang.
        QTimer::singleShot(8000, this, [this, logf]() {
            const bool retryBeforeBlank = m_output->dbgYtFsRetryActive();
            logf(QString("Truoc blank(): fsRetry active=%1 (mong 0 - da tu dung sau khi fit xong)")
                     .arg(retryBeforeBlank));

            m_output->hideYoutube(); // -> setLiveSource(None) -> stopVideo()+blank() ben trong
            logf("Da goi hideYoutube() (-> blank()).");

            // about:blank load xong rat nhanh (~vai chuc ms) - doi du de thay
            // ro neu listener cu con song se bam lai armFullscreenFitRetry().
            QTimer::singleShot(1500, this, [this, logf]() {
                const bool retryAfterBlank = m_output->dbgYtFsRetryActive();
                logf(QString("1.5s SAU blank(): fsRetry active=%1  %2")
                         .arg(retryAfterBlank)
                         .arg(!retryAfterBlank
                                  ? "=> PASS (khong con retry du thua tren trang trong)"
                                  : "=> FAIL (listener cu van song, retry chay nham vao about:blank)"));
                logf(!retryAfterBlank ? "TONG KET: PASS" : "TONG KET: FAIL");
                QTimer::singleShot(300, qApp, &QCoreApplication::quit);
            });
        });
    });
}

void ControlWindow::runYtSeekGuardTest()
{
    // TẠM (B2): xác nhận syncProgressFromOutput() bị chặn KHÔNG emit progress()
    // trong lúc setSeeking(true) (mô phỏng VJ đang kéo tay thanh tua), dù màn
    // chiếu vẫn đang phát thật (vị trí output vẫn tăng liên tục phía sau).
    // Đo qua m_timeLbl (KHÔNG có guard m_userScrubbing sẵn có như m_seek ->
    // đây mới là nơi lộ bug "ghi đè" thật nếu thiếu m_seeking ở YtQueuePanel).
    const QString out = QDir::tempPath() + "/ytseekguard_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput();

    QTimer::singleShot(1200, this, [this, logf]() {
        m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));

        QTimer::singleShot(15000, this, [this, logf]() {
            const QString t0 = m_timeLbl->text();
            logf("Truoc khi seeking: m_timeLbl = '" + t0 + "'");
            m_ytQueuePanel->setSeeking(true);

            QTimer::singleShot(3000, this, [this, logf, t0]() {
                const QString t1 = m_timeLbl->text();
                const bool frozen = (t1 == t0);
                logf(QString("Dang setSeeking(true) 3s sau: m_timeLbl = '%1'  %2")
                         .arg(t1)
                         .arg(frozen ? "=> PASS (dung yen, khong bi ghi de)"
                                     : "=> FAIL (van bi cap nhat trong luc dang keo)"));

                m_ytQueuePanel->setSeeking(false);
                QTimer::singleShot(2500, this, [this, logf, t0, frozen]() {
                    const QString t2 = m_timeLbl->text();
                    const bool resumed = (t2 != t0);
                    logf(QString("SAU setSeeking(false) 2.5s: m_timeLbl = '%1'  %2")
                             .arg(t2)
                             .arg(resumed ? "=> PASS (cap nhat lai binh thuong)"
                                          : "=> FAIL (khong cap nhat lai)"));
                    logf(frozen && resumed ? "TONG KET: PASS" : "TONG KET: FAIL");
                    QTimer::singleShot(300, qApp, &QCoreApplication::quit);
                });
            });
        });
    });
}

void ControlWindow::runLiveMonitorTest()
{
    // TẠM (B1): dùng ĐÚNG luồng thật (YtQueuePanel::addAndPlay ->playItem()->
    // airLoad->OutputWindow::showYoutube, KHÔNG đi tắt qua dbgLoadDirectFullscreen
    // như POC trước) để xác nhận (a) Live Monitor (m_liveView) ra được ảnh
    // thật, KHÔNG đen, (b) m_preview (khung duyệt) KHÔNG bị playItem() điều
    // hướng đi mất trong lúc video đang live.
    const QString out = QDir::tempPath() + "/livemonitor_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    auto sampleNonBlack = [](const QImage &img) -> int {
        if (img.isNull())
            return -1;
        const QImage im = img.convertToFormat(QImage::Format_RGB32);
        int count = 0;
        for (int y = 0; y < im.height(); y += 8) {
            const auto *line = reinterpret_cast<const QRgb *>(im.constScanLine(y));
            for (int x = 0; x < im.width(); x += 8) {
                const QRgb px = line[x];
                if (qRed(px) > 15 || qGreen(px) > 15 || qBlue(px) > 15)
                    ++count;
            }
        }
        return count;
    };

    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);

    // Đặt m_preview ở 1 URL duyệt bình thường TRƯỚC khi phát, để sau đó xác
    // nhận playItem() không điều hướng nó đi mất.
    m_ytPreview->browse();

    toggleOutput(); // mở màn 2

    QTimer::singleShot(1200, this, [this, logf, sampleNonBlack]() {
        logf("Truoc khi phat: URL m_preview = " + m_ytPreview->dbgCurrentUrl());
        // dQw4w9WgXcQ: video vinh vien con tren YouTube, vua xac nhan lai PLAYING
        // that (qua --ytoutblackdiag) o build nay - aqz-KE-bpKQ (dung o POC/test
        // truoc) gio khong con load duoc (co the video da bi go/han che vung).
        m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));
        logf("Da goi YtQueuePanel::addAndPlay() - dung dung luong that (playItem()).");

        // 15s: cùng mốc thời gian đã xác nhận đủ ở runYtOutputBlackDiag() (IFrame
        // API sẵn sàng + fallback nếu có + fit() retry) cho đúng video ID này.
        QTimer::singleShot(15000, this, [this, logf, sampleNonBlack]() {
            const bool visible = m_ytQueuePanel->dbgLiveViewVisible();
            const QPixmap pix = m_ytQueuePanel->dbgLiveViewPixmap();
            const int nb = sampleNonBlack(pix.toImage());
            pix.save(QDir::tempPath() + "/livemonitor_frame.png");
            logf(QString("Live Monitor: visible=%1  pixmap=%2x%3  non-black samples=%4 (mong > 0)")
                     .arg(visible)
                     .arg(pix.width())
                     .arg(pix.height())
                     .arg(nb));
            logf(QString("Man 2: isFullScreen=%1 isVisible=%2 geometry=(%3,%4 %5x%6)")
                     .arg(m_output->isFullScreen())
                     .arg(m_output->isVisible())
                     .arg(m_output->x())
                     .arg(m_output->y())
                     .arg(m_output->width())
                     .arg(m_output->height()));
            m_output->dbgYtProbe([logf](const QString &s) { logf("dbgYtProbe: " + s); });
            m_output->dbgYtVideoRect([logf](const QString &s) { logf("dbgYtVideoRect: " + s); });

            const QString previewUrl = m_ytPreview->dbgCurrentUrl();
            const bool previewOk = previewUrl.contains("youtube.com") && !previewUrl.contains("/watch");
            logf("SAU khi phat: URL m_preview = " + previewUrl
                 + (previewOk ? "  => PASS (m_preview KHONG bi dieu huong sang trang video)"
                              : "  => FAIL (m_preview bi chiem dung de mirror video)"));

            const bool ok = visible && nb > 0 && previewOk;
            logf(ok ? "TONG KET: PASS" : "TONG KET: FAIL");
            QTimer::singleShot(2000, qApp, &QCoreApplication::quit);
        });
    });
}

void ControlWindow::runYtGrabMonitorPoc()
{
    const QString out = QDir::tempPath() + "/ytgrabpoc_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    // Lấy mẫu lưới 15px, đếm số điểm KHÔNG đen (>15/255 ở ít nhất 1 kênh) —
    // cùng kỹ thuật đã dùng để phát hiện màn hình đen thật ở bug YouTube trước.
    auto sampleNonBlack = [](const QImage &img) -> int {
        if (img.isNull())
            return -1;
        const QImage im = img.convertToFormat(QImage::Format_RGB32);
        int count = 0;
        for (int y = 0; y < im.height(); y += 15) {
            const auto *line = reinterpret_cast<const QRgb *>(im.constScanLine(y));
            for (int x = 0; x < im.width(); x += 15) {
                const QRgb px = line[x];
                if (qRed(px) > 15 || qGreen(px) > 15 || qBlue(px) > 15)
                    ++count;
            }
        }
        return count;
    };

    m_switchPage(1);
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    toggleOutput(); // mở màn 2 fullscreen — showFullScreen() hiện tại (rủi ro DWM exclusive fullscreen)

    QTimer::singleShot(1000, this, [this, logf, sampleNonBlack]() {
        // Gọi THẲNG loadDirectFullscreen (POC) — KHÔNG qua YtQueuePanel/airLoad,
        // chưa đụng gì tới kiến trúc chính, chỉ để đo grabWindow().
        m_output->dbgLoadDirectFullscreen(QStringLiteral("aqz-KE-bpKQ"));
        logf("Da goi OutputWindow::dbgLoadDirectFullscreen(aqz-KE-bpKQ).");

        QTimer::singleShot(8000, this, [this, logf, sampleNonBlack]() {
            QScreen *scr = m_output->windowHandle() ? m_output->windowHandle()->screen() : nullptr;
            if (!scr)
                scr = QGuiApplication::primaryScreen();
            logf(QString("OutputWindow: isFullScreen=%1  geometry=(%2,%3 %4x%5)  screen=%6")
                     .arg(m_output->isFullScreen())
                     .arg(m_output->x()).arg(m_output->y())
                     .arg(m_output->width()).arg(m_output->height())
                     .arg(scr ? scr->name() : QStringLiteral("null")));

            // --- Cách 1: QScreen::grabWindow(winId) — đúng theo tài liệu tham khảo ---
            const QPixmap grab1 = scr ? scr->grabWindow(m_output->winId()) : QPixmap();
            const QImage img1 = grab1.toImage();
            const int nb1 = sampleNonBlack(img1);
            grab1.save(QDir::tempPath() + "/ytgrabpoc_screengrab.png");
            logf(QString("Cach 1 - QScreen::grabWindow(winId): kich thuoc=%1x%2  non-black samples=%3 (mong > 0)")
                     .arg(img1.width()).arg(img1.height()).arg(nb1));

            // --- Cách 2: QWidget::grab() — Qt tự render lại composite của widget ---
            const QPixmap grab2 = m_output->grab();
            const QImage img2 = grab2.toImage();
            const int nb2 = sampleNonBlack(img2);
            grab2.save(QDir::tempPath() + "/ytgrabpoc_widgetgrab.png");
            logf(QString("Cach 2 - QWidget::grab(): kich thuoc=%1x%2  non-black samples=%3 (mong > 0)")
                     .arg(img2.width()).arg(img2.height()).arg(nb2));

            const bool ok = nb1 > 0 || nb2 > 0;
            logf(ok ? "=> KET LUAN: it nhat 1 cach grab ra ANH THAT (khong den) -> POC OK, lam tiep phan dong bo 2 chieu."
                    : "=> KET LUAN: CA HAI cach deu ra anh DEN -> rui ro grabWindow() la CO THAT tren may nay, "
                     "can doi huong (vd showMaximized thay showFullScreen, hoac QWidget::grab() la duong chinh).");
            // Giữ tiến trình sống thêm để chụp màn hình ngoài xác nhận trực quan lần nữa.
            QTimer::singleShot(5000, qApp, &QCoreApplication::quit);
        });
    });
}

void ControlWindow::runCueMenuRaceTest()
{
    const QString out = QDir::tempPath() + "/cuemenurace_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    showVideoPage();
    addFiles({QDir::tempPath() + "/ve_a.mp4", QDir::tempPath() + "/ve_b.mp4"});
    QTimer::singleShot(800, this, [this, logf]() {
        logf("Truoc khi mo menu chuot phai + dua voi refresh()...");
        m_cueList->dbgRaceMenuVsRefresh(m_state->cues);
        // Nếu chạy được tới đây (dbgRaceMenuVsRefresh trả về, không crash) => PASS.
        logf("SAU khi menu dong lai (khong crash) => PASS");
        QTimer::singleShot(300, qApp, &QCoreApplication::quit);
    });
}

void ControlWindow::runDblClickStutterTest()
{
    // TẠM (A3): đo trực tiếp thời gian armCue() (đúng slot mà armRequested
    // gọi khi Release đầu tiên của double-click xảy ra) trên NHIỀU cue khác
    // nhau, dồn dập liên tục — nếu handler có I/O nặng (đọc lại file/metadata
    // mỗi lần click) sẽ lộ ra bằng thời gian 1 lần gọi bất thường lâu.
    const QString out = QDir::tempPath() + "/dblclickstutter_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    showVideoPage();
    QStringList files;
    for (int i = 0; i < 12; ++i)
        files << QDir::tempPath() + (i % 2 == 0 ? "/ve_a.mp4" : "/ve_b.mp4");
    addFiles(files);
    QTimer::singleShot(600, this, [this, logf]() {
        if (m_state->cues.size() < 12) {
            logf("FAIL - khong du cue");
            QTimer::singleShot(200, qApp, &QCoreApplication::quit);
            return;
        }
        // Đo RIÊNG armCue() (đúng việc mà Release đầu tiên của double-click
        // kích hoạt qua armRequested) — tách khỏi playCue() (việc CỐ Ý nặng vì
        // mở media thật, không phải đối tượng của mục A3 này).
        qint64 armMaxNs = 0, armSumNs = 0, goMaxNs = 0, goSumNs = 0;
        const int rounds = 60; // 60 lan arm+go dan xen nhieu cue = mo phong double-click lien tuc
        for (int n = 0; n < rounds; ++n) {
            const int idx = n % m_state->cues.size();
            QElapsedTimer t;
            t.start();
            armCue(idx); // dung slot that cua armRequested (Release dau tien)
            const qint64 armNs = t.nsecsElapsed();
            armSumNs += armNs;
            if (armNs > armMaxNs)
                armMaxNs = armNs;
            t.start();
            playCue(idx); // dung slot that cua goRequested (DblClick) - co y nang, khong tinh vao A3
            const qint64 goNs = t.nsecsElapsed();
            goSumNs += goNs;
            if (goNs > goMaxNs)
                goMaxNs = goNs;
        }
        const double armMaxMs = armMaxNs / 1e6, armAvgMs = (armSumNs / double(rounds)) / 1e6;
        const double goMaxMs = goMaxNs / 1e6, goAvgMs = (goSumNs / double(rounds)) / 1e6;
        logf(QString("armCue() rieng, 60 lan, %1 cue: max=%2 ms, avg=%3 ms")
                 .arg(m_state->cues.size())
                 .arg(armMaxMs, 0, 'f', 3)
                 .arg(armAvgMs, 0, 'f', 3));
        logf(QString("playCue() rieng (mo media that, KHONG thuoc pham vi A3): max=%1 ms, avg=%2 ms")
                 .arg(goMaxMs, 0, 'f', 3)
                 .arg(goAvgMs, 0, 'f', 3));
        // Nguong giat UI de nhan thay duoc bang mat thuong: ~50ms (1 lan click).
        // Chi ap dung nguong nay cho armCue() - doi tuong that su cua muc A3.
        logf(armMaxMs < 50.0 ? "PASS - armCue() khong gay giat UI (< 50ms moi lan)"
                             : "FAIL - armCue() co lan vuot nguong giat UI (>= 50ms)");
        QTimer::singleShot(300, qApp, &QCoreApplication::quit);
    });
}

void ControlWindow::runCaptureDupNameTest()
{
    // TẠM (A4): máy dev không có 2 card capture CÙNG TÊN để cắm thật -> test
    // trực tiếp logic dedupe/fallback thật (dbgBuildCaptureInfo(), gọi đúng
    // hàm nội bộ buildInfoFromRaw() mà enumerateVideoCaptureDevicesInfo()
    // dùng) bằng dữ liệu giả lập mô phỏng đúng 2 kịch bản nêu trong mục A4.
    const QString out = QDir::tempPath() + "/capturedupname_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };

    bool allOk = true;

    // Kich ban 1: 2 thiet bi CUNG TEN, CO DevicePath khac nhau (truong hop
    // pho bien nhat - 2 card USB that cam vao 2 cong khac nhau).
    {
        const QVector<CaptureDeviceInfo> r = dbgBuildCaptureInfo(
            {"USB Video Device", "USB Video Device"},
            {"\\\\?\\usb#vid_1234&pid_0001#port1", "\\\\?\\usb#vid_1234&pid_0001#port2"});
        const bool ok = r.size() == 2 && r[0].friendlyName == r[1].friendlyName
            && !r[0].deviceId.isEmpty() && !r[1].deviceId.isEmpty()
            && r[0].deviceId != r[1].deviceId;
        logf(QString("KB1 (2 thiet bi cung ten, co DevicePath khac nhau): %1 - id0=%2 id1=%3")
                 .arg(ok ? "PASS (2 thiet bi, deviceId khac nhau)" : "FAIL")
                 .arg(r.size() > 0 ? r[0].deviceId : "?", r.size() > 1 ? r[1].deviceId : "?"));
        allOk = allOk && ok;
    }

    // Kich ban 2: 2 thiet bi CUNG TEN, KHONG doc duoc DevicePath (vd capture
    // ao/software) -> fallback "Ten #1"/"Ten #2", KHONG duoc rong, KHONG duoc
    // trung, va KHONG duoc lam mat thiet bi nao (bug goc: !names.contains(n)
    // lam mat han thiet bi thu 2).
    {
        const QVector<CaptureDeviceInfo> r =
            dbgBuildCaptureInfo({"Virtual Cam", "Virtual Cam"}, {"", ""});
        const bool ok = r.size() == 2 && !r[0].deviceId.isEmpty() && !r[1].deviceId.isEmpty()
            && r[0].deviceId != r[1].deviceId && r[0].deviceId == "Virtual Cam #1"
            && r[1].deviceId == "Virtual Cam #2";
        logf(QString("KB2 (2 thiet bi cung ten, KHONG co DevicePath): %1 - id0=%2 id1=%3")
                 .arg(ok ? "PASS (fallback #1/#2 dung, khong mat thiet bi nao)" : "FAIL")
                 .arg(r[0].deviceId, r[1].deviceId));
        allOk = allOk && ok;
    }

    // Kich ban 3: thiet bi ten KHONG trung ai, khong co DevicePath -> giu
    // nguyen ten, KHONG bi them "#1" cho roi (UX).
    {
        const QVector<CaptureDeviceInfo> r = dbgBuildCaptureInfo({"OBS Virtual Camera"}, {""});
        const bool ok = r.size() == 1 && r[0].deviceId == "OBS Virtual Camera";
        logf(QString("KB3 (ten doc nhat, khong DevicePath): %1 - id0=%2")
                 .arg(ok ? "PASS (giu nguyen ten, khong them so thu tu)" : "FAIL")
                 .arg(r.size() > 0 ? r[0].deviceId : "?"));
        allOk = allOk && ok;
    }

    logf(allOk ? "TONG KET: PASS - khong con mat thiet bi trung ten, deviceId luon duy nhat"
              : "TONG KET: FAIL");
    QTimer::singleShot(200, qApp, &QCoreApplication::quit);
}

void ControlWindow::runYtBlackoutAndMinimizeTest()
{
    const QString out = QDir::tempPath() + "/ytblackoutmin_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    addFiles({QDir::tempPath() + "/ve_a.mp4"}); // cue video thường cho bước test 4
    m_setSource(1);
    if (m_screenBox->count() > 0)
        m_screenBox->setCurrentIndex(0);
    // Video CHẶN NHÚNG thật -> đi qua đúng nhánh fallbackToWatch() vừa sửa.
    m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));

    QTimer::singleShot(2000, this, [this, logf]() {
        toggleOutput(); // mở màn 2 SAU khi YouTube đã live (setOutputOpen tự airLoad lại)
        QTimer::singleShot(13000, this, [this, logf]() {
            // --- Test 1: mới mở, CHƯA từng bấm Blackout -> phải phát bình thường ---
            m_output->dbgYtProbe([this, logf](QString p1) {
                const bool t1 = (p1 == "playing") && !m_output->dbgIsBlackout();
                logf(QString("1) moi mo, chua bam Blackout: probe='%1' blackoutFlag=%2  => %3")
                         .arg(p1).arg(m_output->dbgIsBlackout()).arg(t1 ? "PASS" : "FAIL"));

                // --- Test 2: bam Blackout ON -> phai den dung (div:block) ---
                toggleBlackout();
                QTimer::singleShot(500, this, [this, logf, t1]() {
                    m_output->dbgYtBlackout([this, logf, t1](QString bk2) {
                        const bool t2 = bk2.startsWith("div:block");
                        logf(QString("2) bam Blackout ON: dbgYtBlackout='%1'  => %2").arg(bk2).arg(t2 ? "PASS" : "FAIL"));

                        // --- Test 3: tat Blackout -> video phai hien lai, KHONG ket ---
                        toggleBlackout();
                        QTimer::singleShot(500, this, [this, logf, t1, t2]() {
                            m_output->dbgYtBlackout([this, logf, t1, t2](QString bk3a) {
                                m_output->dbgYtProbe([this, logf, t1, t2, bk3a](QString p3) {
                                    const bool t3 = bk3a.startsWith("div:none") && p3 == "playing";
                                    logf(QString("3) tat Blackout: dbgYtBlackout='%1' probe='%2'  => %3")
                                             .arg(bk3a).arg(p3).arg(t3 ? "PASS" : "FAIL"));

                                    // --- Test 4: chuyen sang Video thuong roi quay lai YouTube ---
                                    if (!m_state->cues.isEmpty()) {
                                        armCue(0);
                                        playCue(0);
                                    }
                                    QTimer::singleShot(1200, this, [this, logf, t1, t2, t3]() {
                                        const bool t4a = (m_output->liveSource() == OutputWindow::LiveSource::Video)
                                            && m_output->dbgStagePlaying();
                                        logf(QString("4a) chuyen Video thuong: liveSource=Video? %1 dang playing? %2  => %3")
                                                 .arg(m_output->liveSource() == OutputWindow::LiveSource::Video)
                                                 .arg(m_output->dbgStagePlaying())
                                                 .arg(t4a ? "PASS" : "FAIL"));
                                        m_setSource(1);
                                        // aqz-KE-bpKQ (dùng trước đây) không còn tải được nữa (video có
                                        // thể đã bị gỡ/hạn chế) -> đổi sang dQw4w9WgXcQ (vừa xác nhận lại
                                        // PLAYING thật qua --ytoutblackdiag/--testlivemonitor ở round này),
                                        // đồng thời tăng thời gian chờ lên 15s cho khớp mốc đã xác nhận đủ.
                                        m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ"));
                                        QTimer::singleShot(15000, this, [this, logf, t1, t2, t3, t4a]() {
                                            m_output->dbgYtProbe([this, logf, t1, t2, t3, t4a](QString p4b) {
                                                const bool t4b = (m_output->liveSource() == OutputWindow::LiveSource::YouTube)
                                                    && p4b == "playing";
                                                logf(QString("4b) quay lai YouTube: liveSource=YouTube? %1 probe='%2'  => %3")
                                                         .arg(m_output->liveSource() == OutputWindow::LiveSource::YouTube)
                                                         .arg(p4b).arg(t4b ? "PASS" : "FAIL"));
                                                const bool ok = t1 && t2 && t3 && t4a && t4b;
                                                logf(ok ? "=> TONG PASS" : "=> TONG FAIL - xem dong nao FAIL o tren");
                                                QTimer::singleShot(6000, qApp, &QCoreApplication::quit);
                                            });
                                        });
                                    });
                                });
                            });
                        });
                    });
                });
            });
        });
    });
}

void ControlWindow::runPreviewFloatTest()
{
    const QString out = QDir::tempPath() + "/previewfloat_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    showVideoPage();
    addFiles({QDir::tempPath() + "/ve_a.mp4"});
    QTimer::singleShot(800, this, [this, logf]() {
        armCue(0);
        const bool stillHidden = !m_previewOverlay->isVisible();
        logf(QString("1) arm cue (khong bam nut Xem truoc) -> overlay visible=%1 (mong 0)")
                 .arg(!stillHidden));

        openPreviewForArmed();
        QTimer::singleShot(500, this, [this, logf, stillHidden]() {
            const bool shownAfterBtn = m_previewOverlay->isVisible();
            const QRect g0 = m_previewOverlay->dbgGeometry();
            logf(QString("2) bam nut Xem truoc -> visible=%1 (mong 1)  geometry mac dinh lan dau=(%2,%3 %4x%5)")
                     .arg(shownAfterBtn).arg(g0.x()).arg(g0.y()).arg(g0.width()).arg(g0.height()));

            // Mô phỏng KẾT QUẢ của 1 thao tác kéo-thả/resize thật (mousePress/Move/Release
            // cuối cùng cũng chỉ setGeometry) -> kiểm tra riêng bước "nhớ vị trí trong phiên".
            const QRect moved(123, 77, 500, 340);
            m_previewOverlay->setGeometry(moved);
            m_previewOverlay->closeOverlay();
            QTimer::singleShot(300, this, [this, logf, stillHidden, shownAfterBtn, moved]() {
                openPreviewForArmed(); // mở lại lần 2 — KHÔNG được nhảy về mặc định
                const QRect g1 = m_previewOverlay->dbgGeometry();
                const bool remembered = (g1 == moved);
                logf(QString("3) dong roi mo lai -> geometry=(%1,%2 %3x%4)  mong giu nguyen (%5,%6 %7x%8)  => %9")
                         .arg(g1.x()).arg(g1.y()).arg(g1.width()).arg(g1.height())
                         .arg(moved.x()).arg(moved.y()).arg(moved.width()).arg(moved.height())
                         .arg(remembered ? "PASS" : "FAIL"));
                const bool ok = stillHidden && shownAfterBtn && remembered;
                logf(ok ? "=> TONG PASS" : "=> TONG FAIL");
                QTimer::singleShot(300, qApp, &QCoreApplication::quit);
            });
        });
    });
}

void ControlWindow::runAudioVideoIsolationTest()
{
    const QString out = QDir::tempPath() + "/audiovideo_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    // Bước 1: GO 1 cue video ra màn 2 (screen 0).
    showVideoPage();
    addFiles({QDir::tempPath() + "/ve_a.mp4"});
    demoOutput(0);
    QTimer::singleShot(1500, this, [this, logf]() {
        const bool beforePlaying = m_output->dbgStagePlaying();
        const bool beforeIsVideo = (m_output->liveSource() == OutputWindow::LiveSource::Video);
        const bool beforeBlackout = m_output->dbgIsBlackout();
        logf(QString("TRUOC khi phat nhac: man2 playing=%1  liveSource=Video? %2  blackout=%3")
                 .arg(beforePlaying).arg(beforeIsVideo).arg(beforeBlackout));

        // Bước 2: chuyển hướng Âm thanh, phát 1 bài — KHÔNG được đụng gì tới màn 2.
        showAudioPage({QDir::tempPath() + "/ve_a.mp4"});
        QTimer::singleShot(300, this, [this, logf, beforePlaying, beforeIsVideo, beforeBlackout]() {
            testAudioPlayFirst();
            QTimer::singleShot(1500, this, [this, logf, beforePlaying, beforeIsVideo, beforeBlackout]() {
                const bool afterPlaying = m_output->dbgStagePlaying();
                const bool afterIsVideo = (m_output->liveSource() == OutputWindow::LiveSource::Video);
                const bool afterBlackout = m_output->dbgIsBlackout();
                logf(QString("SAU khi phat nhac: man2 playing=%1  liveSource=Video? %2  blackout=%3")
                         .arg(afterPlaying).arg(afterIsVideo).arg(afterBlackout));
                const bool ok = beforePlaying && beforeIsVideo && !beforeBlackout && afterPlaying
                    && afterIsVideo && !afterBlackout;
                logf(ok ? "=> PASS (man 2 KHONG bi anh huong boi phat nhac)"
                        : "=> FAIL (man 2 bi anh huong boi pipeline Am thanh!)");
                // Giữ tiến trình sống thêm ít lâu để chụp màn hình xác nhận bằng mắt
                // (playing/liveSource/blackout đều "đúng" không có nghĩa là widget
                // chắc chắn KHÔNG render đen — cần soi trực quan thêm 1 lần).
                QTimer::singleShot(6000, qApp, &QCoreApplication::quit);
            });
        });
    });
}

void ControlWindow::runYtExclTest()
{
    QFile::remove(QDir::tempPath() + "/ytexcl_result.txt");
    auto logf = [](const QString &s) {
        QFile f(QDir::tempPath() + "/ytexcl_result.txt");
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    if (m_state->cues.isEmpty()) {
        logf("FAIL: khong co cue");
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        return;
    }
    // Bật màn 2 (cửa sổ nhỏ ở góc — Chromium cần thấy view để <video> phát).
    m_outputOpen = true;
    m_output->setGeometry(0, 0, 380, 260);
    m_output->show();
    m_ytQueuePanel->setOutputOpen(true);

    auto srcName = [this]() -> QString {
        switch (m_output->liveSource()) {
        case OutputWindow::LiveSource::None: return "None";
        case OutputWindow::LiveSource::Video: return "Video";
        case OutputWindow::LiveSource::Capture: return "Capture";
        case OutputWindow::LiveSource::YouTube: return "YouTube";
        }
        return "?";
    };
    auto *seq = new int(0);
    auto *t = new QTimer(this);
    t->setInterval(4000);
    connect(t, &QTimer::timeout, this, [this, t, seq, logf, srcName]() {
        const int s = (*seq)++;
        auto report = [this, logf, srcName](const QString &tag) {
            const bool preview = m_preview->isLivePlaying();     // stage libVLC (xem trước)
            const bool outStage = m_output->dbgStagePlaying();   // stage libVLC (màn 2)
            const QString sn = srcName();
            m_ytPreview->dbgProbe([this, logf, tag, sn, preview, outStage](QString ytPrev) {
                m_output->dbgYtProbe([logf, tag, sn, preview, outStage, ytPrev](QString ytOut) {
                    const bool clash = (preview && ytPrev == "playing") || (outStage && ytOut == "playing");
                    logf(QString("[%1] out.src=%2 | XEM TRUOC: stage=%3 yt=%4 | MAN2: stage=%5 yt=%6 %7")
                             .arg(tag, sn, preview ? "PHAT" : "-", ytPrev,
                                  outStage ? "PHAT" : "-", ytOut,
                                  clash ? "<<< 2 NGUON CHONG!" : "OK"));
                });
            });
        };
        switch (s) {
        case 0: m_setSource(0); armCue(0); playCue(0); break;              // -> Video
        case 1: report("GO cue #1"); break;
        case 2: m_setSource(1); m_ytQueuePanel->addAndPlay(QStringLiteral("aqz-KE-bpKQ")); break; // -> YouTube
        case 3: report("GO YouTube (video thuong phai tat)"); break;
        case 4: m_setSource(0); armCue(0); playCue(0); break;              // -> Video
        case 5: report("GO cue #2 (YouTube phai tat het)"); break;
        case 6: m_setSource(1); m_ytQueuePanel->addAndPlay(QStringLiteral("aqz-KE-bpKQ")); break;
        case 7: m_setSource(0); armCue(0); playCue(0); break;
        case 8: m_setSource(1); m_ytQueuePanel->addAndPlay(QStringLiteral("aqz-KE-bpKQ")); break;
        case 9: m_setSource(0); armCue(0); playCue(0); break;
        case 10: report("sau chuyen qua lai nhanh x3"); break;
        case 11: m_ytQueuePanel->uiStop(); doStop(); break;
        case 12: report("sau Stop (phai None, khong con gi phat)"); break;
        default:
            t->stop();
            QTimer::singleShot(300, qApp, &QCoreApplication::quit);
        }
    });
    t->start();
}

void ControlWindow::runYtVolTest()
{
    QFile::remove(QDir::tempPath() + "/ytvol_result.txt");
    m_switchPage(1);
    m_setSource(1);
    m_ytQueuePanel->addAndPlay(QStringLiteral("aqz-KE-bpKQ")); // Big Buck Bunny ~10 phút

    auto *steps = new QVector<int>{100, 30, 0, 90, 55};
    auto *idx = new int(0);
    auto *t = new QTimer(this);
    t->setInterval(2200);
    connect(t, &QTimer::timeout, this, [this, t, steps, idx]() {
        if (*idx >= steps->size()) {
            t->stop();
            QTimer::singleShot(300, qApp, &QCoreApplication::quit);
            return;
        }
        const int want = steps->at(*idx);
        ++*idx;
        m_volume->setValue(want); // -> valueChanged -> route sang YouTube
        QTimer::singleShot(1400, this, [this, want]() {
            m_ytPreview->dbgReadVolume([want](double actual) {
                QFile f(QDir::tempPath() + "/ytvol_result.txt");
                if (f.open(QIODevice::Append | QIODevice::Text)) {
                    const double wantNorm = want / 100.0;
                    const bool ok = qAbs(actual - wantNorm) < 0.06;
                    f.write(QString("want=%1%%  actual(video.volume)=%2  %3\n")
                                .arg(want).arg(actual, 0, 'f', 3)
                                .arg(ok ? "OK" : "SAI")
                                .toUtf8());
                }
            });
        });
    });
    QTimer::singleShot(6500, t, [t]() { t->start(); }); // chờ video phát đã
}

void ControlWindow::runMonitorTest()
{
    QFile::remove(QDir::tempPath() + "/monitor_result.txt");
    auto logf = [this](const QString &tag) {
        QFile f(QDir::tempPath() + "/monitor_result.txt");
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(QString("[%1] mainStack=%2 (0=video,1=yt)  title=\"%3\"\n")
                        .arg(tag)
                        .arg(m_mainStack->currentIndex())
                        .arg(m_fileLbl->text().replace('\n', ' '))
                        .toUtf8());
    };
    m_switchPage(1);
    if (m_state->cues.isEmpty()) {
        logf("FAIL-no-cue");
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        return;
    }
    auto *seq = new int(0);
    auto *t = new QTimer(this);
    t->setInterval(4000);
    connect(t, &QTimer::timeout, this, [this, t, seq, logf]() {
        switch ((*seq)++) {
        case 0: m_setSource(0); armCue(0); playCue(0); break;
        case 1: logf("1) GO cue video"); break;
        case 2: m_setSource(1); break; // chuyen tab YouTube, KHONG phat gi
        case 3: logf("2) sang tab YT (khong phat) - phai VAN la cue video"); break;
        case 4: m_ytQueuePanel->addAndPlay(QStringLiteral("aqz-KE-bpKQ")); break;
        case 5: logf("3) GO 1 video YouTube - phai doi sang YouTube"); break;
        case 6: m_setSource(0); break; // quay lai tab Cue video, KHONG phat gi
        case 7: logf("4) quay lai tab Cue (khong phat) - phai VAN la YouTube"); break;
        case 8: m_ytQueuePanel->uiStop(); break; // dung han YouTube
        case 9: logf("5) uiStop YouTube - phai '— chua co noi dung —'"); break;
        default:
            t->stop();
            QTimer::singleShot(300, qApp, &QCoreApplication::quit);
        }
    });
    t->start();
}

void ControlWindow::testBeginAssign()
{
    m_switchPage(1);
    m_setSource(0);
    if (!m_state->cues.isEmpty())
        beginAssignKey(0);
}

void ControlWindow::runGoSpamTest()
{
    QFile::remove(QDir::tempPath() + "/gospam_result.txt");
    auto logf = [](const QString &s) {
        QFile f(QDir::tempPath() + "/gospam_result.txt");
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(0);
    if (m_state->cues.size() < 2) {
        logf("FAIL - can >=2 cue");
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        return;
    }
    const int base = m_preview->dbgPlayCueCount();
    auto *n = new int(0);
    auto *spam = new QTimer(this);
    spam->setInterval(30); // ~33 lần/giây, giống auto-repeat khi giữ phím
    connect(spam, &QTimer::timeout, this, [this, spam, n, logf, base]() {
        // 0..70: mash cue 0 (giữ phím ~2s). 71..90: mash cue 1. 91..110: xen kẽ 0/1.
        const int target = (*n < 71) ? 0 : (*n < 91) ? 1 : (*n % 2);
        armCue(target);
        playCue(target);
        if (++*n >= 111) {
            spam->stop();
            QTimer::singleShot(1500, this, [this, logf, base]() {
                logf(QString("111 lenh GO spam -> VideoStage::playCue chay THAT %1 lan "
                             "(debounce chan phan lon)")
                         .arg(m_preview->dbgPlayCueCount() - base));
                logf(QString("sau spam: live=%1 playing=%2  => %3")
                         .arg(m_live)
                         .arg(m_preview->isLivePlaying())
                         .arg(m_live >= 0 && m_preview->isLivePlaying() ? "OK (khong den man)"
                                                                       : "SAI"));
                QTimer::singleShot(300, qApp, &QCoreApplication::quit);
            });
        }
    });
    spam->start();
}

void ControlWindow::runVideoEndTest()
{
    const QString out = QDir::tempPath() + "/videoend_result.txt";
    QFile::remove(out);
    auto logf = [out](const QString &s) {
        QFile f(out);
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(s.toUtf8() + "\n");
    };
    m_switchPage(1);
    m_setSource(0);
    if (m_state->cues.size() < 2) {
        logf("FAIL - can >=2 cue de test");
        QTimer::singleShot(300, qApp, &QCoreApplication::quit);
        return;
    }
    m_state->cues[0].endBehavior = QString();
    m_state->cues[0].loop = false;
    m_state->cues[1].endBehavior = QString();
    m_state->cues[1].loop = false;
    setVideoGlobalEnd("next");

    int *pass = new int(0);

    // CASE 1: cue 0 KHÔNG override, mặc định chung = "next" -> hết video -> sang cue 1.
    armCue(1);
    playCue(0);
    QTimer::singleShot(900, this, [this, logf, pass]() {
        const bool r1a = (resolveCueEnd(0) == QLatin1String("next"));
        m_preview->dbgForceCueEnd();
        QTimer::singleShot(700, this, [this, logf, pass, r1a]() {
            const bool r1b = (m_live == 1);
            logf(QString("CASE 1  resolveCueEnd(0)=%1  sau khi het -> m_live=%2 (mong 1)  => %3")
                     .arg(resolveCueEnd(0)).arg(m_live).arg(r1a && r1b ? "PASS" : "FAIL"));
            if (r1a && r1b)
                ++*pass;

            // CASE 2: cue 1 override "loop" (mặc định vẫn "next") -> lặp, KHÔNG sang cue kế.
            m_state->cues[1].endBehavior = QStringLiteral("loop");
            armCue(0);
            playCue(1);
            QTimer::singleShot(900, this, [this, logf, pass]() {
                const bool r2a = (resolveCueEnd(1) == QLatin1String("loop"));
                const bool r2b = m_preview->liveCue().loop; // VideoStage tự seek về đầu, không bắn cueEnded
                const bool r2c = (m_live == 1);
                logf(QString("CASE 2  resolveCueEnd(1)=%1  liveCue.loop=%2  m_live=%3 (mong 1)  => %4")
                         .arg(resolveCueEnd(1)).arg(r2b).arg(m_live)
                         .arg(r2a && r2b && r2c ? "PASS" : "FAIL"));
                if (r2a && r2b && r2c)
                    ++*pass;

                // CASE 3: đổi mặc định chung -> "stop"; cue 1 vẫn "loop" (override > mặc định).
                setVideoGlobalEnd("stop");
                QTimer::singleShot(250, this, [this, logf, pass]() {
                    const bool r3a = (resolveCueEnd(1) == QLatin1String("loop")); // override giữ nguyên
                    const bool r3b = (resolveCueEnd(0) == QLatin1String("stop")); // cue chưa override theo default mới
                    playCue(1);
                    QTimer::singleShot(900, this, [this, logf, pass, r3a, r3b]() {
                        const bool r3c = m_preview->liveCue().loop;
                        logf(QString("CASE 3  resolveCueEnd(1)=%1 (mong loop)  resolveCueEnd(0)=%2 (mong stop)  "
                                     "liveCue.loop=%3  => %4")
                                 .arg(resolveCueEnd(1)).arg(resolveCueEnd(0)).arg(r3c)
                                 .arg(r3a && r3b && r3c ? "PASS" : "FAIL"));
                        if (r3a && r3b && r3c)
                            ++*pass;

                        // CASE 4: cue 1 THEO MẶC ĐỊNH (không override), mặc định chung =
                        // "loop" -> mở MÀN 2 GIỮA CHỪNG lúc cue đang live, rồi đổi fit mode
                        // giữa chừng. Bug đã sửa: m_state->cues[i].loop KHÔNG tự cập nhật khi
                        // cue theo mặc định chung -> toggleOutput()/đổi fit mode từng đẩy
                        // loop=false (SAI, đọc thẳng field cũ) ra cả preview lẫn màn 2.
                        m_state->cues[1].endBehavior = QString();
                        m_state->cues[1].loop = false;
                        setVideoGlobalEnd("loop");
                        playCue(1);
                        QTimer::singleShot(700, this, [this, logf, pass]() {
                            const bool r4a = m_preview->liveCue().loop;
                            toggleOutput(); // mở màn 2 GIỮA CHỪNG lúc cue đang live
                            QTimer::singleShot(900, this, [this, logf, pass, r4a]() {
                                const bool r4b = m_output->dbgLiveLoop();
                                m_modeBox->setCurrentIndex(m_modeBox->currentIndex() == 0 ? 1 : 0);
                                QTimer::singleShot(400, this, [this, logf, pass, r4a, r4b]() {
                                    const bool r4c = m_preview->liveCue().loop;
                                    const bool r4d = m_output->dbgLiveLoop();
                                    logf(QString("CASE 4  preview.loop=%1  man2.loop(mo giua chung)=%2  "
                                                 "sau doi fit mode: preview.loop=%3 man2.loop=%4 (deu mong 1)  => %5")
                                             .arg(r4a).arg(r4b).arg(r4c).arg(r4d)
                                             .arg(r4a && r4b && r4c && r4d ? "PASS" : "FAIL"));
                                    if (r4a && r4b && r4c && r4d)
                                        ++*pass;
                                    if (m_outputOpen)
                                        toggleOutput(); // đóng lại màn 2
                                    logf(QString("TONG: %1/4 case PASS").arg(*pass));
                                    delete pass;
                                    QTimer::singleShot(400, qApp, &QCoreApplication::quit);
                                });
                            });
                        });
                    });
                });
            });
        });
    });
}

void ControlWindow::testOpenCueDialog()
{
    QFile::remove(QDir::tempPath() + "/cuedlg_result.txt");
    m_switchPage(1);
    m_setSource(0);
    if (m_state->cues.isEmpty()) {
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        return;
    }
    m_state->cues[0].inPointMs = 12000; // để thấy nó nhảy tới 0:12 rồi ĐỨNG YÊN
    auto *dlg = new CueSettingsDialog(MediaEngine::sharedInstance(), m_state->cues[0],
                                      m_videoGlobalEnd, this);
    dlg->setModal(false);
    dlg->show();
    QTimer::singleShot(4000, this, [dlg]() {
        QFile f(QDir::tempPath() + "/cuedlg_result.txt");
        if (f.open(QIODevice::WriteOnly | QIODevice::Text))
            f.write(QString("mo modal 4s: dbgPlaying=%1 (phai 0 = KHONG tu phat)\n")
                        .arg(dlg->dbgPlaying())
                        .toUtf8());
        QTimer::singleShot(300, qApp, &QCoreApplication::quit);
    });
}

void ControlWindow::runBlackoutDiag()
{
    QFile::remove(QDir::tempPath() + "/bkperf.txt");
    auto logf = [](const QString &s) {
        QFile f(QDir::tempPath() + "/bkperf.txt");
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write((QDateTime::currentDateTime().toString("HH:mm:ss.zzz") + "  " + s + "\n").toUtf8());
    };
    m_switchPage(1);
    m_setSource(1);
    m_outputOpen = true;
    m_output->setGeometry(0, 0, 420, 300);
    m_output->show();
    m_ytQueuePanel->setOutputOpen(true);
    m_ytQueuePanel->addAndPlay(QStringLiteral("aqz-KE-bpKQ"));

    auto *seq = new int(0);
    auto *t = new QTimer(this);
    t->setInterval(4000);
    connect(t, &QTimer::timeout, this, [this, t, seq, logf]() {
        const int s = (*seq)++;
        auto probe = [this, logf](const QString &tag) {
            m_output->dbgYtBlackout([this, logf, tag](QString man2) {
                m_ytPreview->dbgBlackout([logf, tag, man2](QString prev) {
                    logf(QString("%1 : MAN2 overlay=%2 | XEM TRUOC overlay=%3").arg(tag, man2, prev));
                });
            });
        };
        switch (s) {
        case 1: toggleBlackout(); logf("(script) toggleBlackout -> ON"); break;
        case 2: probe("sau ON"); break;
        case 3: toggleBlackout(); logf("(script) toggleBlackout -> OFF"); break;
        case 4: probe("sau OFF"); break;
        case 5: toggleBlackout(); logf("(script) ON, roi doi video (dQw - se fallback)"); break;
        case 6: m_ytQueuePanel->addAndPlay(QStringLiteral("dQw4w9WgXcQ")); break;
        case 8: probe("reload +8s"); break;
        case 11: probe("reload +20s (fallback watch da xong)"); break;
        case 12: logf("== idle: KHONG duoc co toggleBlackout nao them =="); break;
        default:
            if (s >= 16) {
                t->stop();
                QTimer::singleShot(300, qApp, &QCoreApplication::quit);
            }
        }
    });
    t->start();
}

void ControlWindow::runYtEndDiag()
{
    QFile::remove(QDir::tempPath() + "/ytdiag.txt");
    m_switchPage(1);
    m_setSource(1);
    // "Me at the zoo" ~19s -> sẽ kết thúc trong lúc quan sát.
    m_ytQueuePanel->addAndPlay(QStringLiteral("jNQXAC9IVRw"));
    auto *t = new QTimer(this);
    auto *n = new int(0);
    t->setInterval(1000);
    connect(t, &QTimer::timeout, this, [this, t, n]() {
        // Bước 2: thử điều khiển qua nút CHUNG (cụm #2) ở giây thứ 6 (stop) và 9 (go lại).
        if (*n == 6) { m_ytQueuePanel->uiStop(); }
        if (*n == 9) { m_ytQueuePanel->uiGo(); }
        QFile f(QDir::tempPath() + "/ytdiag.txt");
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(QString("%1 tick%2 live=%3 armed=%4 stageLive=%5 stagePlaying=%6 ytLive=%7 ytPlaying=%8\n")
                        .arg(QDateTime::currentMSecsSinceEpoch())
                        .arg(*n).arg(m_live).arg(m_armed)
                        .arg(m_preview->isLive()).arg(m_preview->isLivePlaying())
                        .arg(m_ytQueuePanel->hasLive()).arg(m_ytQueuePanel->isPlaying())
                        .toUtf8());
        if (++*n >= 45) {
            t->stop();
            QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        }
    });
    t->start();
}

void ControlWindow::runAudioSyncTest()
{
    m_switchPage(2);
    m_audioPage->testPlayFirst();
    QTimer::singleShot(1800, this, [this]() {
        const QString rep = m_audioPage->testSyncReport();
        QFile f(QDir::tempPath() + "/audiosync_result.txt");
        if (f.open(QIODevice::WriteOnly | QIODevice::Text))
            f.write(rep.toUtf8());
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
    });
}

void ControlWindow::runAudioFadeTest()
{
    m_switchPage(2);
    QTimer::singleShot(500, this, [this]() {
        const QString rep = m_audioPage->testFadeReport();
        QFile f(QDir::tempPath() + "/audiofade_result.txt");
        if (f.open(QIODevice::WriteOnly | QIODevice::Text))
            f.write(rep.toUtf8());
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
    });
}

void ControlWindow::showYoutube(const QString &idOrUrl)
{
    if (m_switchPage)
        m_switchPage(1);
    if (m_setSource)
        m_setSource(1);
    m_ytQueuePanel->addAndPlay(idOrUrl);
}

void ControlWindow::testSaveProject(const QString &path) { doSave(path); }

void ControlWindow::openProjectFile(const QString &path)
{
    const QString suf = QFileInfo(path).suffix().toLower();
    if (suf != QLatin1String("phatnhac") && suf != QLatin1String("json")) {
        addFiles({path}); // file media kéo vào icon app -> thêm cue như kéo-thả
        return;
    }
    m_skipRecovery = true; // người dùng đang mở 1 file cụ thể
    if (isAnythingLive()
        && !confirmAction("Mở dự án", "Đang phát/đang chiếu. Mở dự án khác sẽ thay danh sách hiện tại. Tiếp tục?"))
        return;
    testOpenProject(path);
}

void ControlWindow::testOpenProject(const QString &path)
{
    const QString err = ProjectIO::load(*m_state, path);
    if (!err.isEmpty()) {
        setStatus(err, true);
        // Trước đây lỗi chỉ hiện ở dòng trạng thái của trang Video — app mở bằng
        // Finder đang ở màn chọn hướng nên không thấy gì, tưởng app "trống trơn".
        if (!isDiagnosticRun())
            QMessageBox::warning(this, "Mở dự án",
                                 QString("Không mở được dự án\n%1\n\n%2")
                                     .arg(QDir::toNativeSeparators(path), err));
        return;
    }
    const bool fromCache = isAutoSaveCachePath(path);
    m_projectPath = fromCache ? QString() : path;
    QString cacheError;
    if (!fromCache) {
        m_skipRecovery = true;
        cacheError = clearAutoSaveCache();
    }
    // File media đã dời chỗ (dự án lưu trên Windows rồi mở trên Mac, chép sang máy
    // khác...): tìm lại file cùng tên cạnh file dự án.
    int stillMissing = 0;
    const int fixed = ProjectIO::relinkMissing(*m_state, m_projectPath, &stillMissing);
    reloadVideoFromState();
    m_audioPage->reloadFromState();

    // Mở xong thì đưa người dùng tới đúng trang có nội dung (trước đây vẫn đứng ở
    // màn chọn hướng -> nhìn như chưa mở được gì).
    int tracks = 0;
    for (const Playlist &pl : m_state->playlists)
        tracks += pl.tracks.size();
    const bool hasVideo = !m_state->cues.isEmpty() || !m_state->ytQueue.isEmpty();
    m_switchPage(hasVideo || tracks == 0 ? 1 : 2);

    QString msg = QString("Đã mở: %1 (%2 cue, %3 playlist, %4 bài)")
                      .arg(QFileInfo(path).fileName())
                      .arg(m_state->cues.size())
                      .arg(m_state->playlists.size())
                      .arg(tracks);
    if (fixed > 0)
        msg += QString(" Đã tìm lại %1 file bị dời chỗ.").arg(fixed);
    if (stillMissing > 0)
        msg += QString(" Còn %1 file không tìm thấy (để file media cùng thư mục với file dự án rồi mở lại).")
                   .arg(stillMissing);
    if (!cacheError.isEmpty())
        msg = cacheError;
    setStatus(msg, stillMissing > 0 || !cacheError.isEmpty());
}

void ControlWindow::runMuteSelfTest()
{
    auto logf = [](const QString &line) {
        QFile f(QDir::tempPath() + "/mutetest_result.txt");
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(line.toUtf8() + "\n");
    };
    { // xoá file cũ
        QFile::remove(QDir::tempPath() + "/mutetest_result.txt");
    }

    m_switchPage(1);
    if (m_state->cues.isEmpty()) {
        logf("MUTETEST: FAIL - khong co cue nao de xem truoc");
        QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        return;
    }
    armCue(0); // mo khung xem truoc + tu phat (cam mac dinh)

    auto *ctx = new QObject(this);
    auto *n = new int(0);
    auto *fails = new int(0);
    auto *timer = new QTimer(ctx);
    timer->setInterval(550);
    connect(timer, &QTimer::timeout, ctx, [this, ctx, n, fails, timer, logf]() {
        if (*n >= 16) {
            timer->stop();
            logf(QString("MUTETEST: %1 - %2 lan bam nut tieng, %3 lan hien loi, video con hien=%4")
                     .arg(*fails == 0 ? "PASS" : "FAIL")
                     .arg(*n)
                     .arg(*fails)
                     .arg(m_previewOverlay->dbgVideoShown() ? "co" : "KHONG"));
            ctx->deleteLater();
            QTimer::singleShot(300, qApp, &QCoreApplication::quit);
            return;
        }
        m_previewOverlay->dbgToggleMute();
        ++*n;
        const bool bad = m_previewOverlay->dbgErrorShown() || !m_previewOverlay->dbgVideoShown();
        if (bad)
            ++*fails;
        logf(QString("MUTETEST: lan %1 -> %2 (banner=%3 video=%4)")
                 .arg(*n)
                 .arg(bad ? "LOI" : "ok")
                 .arg(m_previewOverlay->dbgErrorShown())
                 .arg(m_previewOverlay->dbgVideoShown()));
    });
    QTimer::singleShot(2200, ctx, [timer]() { timer->start(); });
}

void ControlWindow::demoOutput(int screenIndex)
{
    m_switchPage(1);
    m_setSource(0);
    if (screenIndex < 0) { // chỉ GO, không mở màn chiếu
        QTimer::singleShot(400, this, &ControlWindow::doGo);
        return;
    }
    if (screenIndex < m_screenBox->count())
        m_screenBox->setCurrentIndex(screenIndex);
    toggleOutput();
    QTimer::singleShot(500, this, &ControlWindow::doGo);
}

// ---------------------------------------------------------------- keys -------

bool ControlWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    const int d = platform::outputHotkeyFromNativeEvent(eventType, message);
    if (d >= 0) {
        handleOutputHotkey(d);
        if (result)
            *result = 0;
        return true;
    }
    return QMainWindow::nativeEvent(eventType, message, result);
}

// Ctrl+Shift+0: tắt màn chiếu. Ctrl+Shift+N: bật màn chiếu ở "Màn N" (số trong ô
// chọn màn), hoặc chuyển sang đó nếu đang chiếu ở màn khác. Lối thoát khi lỡ bật
// màn chiếu toàn màn hình đè lên chính màn điều khiển.
void ControlWindow::handleOutputHotkey(int digit)
{
    if (!m_output || !m_screenBox)
        return;
    if (digit == 0) {
        if (m_outputOpen)
            toggleOutput();
        return;
    }
    const auto screens = QGuiApplication::screens();
    if (digit > screens.size()) {
        setStatus(QString("Không có Màn %1 (máy đang có %2 màn hình).").arg(digit).arg(screens.size()), true);
        return;
    }
    const QString name = screens[digit - 1]->name();
    int idx = m_screenBox->findData(name);
    if (idx < 0) {
        refreshScreens();
        idx = m_screenBox->findData(name);
    }
    if (idx < 0)
        return;
    if (m_outputOpen) {
        if (m_screenBox->currentIndex() == idx)
            return; // đang chiếu đúng màn này rồi
        toggleOutput(); // đóng (closed() -> m_outputOpen = false ngay)
    }
    m_screenBox->setCurrentIndex(idx);
    if (!m_outputOpen)
        toggleOutput();
}

// Chữ số d (0..9) của phím Ctrl+Shift+d, -1 nếu không phải. Shift+số cho ra
// ký hiệu (!@#…) tuỳ bàn phím -> Windows xét mã phím ảo, nơi khác xét cả ký hiệu bàn phím Mỹ.
static int ctrlShiftDigit(const QKeyEvent *ke)
{
    const Qt::KeyboardModifiers m = ke->modifiers() & ~Qt::KeypadModifier;
    if (m != (Qt::ControlModifier | Qt::ShiftModifier))
        return -1;
#ifdef Q_OS_WIN
    const quint32 vk = ke->nativeVirtualKey();
    if (vk >= '0' && vk <= '9')
        return int(vk - '0');
#endif
    const int k = ke->key();
    if (k >= Qt::Key_0 && k <= Qt::Key_9)
        return k - Qt::Key_0;
    static const int sym[10] = {Qt::Key_ParenRight, Qt::Key_Exclam, Qt::Key_At, Qt::Key_NumberSign,
                                Qt::Key_Dollar, Qt::Key_Percent, Qt::Key_AsciiCircum, Qt::Key_Ampersand,
                                Qt::Key_Asterisk, Qt::Key_ParenLeft};
    for (int d = 0; d < 10; ++d)
        if (k == sym[d])
            return d;
    return -1;
}

bool ControlWindow::eventFilter(QObject *obj, QEvent *ev)
{
    if (ev->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(ev);

        // Ctrl+Shift+0..9 (màn chiếu) khi Windows không đăng ký được phím toàn hệ thống.
        if (!ke->isAutoRepeat()) {
            const int d = ctrlShiftDigit(ke);
            if (d >= 0 && !(m_outputHotkeyMask & (1 << d))) {
                handleOutputHotkey(d);
                return true;
            }
        }

        // Có Ctrl -> để phím tắt menu (Ctrl+S/O/N) tự chạy, không nuốt.
        if (ke->modifiers() & Qt::ControlModifier)
            return QMainWindow::eventFilter(obj, ev);

        // Shift+Esc: tắt màn 2 (màn 2 không nhận focus nên phím luôn tới đây).
        if (ke->key() == Qt::Key_Escape && (ke->modifiers() & Qt::ShiftModifier) && m_outputOpen
            && m_listeningKey < 0) {
            toggleOutput();
            return true;
        }

        // Bỏ qua khi đang gõ trong ô nhập text hoặc có hộp thoại modal.
        if (qApp->activeModalWidget() && qApp->activeModalWidget() != this)
            return QMainWindow::eventFilter(obj, ev);
        QWidget *fw = qApp->focusWidget();
        // Danh sách xổ xuống (combobox/menu) đang mở -> để nó nhận phím.
        if (qApp->activePopupWidget())
            return QMainWindow::eventFilter(obj, ev);
        auto *combo = qobject_cast<QComboBox *>(fw);
        bool typing = fw && (fw->inherits("QLineEdit") || fw->inherits("QTextEdit")
                             || fw->inherits("QPlainTextEdit") || (combo && combo->isEditable()));
        // Focus đang ở TRONG 1 QWebEngineView (khung duyệt/tìm kiếm YouTube, hoặc
        // webview màn 2 nếu lỡ nhận focus) -> trang web chạy ở tiến trình render
        // riêng, Qt không biết bên trong đó có đúng là 1 ô input đang gõ hay không
        // (không phân biệt được từ tầng ngoài) -> cứ hễ webview đang giữ focus thì
        // NGỪNG HẲN hotkey toàn cục, để trang tự nhận bàn phím (kể cả phím Cách/
        // chữ/số trùng hotkey đã gán riêng cho cue nào đó) — không thì hotkey nuốt
        // mất phím trước khi kịp tới ô tìm kiếm của trang.
        if (!typing) {
            for (QWidget *w = fw; w; w = w->parentWidget()) {
                if (qobject_cast<QWebEngineView *>(w)) {
                    typing = true;
                    break;
                }
            }
        }

        const int page = m_stack ? m_stack->currentIndex() : -1;

        // Esc: đóng khung Xem trước nếu đang mở (không đụng lúc đang gán phím tắt).
        if (!typing && ke->key() == Qt::Key_Escape && m_listeningKey < 0 && m_previewOverlay
            && m_previewOverlay->isVisible()) {
            m_previewOverlay->closeOverlay(); // dừng engine + ẩn; chọn cue khác vẫn mở lại
            return true;
        }

        // Trang Âm thanh (2) -> để AudioPage tự xử lý phím.
        if (page == 2) {
            if (!typing && m_audioPage->handleKey(ke))
                return true;
            return QMainWindow::eventFilter(obj, ev);
        }
        // Trang Video, nguồn YouTube -> hàng chờ YouTube tự xử lý phím
        // (Space=GO, S=dừng, ↑/↓=chọn).
        if (page == 1 && m_srcSub && m_srcSub->currentIndex() == 1) {
            if (!typing && m_ytQueuePanel->handleKey(ke))
                return true;
            return QMainWindow::eventFilter(obj, ev);
        }
        // Trang chọn hướng (0): không bắt phím.
        if (page != 1)
            return QMainWindow::eventFilter(obj, ev);

        if (m_listeningKey >= 0)
            return handleAssignKey(ke);
        if (!typing && handleGlobalKey(ke))
            return true;
    }
    return QMainWindow::eventFilter(obj, ev);
}

void ControlWindow::cancelAssignKey()
{
    if (m_listeningKey < 0)
        return;
    m_listeningKey = -1;
    rebuildCueList();
    setStatus("Đã hủy gán phím.");
}

bool ControlWindow::handleAssignKey(QKeyEvent *e)
{
    const QString name = keyName(e);
    if (e->key() == Qt::Key_Escape) {
        m_listeningKey = -1;
        rebuildCueList();
        setStatus("Đã hủy gán phím.");
        return true;
    }
    if (e->key() == Qt::Key_Backspace || e->key() == Qt::Key_Delete) {
        m_state->cues[m_listeningKey].hotkey.clear();
        m_listeningKey = -1;
        rebuildCueList();
        setStatus("Đã xóa phím tắt của cue.");
        return true;
    }
    if (kReservedKeys.contains(name) || !isAssignable(name)) {
        // Như hướng Âm thanh: báo lỗi nhưng VẪN chờ phím khác, không thoát.
        setStatus("Phím này không gán được (đang dùng cho lệnh chung).", true);
        return true;
    }
    // Gỡ phím trùng ở cue khác.
    for (Cue &c : m_state->cues)
        if (c.hotkey == name)
            c.hotkey.clear();
    m_state->cues[m_listeningKey].hotkey = name;
    setStatus(QString("Đã gán phím [%1] cho cue “%2”.").arg(name, m_state->cues[m_listeningKey].name));
    m_listeningKey = -1;
    rebuildCueList();
    return true;
}

bool ControlWindow::handleGlobalKey(QKeyEvent *e)
{
    // Bỏ qua auto-repeat của HĐH khi GIỮ phím — không phím tắt nào nên tự lặp
    // (GO/blackout/nav...). Chống spam ngay từ nguồn.
    if (e->isAutoRepeat())
        return true;

    switch (e->key()) {
    case Qt::Key_Space:
        doGo();
        return true;
    case Qt::Key_S:
        doStop();
        return true;
    case Qt::Key_F:
        toggleOutput();
        return true;
    case Qt::Key_B:
        toggleBlackout();
        return true;
    case Qt::Key_Down:
        if (!m_state->cues.isEmpty())
            armCue(qMin(m_armed + 1, int(m_state->cues.size()) - 1));
        return true;
    case Qt::Key_Up:
        if (!m_state->cues.isEmpty())
            armCue(qMax(m_armed <= 0 ? 0 : m_armed - 1, 0));
        return true;
    default:
        break;
    }
    const QString name = keyName(e);
    if (!name.isEmpty()) {
        for (int i = 0; i < m_state->cues.size(); ++i) {
            if (m_state->cues[i].hotkey == name) {
                armCue(i);
                playCue(i);
                return true;
            }
        }
    }
    return false;
}

// ---------------------------------------------------------------- misc ------

void ControlWindow::setStatus(const QString &text, bool isError)
{
    // Mau loi: style.qss QLabel#statusLabel[error="true"]
    if (m_status->property("error").toBool() != isError) {
        m_status->setProperty("error", isError);
        m_status->style()->unpolish(m_status);
        m_status->style()->polish(m_status);
    }
    m_status->setText(isError ? "Lỗi: " + text : text);
    logConsole(text, isError ? theme::hex(theme::C::liveText) : theme::hex(theme::C::success));
}

void ControlWindow::logConsole(const QString &line, const QString &color)
{
    if (!m_log)
        return;
    const QString c = color.isEmpty() ? theme::hex(theme::C::text) : color;
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    m_log->appendHtml(QString("<span style='color:%1'>%2</span>  "
                              "<span style='color:%3'>%4</span>")
                          .arg(theme::hex(theme::C::textDim), ts, c, line.toHtmlEscaped()));
    m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
}

// ---------------------------------------------------------------- project ---

void ControlWindow::reloadVideoFromState()
{
    m_preview->stopStage();
    if (m_outputOpen)
        m_output->stopStage();
    m_live = -1;
    m_listeningKey = -1;
    m_ytBrowsing = false;
    m_armed = m_state->cues.isEmpty() ? -1 : 0;
    updateMute();
    for (const Cue &c : m_state->cues)
        if (c.type == "video")
            m_thumbs->request(c.id, c.filePath);
    rebuildCueList();
    m_ytQueuePanel->reload();
    refreshMonitor();
}

void ControlWindow::newProject()
{
    if ((isAnythingLive() || !m_state->cues.isEmpty())
        && !confirmAction("Dự án mới", "Bỏ danh sách hiện tại để tạo dự án mới?"))
        return;
    m_state->cues.clear();
    m_state->playlists.clear();
    Playlist pl;
    pl.id = QUuid::createUuid().toString(QUuid::Id128);
    pl.name = QStringLiteral("Danh sách 1");
    m_state->playlists.push_back(pl);
    m_projectPath.clear();
    reloadVideoFromState();
    m_audioPage->reloadFromState();
    const QString cacheError = clearAutoSaveCache();
    setStatus(cacheError.isEmpty() ? "Dự án mới." : cacheError, !cacheError.isEmpty());
}

bool ControlWindow::doSave(const QString &path)
{
    const QString err = ProjectIO::save(*m_state, path);
    if (!err.isEmpty()) {
        setStatus(err, true);
        return false;
    }
    m_projectPath = isAutoSaveCachePath(path) ? QString() : path;
    const QString cacheError = isAutoSaveCachePath(path)
                                   ? QString()
                                   : clearAutoSaveCache();
    setStatus(cacheError.isEmpty() ? "Đã lưu: " + path : cacheError, !cacheError.isEmpty());
    return true;
}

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
    const bool toCache = m_projectPath.isEmpty() || isAutoSaveCachePath(m_projectPath);
    if (toCache && !hasProjectContent(*m_state))
        return;

    const QString path = toCache ? autoSaveCachePath() : m_projectPath;
    if (path.isEmpty()) {
        setStatus("Tự động lưu thất bại: không xác định được thư mục dữ liệu ứng dụng.", true);
        return;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        setStatus("Tự động lưu thất bại: không tạo được thư mục lưu dự án.", true);
        return;
    }
    const QString err = ProjectIO::save(*m_state, path);
    if (!err.isEmpty()) {
        setStatus("Tự động lưu thất bại: " + err, true);
        return;
    }

    if (!toCache) {
        const QString cacheError = clearAutoSaveCache();
        if (!cacheError.isEmpty()) {
            setStatus(cacheError, true);
            return;
        }
    }
    setStatus(toCache ? "Đã tự lưu bản nháp vào cache." : "Đã tự động lưu dự án.", false);
}

void ControlWindow::recoverAutoSave()
{
    if (m_skipRecovery) // app được mở bằng 1 file dự án -> không hỏi, giữ file đó
        return;
    const QString path = autoSaveCachePath();
    if (path.isEmpty() || !QFile::exists(path))
        return;

    const QFileInfo info(path);
    const QString savedAt = info.lastModified().toString("dd/MM/yyyy HH:mm");
    // Nút tiếng Việt thay "Yes/No" mặc định của Qt — cùng ý nghĩa Yes/No như trước.
    QMessageBox box(QMessageBox::Question, "Khôi phục bản tự lưu",
                    QString("Tìm thấy bản cache dự án được lưu lúc %1. Bạn muốn khôi phục không?")
                        .arg(savedAt),
                    QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::Yes);
    box.button(QMessageBox::Yes)->setText("Khôi phục");
    box.button(QMessageBox::No)->setText("Bỏ qua");
    const auto answer = QMessageBox::StandardButton(box.exec());
    if (m_skipRecovery) // trong lúc hộp hỏi đang mở, người dùng đã mở 1 file dự án -> giữ file đó
        return;
    if (answer != QMessageBox::Yes) {
        const QString cacheError = clearAutoSaveCache();
        setStatus(cacheError.isEmpty() ? "Đã bỏ qua bản cache dự án." : cacheError,
                  !cacheError.isEmpty());
        return;
    }

    const QString err = ProjectIO::load(*m_state, path);
    if (!err.isEmpty()) {
        setStatus("Không khôi phục được bản cache: " + err, true);
        return;
    }
    m_projectPath.clear();
    reloadVideoFromState();
    m_audioPage->reloadFromState();
    setStatus(QString("Đã khôi phục bản cache lúc %1 (%2 cue, %3 playlist).")
                  .arg(savedAt).arg(m_state->cues.size()).arg(m_state->playlists.size()));
}

void ControlWindow::saveProject()
{
    if (m_projectPath.isEmpty())
        saveProjectAs();
    else
        doSave(m_projectPath);
}

void ControlWindow::saveProjectAs()
{
    QString path = QFileDialog::getSaveFileName(this, "Lưu dự án", m_projectPath,
                                                "Dự án phát nhạc HTE ProPlayer (*.phatnhac)");
    if (path.isEmpty())
        return;
    if (!path.endsWith(".phatnhac", Qt::CaseInsensitive))
        path += ".phatnhac";
    doSave(path);
}

void ControlWindow::openProject()
{
    const QString path = QFileDialog::getOpenFileName(
        this, "Mở dự án", m_projectPath,
        "Dự án phát nhạc HTE ProPlayer (*.phatnhac *.json);;Tất cả (*.*)");
    if (path.isEmpty())
        return;
    openProjectFile(path); // cùng 1 đường với bấm đúp trong Finder
}

// ---------------------------------------------------------------- drag/drop -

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
    // BUG 1 (đóng app mồ côi màn 2): đóng cửa sổ điều khiển KHÔNG tự đóng
    // theo màn 2 (OutputWindow) — đó là 1 cửa sổ top-level RIÊNG (frameless,
    // luôn nổi trên cùng). Qt mặc định (quitOnLastWindowClosed) chỉ tự
    // quit() khi KHÔNG CÒN cửa sổ top-level nào hiển thị — nếu màn 2 vẫn
    // đang mở, tiến trình + nội dung đang phát tiếp tục chạy MỒ CÔI vô thời
    // hạn. Đóng hẳn màn 2 (OutputWindow::closeOutput() — dừng player +
    // setUrl("about:blank")) TRƯỚC khi cho cửa sổ này đóng.
    //
    // BUG 2 (đo được THẬT, không đoán): closeOutput() gọi blank() — 1 lệnh
    // ĐIỀU HƯỚNG BẤT ĐỒNG BỘ tới trang Chromium con (renderer process khác
    // tiến trình chính) — không có gì đảm bảo lệnh đó THẬT SỰ đã dừng tiếng
    // trước khi qApp->quit() (kích hoạt ngay sau khi cả 2 cửa sổ ẩn) cho
    // event loop dừng hẳn. Đã thử 2 cách đo bằng --testytshutdownaudio:
    // (1) nối signal QWebEnginePage::recentlyAudibleChanged TRƯỚC khi gọi
    // close() thật — signal KHÔNG BAO GIỜ bắn trước khi tiến trình thoát
    // (Chromium có vẻ không phát sự kiện "false" cuối khi trang đang bị huỷ
    // giữa lúc điều hướng) — dù (2) ĐỌC TRỰC TIẾP recentlyAudible() (poll,
    // không chờ signal) đã LUÔN cho giá trị đúng ở mọi test trước đó trong
    // dự án này. Vậy dùng POLL, không dùng signal. Sửa: nếu đang thật sự có
    // tiếng (dbgIsAudible()==true ngay trước khi gọi closeOutput()), KHÔNG
    // cho đóng ngay — poll lại mỗi 150ms tối đa 1.2s (thoát sớm ngay khi đọc
    // được false), rồi mới thật sự cho app thoát. Tự ghi log riêng (TẠM,
    // %TEMP%/closeevent_audio_debug.log) NGAY LẬP TỨC mỗi bước, không phụ
    // thuộc test hook nào đang chạy hay không, vì tiến trình có thể chết bất
    // cứ lúc nào sau đây.
    auto logf = [](const QString &s) {
        QFile f(QDir::tempPath() + "/closeevent_audio_debug.log");
        if (f.open(QIODevice::Append | QIODevice::Text))
            QTextStream(&f) << QDateTime::currentDateTime().toString("hh:mm:ss.zzz") << "  " << s << '\n';
    };
    if (m_readyToClose || !m_outputOpen || !m_output) {
        logf(QString("closeEvent: readyToClose=%1 outputOpen=%2 output=%3 -> accept ngay")
                 .arg(m_readyToClose).arg(m_outputOpen).arg(m_output != nullptr));
        QMainWindow::closeEvent(e);
        return;
    }
    const bool wasAudible = m_output->dbgYtIsAudible();
    logf(QString("closeEvent: dbgYtIsAudible() TRUOC closeOutput() = %1").arg(wasAudible));
    m_output->closeOutput();
    if (!wasAudible) {
        m_readyToClose = true;
        logf("closeEvent: khong co tieng that -> accept ngay, khong doi");
        QMainWindow::closeEvent(e);
        return;
    }
    e->ignore(); // CHƯA cho đóng thật — đợi xác nhận đã tắt tiếng bằng poll
    // Đo THẬT (--testytshutdownaudio): dbgYtIsAudible() đứng yên ở true SUỐT
    // 1.2s đầu sau closeOutput() — ngưỡng cũ quá ngắn. Kịch bản A (tắt màn
    // trong lúc app vẫn chạy) đã XÁC NHẬN cần ~3s để recentlyAudible() rã về
    // false đáng tin cậy — dùng đúng ngưỡng đã kiểm chứng đó (24×150ms=3.6s,
    // có biên an toàn), KHÔNG đoán lại con số mới.
    logf("closeEvent: CO tieng that -> tri hoan, bat dau poll dbgYtIsAudible() moi 150ms (toi da 3.6s)");
    auto *tries = new int(0);
    auto *pollTimer = new QTimer(this);
    pollTimer->setInterval(150);
    connect(pollTimer, &QTimer::timeout, this, [this, tries, pollTimer, logf]() {
        ++*tries;
        const bool stillAudible = m_output && m_output->dbgYtIsAudible();
        logf(QString("closeEvent poll #%1: dbgYtIsAudible() = %2").arg(*tries).arg(stillAudible));
        if (!stillAudible || *tries >= 24) {
            pollTimer->stop();
            pollTimer->deleteLater();
            logf(QString("closeEvent poll ket thuc (%1) -> cho phep dong that")
                     .arg(!stillAudible ? "da xac nhan het tieng" : "het gio an toan 3.6s"));
            if (!m_readyToClose) {
                m_readyToClose = true;
                close(); // gọi lại close() thật -> closeEvent() chạy lại, đi qua nhánh accept ở trên
                // Qt 6: QCoreApplication::quit() đóng mọi cửa sổ TRƯỚC khi thoát và
                // HỦY lệnh quit nếu 1 cửa sổ từ chối (e->ignore() ở dưới). Lần đóng
                // trễ này không tự phát lại quit -> tiến trình có lúc treo sống
                // (đo: 3/4 lần --testlivemonitor không thoát). Cửa sổ điều khiển là
                // cửa sổ chính: đóng nó = thoát app -> phát lại quit cho chắc.
                QTimer::singleShot(0, qApp, &QCoreApplication::quit);
            }
        }
    });
    pollTimer->start();
}

void ControlWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void ControlWindow::dropEvent(QDropEvent *e)
{
    QStringList paths;
    for (const QUrl &u : e->mimeData()->urls()) {
        const QString p = u.toLocalFile();
        if (!p.isEmpty())
            paths << p;
    }
    if (paths.isEmpty())
        return;
    if (m_stack && m_stack->currentIndex() == 2)
        m_audioPage->addFiles(paths);
    else
        addFiles(paths);
    e->acceptProposedAction();
}
