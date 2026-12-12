#include "volume_slider.h"
#include "audio_page.h"
#include "theme.h"

#include "app_state.h"
#include "audio_engine.h"
#include "help_dialog.h"
#include "media_engine.h"
#include "playlist_panel.h"
#include "project_io.h"
#include "seek_bar.h"
#include "spectrum_widget.h"
#include "track_grid_widget.h"
#include "track_settings_dialog.h"
#include "app_icons.h"
#include "waveform_widget.h"

#include <QActionGroup>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include "vi_input.h"
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QMenu>
#include <QWidgetAction>
#include <QToolButton>
#include <QTimer>
#include <QStyle>
#include <QEvent>
#include <QThreadPool>
#include <QTime>
#include <QUuid>
#include <QVBoxLayout>

#include <vlc/vlc.h>

static QString fmtT(qint64 ms)
{
    if (ms <= 0)
        return QStringLiteral("0:00");
    const QTime t = QTime(0, 0).addMSecs(int(ms));
    return t.hour() > 0 ? t.toString("h:mm:ss") : t.toString("m:ss");
}

// (probeDuration đồng bộ cũ đã bỏ — xem AudioPage::probeTrackDurationAsync)

// Tên phím để gán/so khớp hotkey. Cho phép GẦN NHƯ cả bàn phím — chỉ chừa phím
// Cách (phát/tạm dừng) và vài phím điều khiển; bỏ qua tổ hợp có Ctrl/Alt/Meta
// để không nuốt phím tắt của menu.
static QString keyName(QKeyEvent *e)
{
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return QString();
    switch (e->key()) {
    case Qt::Key_Space:
    case Qt::Key_Escape:
    case Qt::Key_Backspace:
    case Qt::Key_Delete:
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_unknown:
    case 0:
        return QString();
    default:
        break;
    }
    return QKeySequence(e->key()).toString(QKeySequence::PortableText);
}

AudioPage::AudioPage(AppState *state, QWidget *parent) : QWidget(parent), m_state(state)
{
    m_activePlaylistId = m_state->playlists.isEmpty() ? QString() : m_state->playlists.first().id;

    // ================= Bố cục như bản Electron (#audioApp) =================
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---------- Hàng trên: brand+điều khiển | waveform | phổ tần | thông tin ----------
    auto *topRow = new QSplitter(Qt::Horizontal);
    topRow->setChildrenCollapsible(false);
    topRow->setHandleWidth(12);
    auto *topWrap = new QWidget;
    topWrap->setObjectName("audioTop");
    auto *topLayout = new QVBoxLayout(topWrap);
    topLayout->setContentsMargins(0, 0, 0, 0);
    // Khu trên gọn để màn laptop nhỏ (1366x768) còn chỗ cho danh sách nhạc: cột
    // brand xếp 2 nút ghost cạnh nhau + lưới transport 2 hàng x 3 nút, nên 150 px
    // vẫn không đè nút. Muốn to hơn thì kéo thanh chia (m_vsplit) xuống.
    topWrap->setMinimumHeight(150);
    m_topWrap = topWrap;
    topLayout->addWidget(topRow);

    // -- cột brand + nút điều khiển --
    auto *brandCol = new QWidget;
    brandCol->setObjectName("playlistCol");
    brandCol->setMinimumWidth(124);
    auto *bcv = new QVBoxLayout(brandCol);
    bcv->setContentsMargins(8, 6, 8, 6);
    bcv->setSpacing(6);
    // 2 nút ghost nằm CẠNH NHAU, chỉ icon (chữ ở tooltip) -> cột brand thấp hơn.
    auto *ghostRow = new QHBoxLayout;
    ghostRow->setSpacing(theme::kSp8);
    auto *backBtn = new QPushButton;
    backBtn->setObjectName("ghostBtn");
    setUiIcon(backBtn, "arrow-left");
    backBtn->setToolTip(QCoreApplication::translate("AudioPage", "Đổi hướng"));
    backBtn->setAccessibleName(QCoreApplication::translate("AudioPage", "Đổi hướng"));
    connect(backBtn, &QPushButton::clicked, this, &AudioPage::backRequested);
    ghostRow->addWidget(backBtn, 1);
    auto *helpBtn = new QPushButton;
    helpBtn->setObjectName("ghostBtn");
    setUiIcon(helpBtn, "circle-question-mark");
    helpBtn->setToolTip(QCoreApplication::translate("AudioPage", "Hướng dẫn"));
    helpBtn->setAccessibleName(QCoreApplication::translate("AudioPage", "Hướng dẫn"));
    connect(helpBtn, &QPushButton::clicked, this,
            [this]() { showHelp(this, QCoreApplication::translate("AudioPage", "Hướng dẫn — Âm thanh"), helpHtmlAudio()); });
    ghostRow->addWidget(helpBtn, 1);
    bcv->addLayout(ghostRow);
    // Logo "HTE ProPlayer" giờ nằm chìm trong nền khung PHỔ TẦN (SpectrumWidget).
    auto *tbGrid = new QGridLayout;
    tbGrid->setSpacing(theme::kSp8); // tách rời rõ ràng, không để nút chạm/đè nhau
    m_prevBtn = new QPushButton;
    m_playBtn = new QPushButton;
    m_stopBtn = new QPushButton;
    m_nextBtn = new QPushButton;
    auto *addBtn = new QPushButton;
    m_muteBtn = new QPushButton;
    for (auto *b : {m_prevBtn, m_playBtn, m_stopBtn, m_nextBtn, addBtn, m_muteBtn})
        b->setObjectName("tbtnSm");
    setUiIcon(m_prevBtn, "skip-back", 16);
    setUiIcon(m_playBtn, "play", 16);
    m_playBtn->setCheckable(true);
    setUiIcon(m_stopBtn, "square", 16);
    m_stopBtn->setCheckable(true);
    m_stopBtn->setChecked(true);
    setUiIcon(m_nextBtn, "skip-forward", 16);
    setUiIcon(addBtn, "plus", 16);
    setUiIcon(m_muteBtn, "volume-x", 16);
    m_muteBtn->setCheckable(true);
    m_prevBtn->setToolTip(QCoreApplication::translate("AudioPage", "Bài trước"));
    m_playBtn->setToolTip(QCoreApplication::translate("AudioPage", "Phát / tạm dừng"));
    m_stopBtn->setToolTip(QCoreApplication::translate("AudioPage", "Dừng phát"));
    m_nextBtn->setToolTip(QCoreApplication::translate("AudioPage", "Bài tiếp theo"));
    addBtn->setToolTip(QCoreApplication::translate("AudioPage", "Thêm nhạc"));
    m_muteBtn->setToolTip(QCoreApplication::translate("AudioPage", "Tắt tiếng"));
    // Nút chỉ có icon -> đặt tên cho trình đọc màn hình (trùng tooltip).
    for (auto *b : {m_prevBtn, m_playBtn, m_stopBtn, m_nextBtn, addBtn, m_muteBtn})
        b->setAccessibleName(b->toolTip());
    // 2 hàng x 3 nút (trước là 3 hàng x 2) -> thấp hơn 1 hàng nút.
    tbGrid->addWidget(m_prevBtn, 0, 0);
    tbGrid->addWidget(m_playBtn, 0, 1);
    tbGrid->addWidget(m_nextBtn, 0, 2);
    tbGrid->addWidget(m_stopBtn, 1, 0);
    tbGrid->addWidget(m_muteBtn, 1, 1);
    tbGrid->addWidget(addBtn, 1, 2);
    bcv->addLayout(tbGrid);
    bcv->addStretch();
    topRow->addWidget(brandCol);

    // -- cột waveform + thanh tiến trình (cùng bề rộng, canh mép thẳng hàng) --
    auto *waveCol = new QWidget;
    auto *wcv = new QVBoxLayout(waveCol);
    wcv->setContentsMargins(10, 10, 10, 10);
    wcv->setSpacing(4);
    m_wave = new WaveformWidget(this);
    wcv->addWidget(m_wave, 1);
    m_seekBar = new SeekBar(this); // ngay dưới waveform, khớp mép trái/phải
    wcv->addWidget(m_seekBar);
    m_timeLbl = new QLabel("00:00 / 00:00");
    m_timeLbl->setObjectName("mono");
    m_timeLbl->setAlignment(Qt::AlignCenter);
    wcv->addWidget(m_timeLbl);
    topRow->addWidget(waveCol);
    topRow->setStretchFactor(1, 1);

    // -- cột phổ tần --
    auto *specCol = new QWidget;
    specCol->setObjectName("playlistCol");
    specCol->setMinimumWidth(120);
    auto *scv = new QVBoxLayout(specCol);
    scv->setContentsMargins(10, 10, 10, 10);
    scv->setSpacing(6);
    // Chữ "PHỔ TẦN" là 1 nút nổi: bấm vào chọn kiểu vẽ phổ (lưu lại giữa các lần mở)
    m_spectrum = new SpectrumWidget(this);
    auto *specHdr = new QToolButton;
    specHdr->setObjectName("specTitleBtn");
    specHdr->setText(QCoreApplication::translate("AudioPage", "PHỔ TẦN  ▾"));
    specHdr->setCursor(Qt::PointingHandCursor);
    specHdr->setPopupMode(QToolButton::InstantPopup);
    auto *specMenu = new QMenu(specHdr);
    m_specStyleGroup = new QActionGroup(specMenu);
    const QStringList styleNames = SpectrumWidget::styleNames();
    for (int i = 0; i < styleNames.size(); ++i) {
        QAction *a = specMenu->addAction(styleNames.at(i));
        a->setCheckable(true);
        a->setData(i);
        a->setChecked(i == m_spectrum->style());
        m_specStyleGroup->addAction(a);
    }
    // Giữ đỉnh: chỉ cho các kiểu dạng cột (digital), không áp cho đồng hồ VU kim.
    specMenu->addSeparator();
    m_specPeakAct = specMenu->addAction(QCoreApplication::translate("AudioPage", "Giữ đỉnh"));
    m_specPeakAct->setCheckable(true);
    m_specPeakAct->setChecked(QSettings().value(QStringLiteral("audio/specPeakHold"), false).toBool());
    m_spectrum->setPeakHold(m_specPeakAct->isChecked());
    connect(m_specPeakAct, &QAction::toggled, this, [this](bool on) {
        m_spectrum->setPeakHold(on);
        QSettings().setValue(QStringLiteral("audio/specPeakHold"), on);
    });
    auto syncPeakEnabled = [this]() { m_specPeakAct->setEnabled(m_spectrum->style() != SpectrumWidget::Vu); };
    syncPeakEnabled();
    connect(m_specStyleGroup, &QActionGroup::triggered, this, [this, syncPeakEnabled](QAction *a) {
        m_spectrum->setStyle(a->data().toInt());
        QSettings().setValue(QStringLiteral("audio/specStyle"), m_spectrum->style());
        syncPeakEnabled();
    });
    specHdr->setMenu(specMenu);
    scv->addWidget(specHdr, 0, Qt::AlignLeft);
    scv->addWidget(m_spectrum, 1);
    topRow->addWidget(specCol);

    // -- cột thông tin --
    auto *infoCol = new QWidget;
    infoCol->setObjectName("audioInfoCol");
    infoCol->setMinimumWidth(150);
    auto *icv = new QVBoxLayout(infoCol);
    icv->setContentsMargins(12, 10, 12, 10);
    icv->setSpacing(4);
    m_fileName = new QLabel(QCoreApplication::translate("AudioPage", "— chưa chọn bài —"));
    m_fileName->setWordWrap(true);
    m_fileName->setObjectName("audioFileName");
    icv->addWidget(m_fileName);
    m_countdown = new QLabel("00:00");
    m_countdown->setObjectName("countdown");
    m_countdown->setAlignment(Qt::AlignCenter);
    icv->addWidget(m_countdown);
    auto *cdLbl = new QLabel(QCoreApplication::translate("AudioPage", "ĐẾM NGƯỢC"));
    cdLbl->setObjectName("sectionLabel");
    cdLbl->setAlignment(Qt::AlignCenter);
    icv->addWidget(cdLbl);
    m_cdLbl = cdLbl;
    auto infoRow = [&](const QString &k, QLabel *&val) -> QWidget * {
        auto *rw = new QWidget;
        auto *r = new QHBoxLayout(rw);
        r->setContentsMargins(0, 0, 0, 0);
        auto *kl = new QLabel(k);
        kl->setObjectName("dimLabel");
        val = new QLabel("—");
        val->setObjectName("mono");
        r->addWidget(kl);
        r->addStretch();
        r->addWidget(val);
        icv->addWidget(rw);
        return rw;
    };
    infoRow(QCoreApplication::translate("AudioPage", "Tổng thời lượng"), m_totalDur);
    m_srKey = infoRow("Sample rate", m_sampleRate);
    infoRow(QCoreApplication::translate("AudioPage", "Kết thúc bài"), m_endModeLbl);
    icv->addStretch();
    topRow->addWidget(infoCol);

    topRow->setSizes({132, 500, 200, 220});
    for (int i = 1; i < topRow->count(); ++i)
        topRow->handle(i)->setToolTip(QCoreApplication::translate("AudioPage", "Kéo để thay đổi độ rộng cột"));
    // Thanh chia KÉO ĐƯỢC giữa khu trên và danh sách nhạc: mặc định khu trên nhỏ,
    // ai muốn to thì kéo xuống; vị trí được nhớ (QSettings audio/topHeight).
    m_vsplit = new QSplitter(Qt::Vertical);
    m_vsplit->setObjectName("audioVSplit");
    m_vsplit->setChildrenCollapsible(false);
    m_vsplit->setHandleWidth(8);
    m_vsplit->addWidget(topWrap);
    topWrap->installEventFilter(this);
    m_vsplit->installEventFilter(this);
    connect(m_vsplit, &QSplitter::splitterMoved, this, [this]() {
        if (!m_vsplitInit)
            return;
        m_savedTopH = m_vsplit->sizes().value(0, -1);
        QSettings s;
        s.setValue(QStringLiteral("audio/topHeight"), m_savedTopH);
    });

    // Tua: waveform (Phần A) và thanh tiến trình (Phần B) dùng CHUNG seekAudio().
    // Bấm/kéo ở bên nào cũng cập nhật NGAY cả 2 (Phần C).
    connect(m_seekBar, &SeekBar::seekRequested, this, [this](qint64 ms) { seekAudio(ms); });
    connect(m_seekBar, &SeekBar::seekPressed, this, [this]() { m_seeking = true; });
    connect(m_seekBar, &SeekBar::seekReleased, this, [this]() { m_seeking = false; });
    connect(m_wave, &WaveformWidget::seekPressed, this, [this]() { m_seeking = true; });
    connect(m_wave, &WaveformWidget::seekReleased, this, [this]() { m_seeking = false; });

    // ---------- Hàng giữa: playlist | lưới bài ----------
    auto *midRow = new QSplitter(Qt::Horizontal);
    midRow->setChildrenCollapsible(false);
    midRow->setHandleWidth(12);
    auto *plCol = new QWidget;
    plCol->setObjectName("playlistCol");
    plCol->setMinimumWidth(80);
    auto *plv = new QVBoxLayout(plCol);
    plv->setContentsMargins(0, 0, 0, 0);
    m_playlists = new PlaylistPanel(this);
    plv->addWidget(m_playlists, 1);
    midRow->addWidget(plCol);

    auto *gridCol = new QWidget;
    auto *gcv = new QVBoxLayout(gridCol);
    gcv->setContentsMargins(8, 8, 8, 4);
    gcv->setSpacing(theme::kSp8);
    auto *gridHdr = new QHBoxLayout;
    auto *gridTitle = new QLabel(QCoreApplication::translate("AudioPage", "DANH SÁCH NHẠC"));
    gridTitle->setObjectName("sectionLabel");
    // MỘT thanh kéo dùng chung cho 2 việc: nút bên trái đổi qua lại giữa
    // "Cỡ thẻ" (bề rộng thẻ bài, px) và "Cỡ chữ" (chữ trong ô, %). Tên nút + đơn vị đổi theo
    // nên luôn thấy đang chỉnh cái gì. Cỡ chữ chỉ đổi chữ trong danh sách nhạc;
    // Tệp > Cỡ giao diện mới là phóng/thu cả app.
    m_sizeModeBtn = new QPushButton;
    m_sizeModeBtn->setObjectName("ghostBtn");
    m_sizeModeBtn->setCursor(Qt::PointingHandCursor);
    auto *tileSizeSlider = new QSlider(Qt::Horizontal);
    m_tileSizeSlider = tileSizeSlider;
    tileSizeSlider->setFixedWidth(120);
    m_sizeValueLbl = new QLabel;
    m_sizeValueLbl->setObjectName("mono");
    m_sizeValueLbl->setMinimumWidth(m_sizeValueLbl->fontMetrics().horizontalAdvance("220 px") + 4);
    connect(m_sizeModeBtn, &QPushButton::clicked, this, [this]() { setSizeMode(!m_sizeModeFont); });
    connect(tileSizeSlider, &QSlider::valueChanged, this, [this](int v) {
        if (m_sizeModeFont) {
            m_tileFontPct = v;
            if (m_grid)
                m_grid->setTextScale(v);
        } else {
            m_tileWidthVal = v;
            if (m_grid)
                m_grid->setTileWidth(v);
        }
        updateSizeLabels();
    });
    setSizeMode(false);
    auto *gridAdd = new QPushButton(QCoreApplication::translate("AudioPage", "Thêm nhạc"));
    gridAdd->setObjectName("primaryBtn");
    setUiIcon(gridAdd, "list-music");
    gridHdr->addWidget(gridTitle);
    gridHdr->addStretch();
    gridHdr->addWidget(m_sizeModeBtn);
    gridHdr->addWidget(tileSizeSlider);
    gridHdr->addWidget(m_sizeValueLbl);
    gridHdr->addWidget(gridAdd);
    gcv->addLayout(gridHdr);
    m_grid = new TrackGridWidget(this);
    gcv->addWidget(m_grid, 1);
    midRow->addWidget(gridCol);
    midRow->setStretchFactor(1, 1);
    midRow->setSizes({200, 900});
    for (int i = 1; i < midRow->count(); ++i)
        midRow->handle(i)->setToolTip(QCoreApplication::translate("AudioPage", "Kéo để thay đổi độ rộng cột"));
    midRow->setMinimumHeight(160);
    m_vsplit->addWidget(midRow);
    m_vsplit->setStretchFactor(0, 0);
    m_vsplit->setStretchFactor(1, 1);
    m_vsplit->handle(1)->setToolTip(QCoreApplication::translate("AudioPage", "Kéo lên/xuống để thu nhỏ hoặc phóng to khu sóng nhạc và phổ tần"));
    m_vsplit->handle(1)->setCursor(Qt::SplitVCursor);
    root->addWidget(m_vsplit, 1);
    auto *bottomDivider = new QFrame;
    bottomDivider->setObjectName("sectionDivider");
    bottomDivider->setFrameShape(QFrame::HLine);
    root->addWidget(bottomDivider);

    // ---------- Hàng dưới: điều khiển và fade ----------
    auto *botRow = new QVBoxLayout;
    botRow->setContentsMargins(12, 8, 12, 10);
    botRow->setSpacing(theme::kSp8);
    auto *deviceRow = new QHBoxLayout;
    deviceRow->setSpacing(8);
    deviceRow->addWidget(new QLabel(QCoreApplication::translate("AudioPage", "Âm lượng")));
    m_vol = new VolumeSlider; // vạch đỏ + khựng ở 100%
    m_vol->setRange(0, 150);
    m_vol->setValue(90);
    m_vol->setMinimumWidth(70);
    m_vol->setMaximumWidth(180);
    deviceRow->addWidget(m_vol, 1);
    m_volPct = new QLabel; // % âm lượng tổng, cập nhật khi kéo
    m_volPct->setObjectName("volPct");
    m_volPct->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_volPct->setMinimumWidth(m_volPct->fontMetrics().horizontalAdvance("150%") + theme::kSp8);
    m_volPct->setText(QString::number(m_vol->value()) + "%");
    deviceRow->addWidget(m_volPct);
    deviceRow->addSpacing(theme::kSp8);
    deviceRow->addWidget(new QLabel(QCoreApplication::translate("AudioPage", "Card âm thanh")));
    m_deviceBox = new QComboBox;
    m_deviceBox->setMinimumWidth(100);
    m_deviceBox->setMaximumWidth(300);
    deviceRow->addWidget(m_deviceBox, 1);
    m_specOffset = new QSpinBox;
    m_specOffset->setRange(-500, 1000);
    m_specOffset->setSingleStep(10);
    m_specOffset->setSuffix(QStringLiteral(" ms"));
    m_specOffset->setValue(0);
    m_specOffset->setToolTip(QCoreApplication::translate("AudioPage", "Lệch phổ tần so với tiếng. Phổ chạy TRƯỚC tiếng thì tăng số, chạy SAU thì giảm.\n"
        "Card thường để 0. Loa / tai nghe Bluetooth thường cần khoảng 150–250 ms."));
    deviceRow->addWidget(new QLabel(QCoreApplication::translate("AudioPage", "Lệch phổ")));
    deviceRow->addWidget(m_specOffset);
    deviceRow->addStretch(1);
    deviceRow->addWidget(new QLabel(QCoreApplication::translate("AudioPage", "Khi hết bài")));
    m_endNext = new QPushButton(QCoreApplication::translate("AudioPage", "Kế tiếp"));
    m_endLoop = new QPushButton(QCoreApplication::translate("AudioPage", "Lặp"));
    m_endStop = new QPushButton(QCoreApplication::translate("AudioPage", "Dừng"));
    setUiIcon(m_endNext, "skip-forward", 16);
    setUiIcon(m_endLoop, "refresh-cw", 16);
    setUiIcon(m_endStop, "square", 16);
    for (auto *b : {m_endNext, m_endLoop, m_endStop}) {
        b->setCheckable(true);
        deviceRow->addWidget(b);
    }
    botRow->addLayout(deviceRow);

    // ---- Fade MẶC ĐỊNH cho cả playlist (áp cho bài CHƯA chỉnh riêng qua ⚙) ----
    auto *fadeRow = new QHBoxLayout;
    fadeRow->setSpacing(8);
    auto *fhdr = new QLabel(QCoreApplication::translate("AudioPage", "Fade mặc định:"));
    fhdr->setObjectName("dimLabel");
    fhdr->setToolTip(QCoreApplication::translate("AudioPage", "Áp cho bài chưa chỉnh fade riêng trong hộp ⚙. Bài đã chỉnh riêng vẫn giữ giá trị riêng."));
    fadeRow->addWidget(fhdr);
    auto mkFade = [&](const QString &cap, QSlider *&sl, QLabel *&lbl) {
        fadeRow->addWidget(new QLabel(cap));
        sl = new QSlider(Qt::Horizontal);
        sl->setRange(0, 10000);       // 0..10s — cùng khoảng với fade riêng từng bài
        sl->setSingleStep(500);       // bước 0.5s
        sl->setPageStep(500);
        sl->setMinimumWidth(65);
        sl->setMaximumWidth(150);
        lbl = new QLabel("0.0s");
        lbl->setObjectName("mono");
        lbl->setFixedWidth(36);
        fadeRow->addWidget(sl, 1);
        fadeRow->addWidget(lbl);
    };
    mkFade(QCoreApplication::translate("AudioPage", "vào"), m_defFadeIn, m_defFadeInLbl);
    mkFade(QCoreApplication::translate("AudioPage", "ra"), m_defFadeOut, m_defFadeOutLbl);

    fadeRow->addStretch();
    auto *delBtn = new QPushButton(QCoreApplication::translate("AudioPage", "Xóa bài"));
    setUiIcon(delBtn, "trash");
    fadeRow->addWidget(delBtn);
    botRow->addLayout(fadeRow);
    connect(delBtn, &QPushButton::clicked, this, [this]() {
        if (m_grid && m_armed >= 0)
            deleteTrack(m_armed);
    });
    root->addLayout(botRow);

    auto snapHalf = [](QSlider *s) { s->setValue((s->value() + 250) / 500 * 500); };
    connect(m_defFadeIn, &QSlider::valueChanged, this, [this, snapHalf]() {
        snapHalf(m_defFadeIn);
        m_defFadeInLbl->setText(QString::number(m_defFadeIn->value() / 1000.0, 'f', 1) + "s");
    });
    connect(m_defFadeOut, &QSlider::valueChanged, this, [this, snapHalf]() {
        snapHalf(m_defFadeOut);
        m_defFadeOutLbl->setText(QString::number(m_defFadeOut->value() / 1000.0, 'f', 1) + "s");
    });

    connect(gridAdd, &QPushButton::clicked, this, [this]() {
        const QStringList f = QFileDialog::getOpenFileNames(
            this, QCoreApplication::translate("AudioPage", "Chọn nhạc"), QString(),
            QCoreApplication::translate("AudioPage", "Âm thanh (*.mp3 *.wav *.aac *.flac *.m4a *.ogg *.opus *.wma);;Tất cả (*.*)"));
        if (!f.isEmpty())
            addFiles(f);
    });
    connect(m_muteBtn, &QPushButton::clicked, this, [this]() {
        m_vol->setValue(m_vol->value() > 0 ? 0 : m_lastNonZeroVolume);
    });
    connect(m_wave, &WaveformWidget::sampleRateKnown, this,
            [this](int hz) { if (m_sampleRate) m_sampleRate->setText(QString::number(hz / 1000.0, 'f', 1) + " kHz"); });
    connect(m_wave, &WaveformWidget::seekRequested, this, [this](qint64 ms) { seekAudio(ms); });

    // engine
    m_engine = new AudioEngine(this);
    m_spectrum->setAnalyzer(m_engine->analyzer());
    m_engine->setMasterVolume(m_vol->value());

    refreshDeviceBox();
    connect(m_engine, &AudioEngine::devicesChanged, this, &AudioPage::refreshDeviceBox);
    connect(m_engine, &AudioEngine::notice, this, [this](const QString &m) { emit status(m, true); });
    connect(m_specOffset, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int v) { m_engine->setSpectrumOffsetMs(v); });

    connect(m_engine, &AudioEngine::errorOccurred, this,
            [this](const QString &m) { emit status(m, true); });
    connect(m_engine, &AudioEngine::positionChanged, this, [this](qint64 t, qint64 len) {
        if (len > 0)
            m_lenMs = len;
        // Trong lúc người dùng kéo tua (bên waveform HOẶC thanh) -> không để vị trí
        // từ engine ghi đè, tránh giật/lệch.
        if (!m_seeking) {
            m_wave->setPlayhead(t, m_lenMs);
            m_seekBar->setPlayhead(t, m_lenMs);
        }
        m_timeLbl->setText(fmtT(t) + " / " + fmtT(m_lenMs));
        if (m_countdown) {
            const qint64 rem = qMax<qint64>(0, m_lenMs - t);
            const QTime q = QTime(0, 0).addMSecs(int(rem));
            m_countdown->setText(q.hour() > 0 ? q.toString("h:mm:ss") : q.toString("mm:ss"));
        }
        if (m_totalDur && m_lenMs > 0)
            m_totalDur->setText(fmtT(m_lenMs));
        if (m_live >= 0) {
            Playlist *pl = livePlaylist(); // out-point theo bài ĐANG PHÁT
            if (pl && m_live < pl->tracks.size()) {
                const Track &tr = pl->tracks[m_live];
                const qint64 outAt = tr.outPointMs >= 0 ? tr.outPointMs : len;
                if (outAt > 0 && t >= outAt - 40)
                    handleTrackEnd();
            }
        }
    });
    connect(m_engine, &AudioEngine::playingChanged, this, [this](bool p) {
        m_playBtn->setChecked(p);
        setUiIcon(m_playBtn, p ? "pause" : "play", 16);
        m_stopBtn->setChecked(!p);
    });
    connect(m_engine, &AudioEngine::endReached, this, &AudioPage::handleTrackEnd);

    // wiring
    connect(addBtn, &QPushButton::clicked, this, [this]() {
        const QStringList f = QFileDialog::getOpenFileNames(
            this, QCoreApplication::translate("AudioPage", "Chọn nhạc"), QString(),
            QCoreApplication::translate("AudioPage", "Âm thanh (*.mp3 *.wav *.aac *.flac *.m4a *.ogg *.opus *.wma);;Tất cả (*.*)"));
        if (!f.isEmpty())
            addFiles(f);
    });
    connect(m_prevBtn, &QPushButton::clicked, this, &AudioPage::prevTrack);
    connect(m_playBtn, &QPushButton::clicked, this, &AudioPage::togglePlay);
    connect(m_stopBtn, &QPushButton::clicked, this, &AudioPage::stopPlayback);
    connect(m_nextBtn, &QPushButton::clicked, this, &AudioPage::nextTrack);
    connect(m_endNext, &QPushButton::clicked, this, [this]() { setGlobalEnd("next"); });
    connect(m_endLoop, &QPushButton::clicked, this, [this]() { setGlobalEnd("loop"); });
    connect(m_endStop, &QPushButton::clicked, this, [this]() { setGlobalEnd("stop"); });
    connect(m_vol, &QSlider::valueChanged, this, [this](int v) {
        if (v > 0)
            m_lastNonZeroVolume = v;
        const bool muted = v == 0;
        m_volPct->setText(muted ? QCoreApplication::translate("AudioPage", "Tắt") : QString::number(v) + "%");
        m_muteBtn->setChecked(muted);
        setUiIcon(m_muteBtn, muted ? "volume-2" : "volume-x", 16);
        m_muteBtn->setToolTip(muted ? QCoreApplication::translate("AudioPage", "Bật tiếng") : QCoreApplication::translate("AudioPage", "Tắt tiếng"));
        m_muteBtn->setAccessibleName(m_muteBtn->toolTip());
        m_engine->setMasterVolume(v);
    });
    connect(m_deviceBox, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        if (i < 0)
            return;
        const QByteArray id = m_deviceBox->itemData(i).toByteArray();
        // tên sạch (bỏ hậu tố "(không thấy)") để còn nhận lại card khi cắm vào
        const QString name = m_deviceBox->itemData(i, Qt::UserRole + 1).toString();
        m_engine->setOutputDevice(id, name);
        refreshDeviceBox();
    });

    connect(m_playlists, &PlaylistPanel::activated, this, [this](const QString &id) {
        m_activePlaylistId = id;
        m_armed = -1;
        refreshAll();
    });
    connect(m_playlists, &PlaylistPanel::addRequested, this, [this]() {
        bool ok = false;
        const QString n = viinput::getText(this, QCoreApplication::translate("AudioPage", "Playlist mới"), QCoreApplication::translate("AudioPage", "Tên:"), QCoreApplication::translate("AudioPage", "Danh sách %1").arg(m_state->playlists.size() + 1), &ok);
        if (!ok || n.trimmed().isEmpty())
            return;
        Playlist pl;
        pl.id = QUuid::createUuid().toString(QUuid::Id128);
        pl.name = n.trimmed();
        m_state->playlists.push_back(pl);
        m_activePlaylistId = pl.id;
        refreshAll();
    });
    connect(m_playlists, &PlaylistPanel::renameRequested, this, [this](const QString &id) {
        for (Playlist &pl : m_state->playlists)
            if (pl.id == id) {
                bool ok = false;
                const QString n = viinput::getText(this, QCoreApplication::translate("AudioPage", "Đổi tên playlist"), QCoreApplication::translate("AudioPage", "Tên:"), pl.name, &ok);
                if (ok && !n.trimmed().isEmpty())
                    pl.name = n.trimmed();
            }
        refreshAll();
    });
    connect(m_playlists, &PlaylistPanel::deleteRequested, this, [this](const QString &id) {
        if (m_state->playlists.size() <= 1) {
            emit status(QCoreApplication::translate("AudioPage", "Cần giữ ít nhất 1 playlist."), true);
            return;
        }
        for (int i = 0; i < m_state->playlists.size(); ++i)
            if (m_state->playlists[i].id == id) {
                m_state->playlists.remove(i);
                break;
            }
        if (m_activePlaylistId == id)
            m_activePlaylistId = m_state->playlists.first().id;
        m_armed = -1;
        refreshAll();
    });

    connect(m_grid, &TrackGridWidget::armRequested, this, &AudioPage::armTrack);
    connect(m_grid, &TrackGridWidget::goRequested, this, [this](int i) { armTrack(i); playTrack(i); });
    connect(m_grid, &TrackGridWidget::editRequested, this, &AudioPage::editTrack);
    connect(m_grid, &TrackGridWidget::assignKeyRequested, this, [this](int i) {
        m_listeningKey = i;
        refreshAll();
        emit status(QCoreApplication::translate("AudioPage", "Nhấn phím muốn gán cho bài này…  (Esc = hủy · Backspace = xóa phím · trừ phím Cách)"), false);
    });
    connect(m_grid, &TrackGridWidget::deleteRequested, this, &AudioPage::deleteTrack);
    connect(m_grid, &TrackGridWidget::renameRequested, this, &AudioPage::renameTrack);
    connect(m_grid, &TrackGridWidget::moveRequested, this, &AudioPage::moveTrack);

    setGlobalEnd("next");
    refreshAll();
}

Playlist *AudioPage::activePlaylist()
{
    for (Playlist &pl : m_state->playlists)
        if (pl.id == m_activePlaylistId)
            return &pl;
    return m_state->playlists.isEmpty() ? nullptr : &m_state->playlists.first();
}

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
    m_playlists->refresh(m_state->playlists, m_activePlaylistId);
    Playlist *pl = activePlaylist();
    if (m_engine) {
        const bool playing = m_engine->isPlaying();
        m_playBtn->setChecked(playing);
        setUiIcon(m_playBtn, playing ? "pause" : "play", 16);
    }
    const int live = (pl && pl->id == m_livePlaylistId) ? m_live : -1;
    m_grid->refresh(pl ? pl->tracks : QVector<Track>(), m_armed, live, m_listeningKey, m_globalEnd);
}

void AudioPage::addFiles(const QStringList &paths)
{
    Playlist *pl = activePlaylist();
    if (!pl)
        return;
    int added = 0;
    for (const QString &p : paths) {
        if (!QFileInfo::exists(p))
            continue;
        Track t;
        t.id = QUuid::createUuid().toString(QUuid::Id128);
        t.filePath = p;
        t.name = QFileInfo(p).fileName();
        t.durationMs = -1; // đo ở thread nền, điền vào sau (không treo UI)
        pl->tracks.push_back(t);
        probeTrackDurationAsync(t.id, p);
        ++added;
    }
    if (added && m_armed < 0)
        m_armed = 0;
    refreshAll();
    if (added)
        emit status(QCoreApplication::translate("AudioPage", "Đã thêm %1 bài.").arg(added), false);
}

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
    m_engine->stop();
    m_live = -1;
    m_armed = -1;
    m_livePlaylistId.clear();
    m_listeningKey = -1;
    m_spectrum->setActive(false);
    m_wave->clearWave();
    m_wave->setPlayhead(0, 0);
    m_lenMs = 0;
    m_seekBar->setPlayhead(0, 0);
    m_activePlaylistId = m_state->playlists.isEmpty() ? QString() : m_state->playlists.first().id;
    if (!m_state->playlists.isEmpty() && !m_state->playlists.first().tracks.isEmpty())
        m_armed = 0;
    refreshAll();
}

void AudioPage::armTrack(int i)
{
    Playlist *pl = activePlaylist();
    if (!pl || i < 0 || i >= pl->tracks.size())
        return;
    m_armed = i;
    refreshAll();
}

void AudioPage::seekAudio(qint64 ms)
{
    const qint64 len = m_lenMs;
    if (len > 0)
        ms = qBound<qint64>(0, ms, len);
    else if (ms < 0)
        ms = 0;

    if (m_live >= 0)
        m_engine->seek(ms);

    // Cập nhật ĐỒNG THỜI cả 2 nơi trong CÙNG lời gọi -> không lệch dù 1 khung.
    m_wave->setPlayhead(ms, len);
    m_seekBar->setPlayhead(ms, len);
    m_timeLbl->setText(fmtT(ms) + " / " + fmtT(len));
    if (m_countdown && len > 0) {
        const qint64 rem = qMax<qint64>(0, len - ms);
        const QTime q = QTime(0, 0).addMSecs(int(rem));
        m_countdown->setText(q.hour() > 0 ? q.toString("h:mm:ss") : q.toString("mm:ss"));
    }
}

void AudioPage::playTrack(int i, Playlist *pl)
{
    if (!pl)
        pl = activePlaylist();
    if (!pl || i < 0 || i >= pl->tracks.size())
        return;
    const Track &t = pl->tracks[i];
    // Ưu tiên: fade RIÊNG của bài (>= 0) > Fade MẶC ĐỊNH của playlist. Bài chưa
    // chỉnh riêng có fadeInMs/fadeOutMs == -1.
    Track eff = t;
    if (eff.fadeInMs < 0)
        eff.fadeInMs = m_defFadeIn ? m_defFadeIn->value() : 0;
    if (eff.fadeOutMs < 0)
        eff.fadeOutMs = m_defFadeOut ? m_defFadeOut->value() : 0;
    m_engine->setActiveTrack(eff);
    m_engine->setMasterVolume(m_vol->value());
    m_engine->open(eff, eff.inPointMs > 0 ? eff.inPointMs : 0);
    m_live = i;
    m_livePlaylistId = pl->id;
    if (pl == activePlaylist()) // m_armed là chỉ số trong playlist đang XEM
        m_armed = qMin(i + 1, int(pl->tracks.size()) - 1);
    m_lenMs = t.durationMs > 0 ? t.durationMs : 0;
    m_wave->load(t.filePath);
    m_wave->setPlayhead(0, m_lenMs);
    m_wave->setTrim(t.inPointMs, t.outPointMs);
    m_seekBar->setPlayhead(0, m_lenMs);
    m_spectrum->setActive(true);
    if (m_fileName)
        m_fileName->setText(t.name);
    if (m_totalDur)
        m_totalDur->setText(t.durationMs > 0 ? fmtT(t.durationMs) : "—");
    refreshAll();
    emit status(QCoreApplication::translate("AudioPage", "Đang phát: ") + t.name, false);
}

void AudioPage::togglePlay()
{
    if (m_live < 0) {
        if (m_armed >= 0)
            playTrack(m_armed);
        else {
            m_playBtn->setChecked(false);
            setUiIcon(m_playBtn, "play", 16);
            emit status(QCoreApplication::translate("AudioPage", "Playlist đang trống — hãy thêm nhạc trước."), false);
        }
        return;
    }
    m_engine->togglePause();
}

void AudioPage::stopPlayback()
{
    m_engine->stop();
    m_stopBtn->setChecked(true);
    m_live = -1;
    m_spectrum->setActive(false);
    m_wave->clearWave();
    m_lenMs = 0;
    m_seekBar->setPlayhead(0, 0);
    refreshAll();
    emit status(QCoreApplication::translate("AudioPage", "Đã dừng."), false);
}

void AudioPage::nextTrack()
{
    // Đang phát -> NEXT đi theo playlist ĐANG PHÁT, không theo playlist đang xem.
    Playlist *pl = (m_live >= 0 && livePlaylist()) ? livePlaylist() : activePlaylist();
    if (!pl || pl->tracks.isEmpty()) {
        emit status(QCoreApplication::translate("AudioPage", "Playlist đang trống — hãy thêm nhạc trước."), false);
        return;
    }
    const int base = m_live < 0 ? m_armed : m_live;
    const int n = qMin(base + 1, int(pl->tracks.size()) - 1);
    if (n >= 0 && n != m_live) {
        if (pl == activePlaylist())
            armTrack(n);
        playTrack(n, pl);
    }
}

void AudioPage::prevTrack()
{
    Playlist *pl = (m_live >= 0 && livePlaylist()) ? livePlaylist() : activePlaylist();
    if (!pl || pl->tracks.isEmpty()) {
        emit status(QCoreApplication::translate("AudioPage", "Playlist đang trống — hãy thêm nhạc trước."), false);
        return;
    }
    const int base = m_live < 0 ? m_armed : m_live;
    const int n = qMax(0, base - 1);
    if (pl == activePlaylist())
        armTrack(n);
    playTrack(n, pl);
}

void AudioPage::handleTrackEnd()
{
    Playlist *pl = livePlaylist();
    if (!pl || m_live < 0 || m_live >= pl->tracks.size()) {
        stopPlayback();
        return;
    }
    const Track &t = pl->tracks[m_live];
    const QString beh = t.endBehavior.isEmpty() ? m_globalEnd : t.endBehavior;
    if (beh == "loop") {
        m_engine->seek(t.inPointMs > 0 ? t.inPointMs : 0);
        m_engine->play();
    } else if (beh == "stop") {
        stopPlayback();
    } else {
        if (m_live + 1 < pl->tracks.size())
            playTrack(m_live + 1, pl);
        else
            stopPlayback();
    }
}

void AudioPage::editTrack(int i)
{
    Playlist *pl = activePlaylist();
    if (!pl || i < 0 || i >= pl->tracks.size())
        return;
    TrackSettingsDialog dlg(pl->tracks[i], m_globalEnd,
                            m_defFadeIn ? m_defFadeIn->value() : 0,
                            m_defFadeOut ? m_defFadeOut->value() : 0, this);
    if (dlg.exec() == QDialog::Accepted) {
        pl->tracks[i] = dlg.result(); // fade giờ là giá trị cụ thể -> bài đã "chỉnh riêng"
        if (i == m_live && pl->id == m_livePlaylistId) {
            m_engine->setActiveTrack(pl->tracks[i]);
            m_wave->setTrim(pl->tracks[i].inPointMs, pl->tracks[i].outPointMs);
        }
        refreshAll();
    }
}

void AudioPage::renameTrack(int i)
{
    Playlist *pl = activePlaylist();
    if (!pl || i < 0 || i >= pl->tracks.size())
        return;
    bool ok = false;
    const QString n = viinput::getText(this, QCoreApplication::translate("AudioPage", "Đổi tên hiển thị"), QCoreApplication::translate("AudioPage", "Tên mới:"), pl->tracks[i].name, &ok);
    if (ok && !n.trimmed().isEmpty()) {
        pl->tracks[i].name = n.trimmed();
        refreshAll();
    }
}

void AudioPage::deleteTrack(int i)
{
    Playlist *pl = activePlaylist();
    if (!pl || i < 0 || i >= pl->tracks.size())
        return;
    const bool inLive = pl->id == m_livePlaylistId;
    if (i == m_live && inLive)
        stopPlayback();
    pl->tracks.remove(i);
    // Đang chờ gán phím tắt: chỉ số bài lệch sau khi xoá (giống mục 11 bên Video).
    if (m_listeningKey == i)
        m_listeningKey = -1;
    else if (m_listeningKey > i)
        --m_listeningKey;
    if (inLive && m_live > i)
        --m_live; // bài đang phát nằm dưới bài bị xoá -> lùi 1
    if (m_armed > i)
        --m_armed;
    if (m_armed >= pl->tracks.size())
        m_armed = pl->tracks.size() - 1;
    refreshAll();
}

void AudioPage::moveTrack(int i, int d)
{
    Playlist *pl = activePlaylist();
    if (!pl)
        return;
    const int j = i + d;
    if (i < 0 || j < 0 || i >= pl->tracks.size() || j >= pl->tracks.size())
        return;
    pl->tracks.swapItemsAt(i, j);
    auto fix = [&](int &v) { if (v == i) v = j; else if (v == j) v = i; };
    fix(m_armed);
    if (pl->id == m_livePlaylistId)
        fix(m_live); // chỉ đổi chỉ số live khi đổi chỗ TRONG playlist đang phát
    fix(m_listeningKey);
    refreshAll();
}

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
        // Bản <=0.7 lưu id card của VLC. Trên Windows id này thường trùng id của Qt;
        // không trùng (Mac) thì thử theo tên, không thấy nữa thì về card mặc định.
        m_engine->setOutputDevice(s.value("device").toByteArray(), s.value("deviceName").toString());
        refreshDeviceBox();
    }
    if (m_specOffset && s.contains("specOffsetMs"))
        m_specOffset->setValue(s.value("specOffsetMs").toInt());
    if (s.contains("topHeight"))
        m_savedTopH = s.value("topHeight").toInt();
    if (m_spectrum && s.contains("specStyle")) {
        m_spectrum->setStyle(s.value("specStyle").toInt());
        if (m_specStyleGroup)
            for (QAction *a : m_specStyleGroup->actions())
                a->setChecked(a->data().toInt() == m_spectrum->style());
        if (m_specPeakAct)
            m_specPeakAct->setEnabled(m_spectrum->style() != SpectrumWidget::Vu);
    }
    m_tileWidthVal = qBound(110, s.value("tileWidth", m_tileWidthVal).toInt(), 220);
    m_tileFontPct = qBound(80, s.value("tileFontPct", m_tileFontPct).toInt(), 160);
    if (m_grid) {
        m_grid->setTileWidth(m_tileWidthVal);
        m_grid->setTextScale(m_tileFontPct);
    }
    setSizeMode(m_sizeModeFont); // nạp lại giá trị lên thanh kéo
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
    if (m_engine) {
        s.setValue("device", m_engine->wantedDevice());
        s.setValue("deviceName", m_engine->wantedDeviceName());
    }
    if (m_specOffset)
        s.setValue("specOffsetMs", m_specOffset->value());
    s.setValue("tileWidth", m_tileWidthVal);
    s.setValue("tileFontPct", m_tileFontPct);
    s.endGroup();
}

void AudioPage::refreshDeviceBox()
{
    if (!m_deviceBox || !m_engine)
        return;
    const QSignalBlocker block(m_deviceBox);
    m_deviceBox->clear();
    for (const auto &d : m_engine->outputDevices()) {
        m_deviceBox->addItem(d.second, d.first);
        m_deviceBox->setItemData(m_deviceBox->count() - 1, d.first.isEmpty() ? QString() : d.second,
                                 Qt::UserRole + 1);
    }
    const QByteArray want = m_engine->wantedDevice();
    int i = m_deviceBox->findData(want);
    if (i < 0 && !want.isEmpty()) {
        // card đã chọn đang rút ra: vẫn hiện để người dùng biết, app tạm phát qua mặc định
        const QString n = m_engine->wantedDeviceName().isEmpty() ? QString::fromUtf8(want)
                                                                 : m_engine->wantedDeviceName();
        m_deviceBox->addItem(QCoreApplication::translate("AudioPage", "%1 (không thấy)").arg(n), want);
        m_deviceBox->setItemData(m_deviceBox->count() - 1, m_engine->wantedDeviceName(), Qt::UserRole + 1);
        i = m_deviceBox->count() - 1;
    }
    m_deviceBox->setCurrentIndex(qMax(0, i));
    m_deviceBox->setToolTip(m_engine->activeDeviceName().isEmpty()
                                ? QCoreApplication::translate("AudioPage", "Chưa mở được card âm thanh nào")
                                : QCoreApplication::translate("AudioPage", "Đang phát qua: %1").arg(m_engine->activeDeviceName()));
}

void AudioPage::setGlobalEnd(const QString &v)
{
    m_globalEnd = v;
    m_endNext->setChecked(v == "next");
    m_endLoop->setChecked(v == "loop");
    m_endStop->setChecked(v == "stop");
    if (m_endModeLbl)
        m_endModeLbl->setText(v == "loop" ? QCoreApplication::translate("AudioPage", "Lặp lại") : (v == "stop" ? QCoreApplication::translate("AudioPage", "Dừng") : QCoreApplication::translate("AudioPage", "Kế tiếp")));
    if (m_grid)
        refreshAll(); // cập nhật icon "↩" trên các ô theo mặc định
}

void AudioPage::setSizeMode(bool font)
{
    m_sizeModeFont = font;
    if (!m_tileSizeSlider)
        return;
    const QSignalBlocker block(m_tileSizeSlider);
    if (font) {
        m_tileSizeSlider->setRange(80, 160);
        m_tileSizeSlider->setSingleStep(5);
        m_tileSizeSlider->setPageStep(10);
        m_tileSizeSlider->setValue(m_tileFontPct);
        m_tileSizeSlider->setToolTip(QCoreApplication::translate("AudioPage", "Kéo để chỉnh cỡ chữ trong thẻ bài hát (80–160%)"));
    } else {
        m_tileSizeSlider->setRange(110, 220);
        m_tileSizeSlider->setSingleStep(1);
        m_tileSizeSlider->setPageStep(10);
        m_tileSizeSlider->setValue(m_tileWidthVal);
        m_tileSizeSlider->setToolTip(QCoreApplication::translate("AudioPage", "Kéo để thu nhỏ hoặc phóng to thẻ bài hát"));
    }
    updateSizeLabels();
}

void AudioPage::updateSizeLabels()
{
    if (m_sizeModeBtn) {
        m_sizeModeBtn->setText(m_sizeModeFont ? QCoreApplication::translate("AudioPage", "Aa  Cỡ chữ  ⇄") : QCoreApplication::translate("AudioPage", "Cỡ thẻ  ⇄"));
        m_sizeModeBtn->setToolTip(m_sizeModeFont
                                      ? QCoreApplication::translate("AudioPage", "Đang chỉnh CỠ CHỮ trong thẻ. Bấm để chuyển sang chỉnh cỡ thẻ.")
                                      : QCoreApplication::translate("AudioPage", "Đang chỉnh CỠ THẺ. Bấm để chuyển sang chỉnh cỡ chữ."));
        m_sizeModeBtn->setAccessibleName(m_sizeModeBtn->toolTip());
    }
    if (m_sizeValueLbl)
        m_sizeValueLbl->setText(m_sizeModeFont ? QString::number(m_tileFontPct) + "%"
                                               : QString::number(m_tileWidthVal) + " px");
}

bool AudioPage::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj == m_topWrap && ev->type() == QEvent::Resize)
        applyTopCompact(m_topWrap->height() < 215);
    else if (obj == m_vsplit && ev->type() == QEvent::Resize && !m_vsplitInit && isVisible())
        QTimer::singleShot(0, this, [this]() { initTopSplit(); });
    return QWidget::eventFilter(obj, ev);
}

void AudioPage::applyTopCompact(bool compact)
{
    if (compact == m_topCompact)
        return;
    m_topCompact = compact;
    if (m_cdLbl)
        m_cdLbl->setVisible(!compact);
    if (m_srKey)
        m_srKey->setVisible(!compact);
    if (m_countdown) {
        // Đồng hồ nhỏ lại khi khu trên thấp (QSS: QLabel#countdown[compact="true"]).
        m_countdown->setProperty("compact", compact);
        m_countdown->style()->unpolish(m_countdown);
        m_countdown->style()->polish(m_countdown);
    }
}

void AudioPage::initTopSplit()
{
    if (m_vsplitInit || !m_vsplit)
        return;
    const int total = m_vsplit->height();
    if (total < 320)
        return; // chưa có kích thước thật
    int top = m_savedTopH;
    if (top <= 0)
        top = QSettings().value(QStringLiteral("audio/topHeight"), -1).toInt();
    if (top <= 0) // mặc định: khoảng 1/4 chiều cao, 160–260 px
        top = qBound(160, total / 4, 260);
    top = qBound(150, top, total - 160);
    m_vsplit->setSizes({top, total - top});
    m_vsplitInit = true;
}

void AudioPage::onPageShown()
{
    initTopSplit();
    if (!m_vsplitInit)
        QTimer::singleShot(0, this, [this]() { initTopSplit(); });
    // Mở sẵn card âm thanh khi vào trang ÂM THANH (không mở lúc khởi động app),
    // để lần bấm phát đầu tiên không phải chờ card.
    if (m_engine)
        m_engine->warmUp();
    if (m_live >= 0)
        m_spectrum->setActive(true);
}

void AudioPage::testPlayFirst()
{
    if (activePlaylist() && !activePlaylist()->tracks.isEmpty())
        playTrack(0);
}

QString AudioPage::testFadeReport()
{
    Playlist *pl = activePlaylist();
    if (!pl || pl->tracks.isEmpty())
        return QStringLiteral("FADETEST: FAIL - khong co track\n");
    QString r;

    m_defFadeIn->setValue(3000);
    m_defFadeOut->setValue(2000);

    // CASE 1 — track HOÀN TOÀN MỚI (fadeIn/Out == -1) đi qua ĐÚNG playTrack ->
    // đọc giá trị fade mà AudioEngine THỰC SỰ nhận (không phải bản resolve chép tay).
    pl->tracks[0].fadeInMs = -1;
    pl->tracks[0].fadeOutMs = -1;
    playTrack(0);
    r += QString("1) track moi (unset) + default 3000/2000 -> engine in=%1 out=%2  %3\n")
             .arg(m_engine->dbgFadeInMs())
             .arg(m_engine->dbgFadeOutMs())
             .arg(m_engine->dbgFadeInMs() == 3000 && m_engine->dbgFadeOutMs() == 2000 ? "OK" : "SAI");

    // CASE 2 — MIGRATE: nạp 1 project "version 1" có track fadeInMs/Out == 0
    // (dữ liệu cũ, trước khi có Fade mặc định). Phải được coi là "chưa override".
    const QString vp = QDir::tempPath() + "/fade_v1_proj.phatnhac";
    {
        QFile pf(vp);
        if (pf.open(QIODevice::WriteOnly | QIODevice::Text))
            pf.write(QString("{\"app\":\"hai-tu-event\",\"version\":1,\"cues\":[],"
                             "\"audio\":{\"playlists\":[{\"id\":\"p1\",\"name\":\"PL\",\"tracks\":["
                             "{\"id\":\"t-old\",\"filePath\":\"%1\",\"name\":\"old.mp3\",\"volume\":100,"
                             "\"inPointMs\":0,\"outPointMs\":-1,\"fadeInMs\":0,\"fadeOutMs\":0,"
                             "\"endBehavior\":\"\",\"durationMs\":123456}]}]},"
                             "\"youtube\":{\"queue\":[]}}")
                         .arg(QString(pl->tracks[0].filePath).replace('\\', "/"))
                         .toUtf8());
    }
    AppState st;
    const QString err = ProjectIO::load(st, vp);
    if (!err.isEmpty() || st.playlists.isEmpty() || st.playlists[0].tracks.isEmpty()) {
        r += "2) MIGRATE: FAIL - khong nap duoc project v1 (" + err + ")\n";
    } else {
        const Track &ot = st.playlists[0].tracks[0];
        const qint64 efi = ot.fadeInMs < 0 ? m_defFadeIn->value() : ot.fadeInMs;
        const qint64 efo = ot.fadeOutMs < 0 ? m_defFadeOut->value() : ot.fadeOutMs;
        r += QString("2) project v1 fadeInMs:0 -> sau migrate track=%1/%2 (mong -1/-1), "
                     "resolve eff=%3/%4 (mong 3000/2000)  %5\n")
                 .arg(ot.fadeInMs).arg(ot.fadeOutMs).arg(efi).arg(efo)
                 .arg(ot.fadeInMs == -1 && ot.fadeOutMs == -1 && efi == 3000 && efo == 2000 ? "OK"
                                                                                            : "SAI");
    }

    // CASE 3 — override THẬT (fadeIn == 1000): đổi default lên 5000, phải KHÔNG bị đè.
    m_defFadeIn->setValue(5000);
    pl->tracks[0].fadeInMs = 1000;
    pl->tracks[0].fadeOutMs = -1;
    playTrack(0);
    r += QString("3) override in=1000, default doi -> 5000 -> engine in=%1 (mong 1000) out=%2 (mong 2000)  %3\n")
             .arg(m_engine->dbgFadeInMs())
             .arg(m_engine->dbgFadeOutMs())
             .arg(m_engine->dbgFadeInMs() == 1000 && m_engine->dbgFadeOutMs() == 2000 ? "OK" : "SAI");

    m_engine->stop();
    return r;
}

QString AudioPage::testSyncReport()
{
    // Gọi seekAudio ở nhiều vị trí, xác nhận waveform & thanh tiến trình LUÔN
    // hiển thị cùng 1 vị trí (Phần C).
    QString r;
    const qint64 pts[] = {5000, 60000, 123456, 300000, 1000};
    int mismatch = 0;
    for (qint64 t : pts) {
        seekAudio(t);
        const qint64 wv = m_wave->playheadMs();
        const qint64 sb = m_seekBar->timeMs();
        const bool ok = (wv == sb);
        if (!ok)
            ++mismatch;
        r += QString("seek %1 -> wave=%2 bar=%3 %4\n")
                 .arg(t).arg(wv).arg(sb).arg(ok ? "OK" : "LECH!");
    }
    r += mismatch == 0 ? "SYNCTEST: PASS\n" : QString("SYNCTEST: FAIL (%1)\n").arg(mismatch);
    return r;
}
void AudioPage::onPageHidden() { m_spectrum->setActive(false); }

bool AudioPage::handleAssignKey(QKeyEvent *e)
{
    Playlist *pl = activePlaylist();
    if (!pl || m_listeningKey < 0 || m_listeningKey >= pl->tracks.size()) {
        m_listeningKey = -1;
        return true;
    }
    if (e->key() == Qt::Key_Escape) {
        m_listeningKey = -1;
        refreshAll();
        emit status(QCoreApplication::translate("AudioPage", "Đã hủy gán phím."), false);
        return true;
    }
    if (e->key() == Qt::Key_Backspace || e->key() == Qt::Key_Delete) {
        pl->tracks[m_listeningKey].hotkey.clear();
        m_listeningKey = -1;
        refreshAll();
        emit status(QCoreApplication::translate("AudioPage", "Đã xóa phím tắt của bài."), false);
        return true;
    }
    const QString name = keyName(e);
    if (name.isEmpty()) {
        emit status(QCoreApplication::translate("AudioPage", "Phím này không gán được (phím Cách để dành cho phát/dừng)."), true);
        return true; // vẫn đang chờ, không thoát
    }
    // gỡ phím trùng ở bài khác
    for (Track &tr : pl->tracks)
        if (tr.hotkey == name)
            tr.hotkey.clear();
    pl->tracks[m_listeningKey].hotkey = name;
    const QString trackName = pl->tracks[m_listeningKey].name;
    m_listeningKey = -1;
    refreshAll();
    emit status(QCoreApplication::translate("AudioPage", "Đã gán phím [%1] cho “%2”.").arg(name, trackName), false);
    return true;
}

bool AudioPage::handleKey(QKeyEvent *e)
{
    if (m_listeningKey >= 0)
        return handleAssignKey(e);

    // Phím Cách LUÔN là phát / tạm dừng (không cho gán).
    if (e->key() == Qt::Key_Space) {
        togglePlay();
        return true;
    }

    // Mọi phím khác: nếu khớp hotkey của một bài thì phát bài đó.
    const QString name = keyName(e);
    if (name.isEmpty())
        return false;
    Playlist *pl = activePlaylist();
    if (!pl)
        return false;
    for (int i = 0; i < pl->tracks.size(); ++i)
        if (pl->tracks[i].hotkey == name) {
            armTrack(i);
            playTrack(i);
            return true;
        }
    return false;
}
