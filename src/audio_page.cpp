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
#include <QMouseEvent>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QRandomGenerator>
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
#include <QSet>
#include <QUuid>

#include <climits>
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
    // Logo cạnh nút PHỔ TẦN: kiểu Đồng hồ VU không có logo chìm trong nền như các kiểu
    // dạng cột, nên hiện logo ở đây. Bản Store: chỉ chữ "Music Play Show", không có HTE.
    {
        m_specLogo = new QWidget;
        auto *lh = new QHBoxLayout(m_specLogo);
        lh->setContentsMargins(0, 0, 0, 0);
        lh->setSpacing(6);
        QFont lf(QStringLiteral("Oswald"));
        lf.setBold(true);
        lf.setPixelSize(15);
        lf.setLetterSpacing(QFont::AbsoluteSpacing, 0.5);
        auto *txt = new QLabel;
        txt->setFont(lf);
#ifdef HTE_STORE_EDITION
        txt->setText(QStringLiteral("Music Play Show"));
        txt->setStyleSheet(QStringLiteral("color:#4FD1D9; background:transparent;"));
#else
        // Chữ trắng như logo chìm cũ trong khung phổ (anh Tuấn chọn 13/12: đẹp hơn icon vàng).
        txt->setText(QStringLiteral("HTE ProPlayer"));
        txt->setStyleSheet(QStringLiteral("color:%1; background:transparent;")
                               .arg(theme::color(theme::C::text).name()));
#endif
        lh->addWidget(txt);
        lh->addStretch(1);
        m_specLogo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        m_specLogo->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    // Kiểu đã chọn lần trước: đọc NGAY khi dựng (không chờ loadAppSettings).
    applySpecStyle(QSettings().value(QStringLiteral("audio/specStyle"), int(SpectrumWidget::Bars)).toInt());
    connect(m_specStyleGroup, &QActionGroup::triggered, this, [this](QAction *a) {
        applySpecStyle(a->data().toInt());
        QSettings st;
        st.setValue(QStringLiteral("audio/specStyle"), m_spectrum->style());
        st.sync(); // ghi ngay, không chờ lúc thoát
    });
    specHdr->setMenu(specMenu);
    auto *specHdrRow = new QHBoxLayout;
    specHdrRow->setContentsMargins(0, 0, 0, 0);
    specHdrRow->setSpacing(theme::kSp8);
    specHdrRow->addWidget(specHdr);
    specHdrRow->addWidget(m_specLogo, 1, Qt::AlignVCenter); // khung hẹp: logo bị cắt, không đẩy rộng cột
    scv->addLayout(specHdrRow);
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
    // Bấm vào đồng hồ: đổi giữa thời gian còn lại (-03:26) và đã phát (01:41). Nhớ lại giữa các lần mở.
    m_cdElapsed = QSettings().value(QStringLiteral("audio/countdownElapsed"), false).toBool();
    m_countdown->setCursor(Qt::PointingHandCursor);
    m_countdown->setToolTip(QCoreApplication::translate("AudioPage", "Bấm để đổi: thời gian còn lại (số âm) / đã phát"));
    m_countdown->installEventFilter(this);
    icv->addWidget(m_countdown);
    auto *cdLbl = new QLabel(m_cdElapsed ? QCoreApplication::translate("AudioPage", "ĐÃ PHÁT")
                                         : QCoreApplication::translate("AudioPage", "ĐẾM NGƯỢC"));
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

    // ---- Điều khiển MỘT CHẠM lúc đang dẫn: MC nói / Fade out / Điệp khúc / Lặp cả list /
    //      Trộn bài / Chuyển bài mượt. Chuột phải từng nút: chỉnh mức, thời gian, gán phím.
    auto *quickRow = new QHBoxLayout;
    quickRow->setSpacing(8);
    auto *qhdr = new QLabel(QCoreApplication::translate("AudioPage", "Một chạm:"));
    qhdr->setObjectName("dimLabel");
    qhdr->setToolTip(QCoreApplication::translate("AudioPage", "Chuột phải từng nút để chỉnh mức, thời gian và gán phím."));
    quickRow->addWidget(qhdr);
    m_mcBtn = new QPushButton;
    m_fadeOutBtn = new QPushButton;
    m_chorusBtn = new QPushButton;
    m_loopListBtn = new QPushButton(QCoreApplication::translate("AudioPage", "Lặp cả list"));
    m_shuffleBtn = new QPushButton(QCoreApplication::translate("AudioPage", "Trộn bài"));
    setUiIcon(m_mcBtn, "mic", 16);
    setUiIcon(m_fadeOutBtn, "trending-down", 16);
    setUiIcon(m_chorusBtn, "music", 16);
    setUiIcon(m_loopListBtn, "repeat", 16);
    setUiIcon(m_shuffleBtn, "shuffle", 16);
    for (QPushButton *b : {m_mcBtn, m_fadeOutBtn, m_loopListBtn, m_shuffleBtn})
        b->setCheckable(true);
    for (QPushButton *b : {m_mcBtn, m_fadeOutBtn, m_chorusBtn, m_loopListBtn, m_shuffleBtn}) {
        b->setFocusPolicy(Qt::NoFocus); // phím Cách luôn là phát/dừng, không "bấm" nhầm nút
        b->setContextMenuPolicy(Qt::CustomContextMenu);
    }
    quickRow->addWidget(m_mcBtn);
    quickRow->addWidget(m_fadeOutBtn);
    quickRow->addWidget(m_chorusBtn);
    quickRow->addSpacing(theme::kSp8);
    quickRow->addWidget(m_loopListBtn);
    quickRow->addWidget(m_shuffleBtn);
    quickRow->addSpacing(theme::kSp8);
    auto *xfLbl = new QLabel(QCoreApplication::translate("AudioPage", "Chuyển bài"));
    quickRow->addWidget(xfLbl);
    // ComboBox (không phải ô gõ số) -> phím tắt vẫn chạy khi vừa bấm vào nó.
    auto *xf = new QComboBox;
    xf->setObjectName("xfadeBox");
    xf->addItem(QCoreApplication::translate("AudioPage", "Tắt (đổi ngay)"), 0);
    for (int sec : {1, 2, 3, 4, 5, 6, 8, 10})
        xf->addItem(QStringLiteral("%1 s").arg(sec), sec * 1000);
    xf->setToolTip(QCoreApplication::translate("AudioPage", "Đổi bài bằng tay lúc đang phát (bấm bài khác, phím tắt, Bài kế/Bài trước): "
        "bài đang phát nhỏ dần trong thời gian này rồi bài mới lên dần. Tắt = đổi ngay như trước."));
    xfLbl->setToolTip(xf->toolTip());
    quickRow->addWidget(xf);
    m_xfadeBox = xf;
    quickRow->addStretch(1);
    m_ctlKeysBtn = new QToolButton;
    m_ctlKeysBtn->setObjectName("specTitleBtn");
    m_ctlKeysBtn->setText(QCoreApplication::translate("AudioPage", "Phím điều khiển  ▾"));
    m_ctlKeysBtn->setIcon(uiIcon("keyboard"));
    m_ctlKeysBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_ctlKeysBtn->setPopupMode(QToolButton::InstantPopup);
    m_ctlKeysBtn->setCursor(Qt::PointingHandCursor);
    m_ctlKeysBtn->setFocusPolicy(Qt::NoFocus);
    auto *ctlMenu = new QMenu(m_ctlKeysBtn);
    m_ctlKeysBtn->setMenu(ctlMenu);
    connect(ctlMenu, &QMenu::aboutToShow, this, [this, ctlMenu]() {
        ctlMenu->clear();
        QAction *hint = ctlMenu->addAction(QCoreApplication::translate("AudioPage", "Bấm một dòng rồi nhấn phím muốn gán"));
        hint->setEnabled(false);
        ctlMenu->addSeparator();
        for (int c = 0; c < CtlCount; ++c) {
            const QString k = m_ctlKeys[c].isEmpty() ? QCoreApplication::translate("AudioPage", "(chưa gán)") : m_ctlKeys[c];
            ctlMenu->addAction(ctlLabel(c) + QLatin1Char('\t') + k, this, [this, c]() { startAssignCtl(c); });
        }
        ctlMenu->addSeparator();
        ctlMenu->addAction(QCoreApplication::translate("AudioPage", "Trả phím về mặc định"), this, [this]() {
            QStringList skipped;
            for (int c = 0; c < CtlCount; ++c) {
                const QString d = ctlDefaultKey(c);
                const QString owner = d.isEmpty() ? QString() : trackKeyOwner(d);
                if (!owner.isEmpty()) {
                    skipped << QStringLiteral("%1 (%2)").arg(d, owner);
                    continue; // phím mặc định đang dùng cho một bài -> giữ nguyên
                }
                m_ctlKeys[c] = d;
            }
            saveAppSettings();
            refreshCtlUi();
            emit status(skipped.isEmpty()
                            ? QCoreApplication::translate("AudioPage", "Đã trả phím điều khiển về mặc định.")
                            : QCoreApplication::translate("AudioPage", "Đã trả phím về mặc định, trừ phím đang dùng cho bài: %1").arg(skipped.join(", ")),
                        !skipped.isEmpty());
        });
    });
    quickRow->addWidget(m_ctlKeysBtn);
    botRow->addLayout(quickRow);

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
        updateCountdown(t, m_lenMs);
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
    // Một chạm
    connect(m_mcBtn, &QPushButton::clicked, this, [this]() { toggleMcTalk(); });
    connect(m_fadeOutBtn, &QPushButton::clicked, this, [this]() { startFadeOut(); });
    connect(m_chorusBtn, &QPushButton::clicked, this, [this]() { jumpToChorus(); });
    connect(m_loopListBtn, &QPushButton::clicked, this, [this](bool on) { setLoopList(on); });
    connect(m_shuffleBtn, &QPushButton::clicked, this, [this](bool on) { setShuffle(on); });
    const QPair<QPushButton *, int> ctlBtns[] = {{m_mcBtn, CtlMc}, {m_fadeOutBtn, CtlFadeOut}, {m_chorusBtn, CtlChorus},
                                                 {m_loopListBtn, CtlLoopList}, {m_shuffleBtn, CtlShuffle}};
    for (const auto &cb : ctlBtns) {
        QPushButton *b = cb.first;
        const int c = cb.second;
        connect(b, &QWidget::customContextMenuRequested, this,
                [this, b, c](const QPoint &pos) { showCtlMenu(c, b, b->mapToGlobal(pos)); });
    }
    for (int c = 0; c < CtlCount; ++c)
        m_ctlKeys[c] = ctlDefaultKey(c); // loadAppSettings() nạp phím đã gán (nếu có)
    refreshCtlUi();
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
    connect(m_grid, &TrackGridWidget::goRequested, this, [this](int i) { armTrack(i); switchTo(i, activePlaylist()); });
    connect(m_grid, &TrackGridWidget::editRequested, this, &AudioPage::editTrack);
    connect(m_grid, &TrackGridWidget::assignKeyRequested, this, [this](int i) {
        m_listeningCtl = -1;
        m_listeningKey = i;
        refreshAll();
        emit status(QCoreApplication::translate("AudioPage", "Nhấn phím muốn gán cho bài này…  (Esc = hủy · Backspace = xóa phím · trừ phím Cách)"), false);
    });
    connect(m_grid, &TrackGridWidget::deleteRequested, this, &AudioPage::deleteTrack);
    connect(m_grid, &TrackGridWidget::renameRequested, this, &AudioPage::renameTrack);
    connect(m_grid, &TrackGridWidget::moveRequested, this, &AudioPage::moveTrack);
    connect(m_grid, &TrackGridWidget::reorderRequested, this, [this](int from, int before) {
        Playlist *pl = activePlaylist();
        if (pl && from >= 0 && from < pl->tracks.size())
            moveTrackTo(pl->id, from, pl->tracks[from].id, pl->id, before);
    });
    connect(m_playlists, &PlaylistPanel::trackDropped, this,
            [this](const QString &fromId, const QString &trackId, int fromIndex, const QString &toId) {
                moveTrackTo(fromId, fromIndex, trackId, toId, INT_MAX); // vào cuối playlist đích
            });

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
    m_grid->setPlaylistId(pl ? pl->id : QString());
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
    cancelPending(false);
    m_engine->stop();
    m_engine->setUserGain(1.0);
    m_shufflePlayed.clear();
    m_shuffleNextId.clear();
    m_history.clear();
    m_listeningCtl = -1;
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
    // Dự án cũ có bài dùng trùng phím với nút điều khiển (vd F2): phím chạy nút điều khiển.
    QStringList clash;
    for (int c = 0; c < CtlCount; ++c)
        if (!m_ctlKeys[c].isEmpty() && !trackKeyOwner(m_ctlKeys[c]).isEmpty())
            clash << m_ctlKeys[c];
    if (!clash.isEmpty())
        emit status(QCoreApplication::translate("AudioPage", "Phím %1 vừa là phím của nút điều khiển vừa là phím của bài: bấm sẽ chạy nút điều khiển. "
                                                             "Đổi ở “Phím điều khiển” hoặc gán lại phím cho bài.")
                        .arg(clash.join(", ")),
                    true);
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
    if (len > 0)
        updateCountdown(ms, len);
}

void AudioPage::playTrack(int i, Playlist *pl, qint64 startMs)
{
    if (!pl)
        pl = activePlaylist();
    if (!pl || i < 0 || i >= pl->tracks.size())
        return;
    if (m_pending == Pending::StopAfterFade || m_pending == Pending::ChorusSeek) {
        cancelPending(false); // đang Fade out mà chọn bài khác -> bài mới phát bình thường
        m_engine->setUserGain(1.0);
    }
    if (pl->id != m_livePlaylistId) {
        m_shufflePlayed.clear(); // sang playlist khác: vòng trộn mới
        m_history.clear();
    }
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
    m_engine->open(eff, startMs >= 0 ? startMs : (eff.inPointMs > 0 ? eff.inPointMs : 0));
    m_live = i;
    m_livePlaylistId = pl->id;
    if (m_history.isEmpty() || m_history.last() != t.id) {
        m_history << t.id;
        while (m_history.size() > 200)
            m_history.removeFirst();
    }
    if (m_shuffle && !m_shufflePlayed.contains(t.id))
        m_shufflePlayed << t.id;
    pickShuffleNext(pl, i);
    if (pl == activePlaylist()) { // m_armed là chỉ số trong playlist đang XEM
        const int n = nextIndex(pl, i); // theo Lặp cả list / Trộn
        m_armed = n >= 0 ? n : qMin(i + 1, int(pl->tracks.size()) - 1);
    }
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
    cancelPending(false);
    m_engine->stop();
    m_engine->setUserGain(1.0); // Fade out / chuyển bài dở dang không ảnh hưởng lần phát sau
    m_shuffleNextId.clear();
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
    if (m_live < 0) { // chưa phát: như cũ, phát bài sau bài đang chọn sẵn
        const int n = qMin(m_armed + 1, int(pl->tracks.size()) - 1);
        if (n >= 0) {
            if (pl == activePlaylist())
                armTrack(n);
            playTrack(n, pl);
        }
        return;
    }
    // Đang chờ chuyển bài mượt: bấm tiếp thì đi tiếp từ bài sắp phát
    const int cur = (m_pending == Pending::Switch && m_pendingPlaylistId == pl->id) ? m_pendingIndex : m_live;
    const int n = nextIndex(pl, cur);
    if (n < 0) {
        emit status(QCoreApplication::translate("AudioPage", "Đã tới bài cuối danh sách."), false);
        return;
    }
    if (n != m_live || m_shuffle || m_loopList) {
        if (pl == activePlaylist())
            armTrack(n);
        switchTo(n, pl);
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
    int n = qMax(0, base - 1);
    if (m_live >= 0 && m_shuffle && m_history.size() >= 2) {
        // Đang trộn: Bài trước = bài vừa phát trước đó (không phải bài đứng trước trong list)
        const QString prevId = m_history.at(m_history.size() - 2);
        for (int k = 0; k < pl->tracks.size(); ++k)
            if (pl->tracks[k].id == prevId) {
                m_history.removeLast(); // bỏ bài hiện tại; playTrack thêm lại bài trước
                m_history.removeLast();
                n = k;
                break;
            }
    } else if (m_live >= 0 && m_loopList && base == 0) {
        n = int(pl->tracks.size()) - 1; // Lặp cả list: từ bài đầu lùi về bài cuối
    }
    if (pl == activePlaylist())
        armTrack(n);
    if (m_live >= 0)
        switchTo(n, pl);
    else
        playTrack(n, pl);
}

void AudioPage::handleTrackEnd()
{
    if (m_pending == Pending::StopAfterFade) { // đang Fade out thì bài hết luôn -> dừng
        stopPlayback();
        return;
    }
    if (m_pending == Pending::Switch) { // đang chuyển bài mượt mà bài cũ hết -> sang bài mới ngay
        runPendingSwitch();
        return;
    }
    Playlist *pl = livePlaylist();
    if (!pl || m_live < 0 || m_live >= pl->tracks.size()) {
        stopPlayback();
        return;
    }
    const Track &t = pl->tracks[m_live];
    const QString beh = t.endBehavior.isEmpty() ? m_globalEnd : t.endBehavior;
    if (beh == "loop") {
        const qint64 inP = t.inPointMs > 0 ? t.inPointMs : 0;
        const qint64 len = m_engine->length();
        if (t.outPointMs >= 0 && len > 0 && t.outPointMs < len - 1000) {
            // Có out-point trước cuối file: VLC vẫn đang phát -> tua về là đủ (liền mạch).
            m_engine->seek(inP);
            m_engine->play();
        } else {
            // Tới cuối file: seek()+play() không phát lại được (lỗi "bật Lặp mà không lặp",
            // 13/12) -> mở lại bài từ in-point.
            m_engine->restartAt(inP);
        }
    } else if (beh == "stop") {
        stopPlayback();
    } else {
        const int n = nextIndex(pl, m_live); // theo Lặp cả list / Trộn bài
        if (n >= 0)
            playTrack(n, pl);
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
    if (m_pending == Pending::Switch && m_pendingPlaylistId == pl->id)
        cancelPending(true); // chỉ số bài sắp chuyển tới không còn đúng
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
    if (m_pendingPlaylistId == pl->id)
        fix(m_pendingIndex);
    if (pl->id == m_livePlaylistId)
        fix(m_live); // chỉ đổi chỉ số live khi đổi chỗ TRONG playlist đang phát
    fix(m_listeningKey);
    refreshAll();
}

void AudioPage::moveTrackTo(const QString &fromId, int from, const QString &trackId, const QString &toId, int before)
{
    Playlist *src = nullptr, *dst = nullptr;
    for (Playlist &p : m_state->playlists) {
        if (p.id == fromId)
            src = &p;
        if (p.id == toId)
            dst = &p;
    }
    if (!src || !dst)
        return;
    // Chỉ số kéo có thể cũ (danh sách vừa đổi): tìm lại theo id bài.
    if (from < 0 || from >= src->tracks.size() || (!trackId.isEmpty() && src->tracks[from].id != trackId)) {
        from = -1;
        for (int i = 0; i < src->tracks.size(); ++i)
            if (src->tracks[i].id == trackId) {
                from = i;
                break;
            }
        if (from < 0)
            return;
    }
    // Bài nào thiếu id / trùng id (dự án cũ, sửa tay) -> cấp id mới để tìm lại đúng bài.
    {
        QSet<QString> seen;
        for (Playlist &p : m_state->playlists)
            for (Track &t : p.tracks) {
                if (t.id.isEmpty() || seen.contains(t.id))
                    t.id = QUuid::createUuid().toString(QUuid::Id128);
                seen.insert(t.id);
            }
    }
    // Nhớ các bài đang được trỏ tới theo id, đổi chỗ xong thì tìm lại chỉ số.
    auto idOf = [](const Playlist *p, int i) {
        return (p && i >= 0 && i < p->tracks.size()) ? p->tracks[i].id : QString();
    };
    Playlist *act = activePlaylist();
    Playlist *pend = nullptr;
    for (Playlist &p : m_state->playlists)
        if (p.id == m_pendingPlaylistId)
            pend = &p;
    const QString armedId = idOf(act, m_armed);
    const QString liveId = idOf(livePlaylist(), m_live);
    const QString pendId = m_pending == Pending::Switch ? idOf(pend, m_pendingIndex) : QString();
    const QString listenId = idOf(act, m_listeningKey);

    Track t = src->tracks.takeAt(from);
    if (src == dst && before > from)
        --before; // đã rút bài ra nên các bài sau lùi 1
    before = qBound(0, before, int(dst->tracks.size()));
    bool keyCleared = false;
    if (src != dst && !t.hotkey.isEmpty())
        for (const Track &o : dst->tracks)
            if (o.hotkey == t.hotkey) { // phím tắt chỉ riêng trong một playlist
                t.hotkey.clear();
                keyCleared = true;
                break;
            }
    const QString name = t.name;
    dst->tracks.insert(before, t);

    auto locate = [this](const QString &id, QString *plId) {
        for (Playlist &p : m_state->playlists)
            for (int i = 0; i < p.tracks.size(); ++i)
                if (p.tracks[i].id == id) {
                    if (plId)
                        *plId = p.id;
                    return i;
                }
        return -1;
    };
    if (!liveId.isEmpty()) // bài đang phát vẫn phát tiếp, kể cả khi đã sang playlist khác
        m_live = locate(liveId, &m_livePlaylistId);
    if (!pendId.isEmpty())
        m_pendingIndex = locate(pendId, &m_pendingPlaylistId);
    act = activePlaylist();
    auto indexInActive = [act](const QString &id) {
        if (act)
            for (int i = 0; i < act->tracks.size(); ++i)
                if (act->tracks[i].id == id)
                    return i;
        return -1;
    };
    const int n = act ? int(act->tracks.size()) : 0;
    if (!armedId.isEmpty()) {
        const int a = indexInActive(armedId);
        m_armed = a >= 0 ? a : qMin(m_armed, n - 1); // bài đang chọn đã sang playlist khác
    }
    m_listeningKey = listenId.isEmpty() ? -1 : indexInActive(listenId);

    if (src != dst)
        emit status(keyCleared ? QCoreApplication::translate("AudioPage", "Đã chuyển “%1” sang “%2” (bỏ phím tắt vì trùng với bài ở đó).").arg(name, dst->name)
                               : QCoreApplication::translate("AudioPage", "Đã chuyển “%1” sang “%2”.").arg(name, dst->name),
                    false);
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
    if (m_spectrum && s.contains("specStyle"))
        applySpecStyle(s.value("specStyle").toInt());
    if (m_specPeakAct && s.contains("specPeakHold"))
        m_specPeakAct->setChecked(s.value("specPeakHold").toBool());
    m_tileWidthVal = qBound(110, s.value("tileWidth", m_tileWidthVal).toInt(), 220);
    m_tileFontPct = qBound(80, s.value("tileFontPct", m_tileFontPct).toInt(), 160);
    if (m_grid) {
        m_grid->setTileWidth(m_tileWidthVal);
        m_grid->setTextScale(m_tileFontPct);
    }
    setSizeMode(m_sizeModeFont); // nạp lại giá trị lên thanh kéo
    // Một chạm
    m_duckPct = qBound(0, s.value("duckPct", m_duckPct).toInt(), 90);
    m_duckRampMs = qBound(0, s.value("duckRampMs", m_duckRampMs).toInt(), 5000);
    m_fadeOutMs = qBound(500, s.value("fadeOutMs", m_fadeOutMs).toInt(), 20000);
    setLoopList(s.value("loopList", false).toBool());
    setShuffle(s.value("shuffle", false).toBool());
    if (m_xfadeBox) {
        const int xi = m_xfadeBox->findData(s.value("xfadeMs", 0).toInt());
        m_xfadeBox->setCurrentIndex(xi >= 0 ? xi : 0);
    }
    s.beginGroup(QStringLiteral("ctlKeys"));
    for (int c = 0; c < CtlCount; ++c)
        if (s.contains(ctlId(c)))
            m_ctlKeys[c] = s.value(ctlId(c)).toString(); // "" = người dùng đã bỏ phím
    s.endGroup();
    refreshCtlUi();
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
    if (m_spectrum)
        s.setValue("specStyle", m_spectrum->style());
    if (m_specPeakAct)
        s.setValue("specPeakHold", m_specPeakAct->isChecked());
    s.setValue("tileWidth", m_tileWidthVal);
    s.setValue("tileFontPct", m_tileFontPct);
    s.setValue("duckPct", m_duckPct);
    s.setValue("duckRampMs", m_duckRampMs);
    s.setValue("fadeOutMs", m_fadeOutMs);
    s.setValue("loopList", m_loopList);
    s.setValue("shuffle", m_shuffle);
    if (m_xfadeBox)
        s.setValue("xfadeMs", m_xfadeBox->currentData().toInt());
    s.beginGroup(QStringLiteral("ctlKeys"));
    for (int c = 0; c < CtlCount; ++c)
        s.setValue(ctlId(c), m_ctlKeys[c]);
    s.endGroup();
    s.endGroup();
}

void AudioPage::applySpecStyle(int style)
{
    if (!m_spectrum)
        return;
    m_spectrum->setStyle(style); // tự kẹp vào khoảng hợp lệ
    const int cur = m_spectrum->style();
    if (m_specStyleGroup)
        for (QAction *a : m_specStyleGroup->actions())
            a->setChecked(a->data().toInt() == cur);
    const bool vu = cur == SpectrumWidget::Vu;
    if (m_specPeakAct)
        m_specPeakAct->setEnabled(!vu); // giữ đỉnh chỉ cho kiểu dạng cột
    if (m_specLogo)
        m_specLogo->setVisible(vu); // VU không có logo chìm -> hiện logo cạnh nút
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

void AudioPage::updateCountdown(qint64 posMs, qint64 lenMs)
{
    m_cdPos = posMs;
    m_cdLen = lenMs;
    if (!m_countdown)
        return;
    const qint64 v = m_cdElapsed ? qBound<qint64>(0, posMs, qMax<qint64>(0, lenMs))
                                 : qMax<qint64>(0, lenMs - posMs);
    const QTime q = QTime(0, 0).addMSecs(int(v));
    const QString s = q.hour() > 0 ? q.toString("h:mm:ss") : q.toString("mm:ss");
    // Còn lại: có dấu trừ để không nhầm với thời gian đã phát (khi khu trên thu gọn mất nhãn).
    m_countdown->setText((!m_cdElapsed && lenMs > 0) ? QStringLiteral("-") + s : s);
}

void AudioPage::toggleCountdownMode()
{
    m_cdElapsed = !m_cdElapsed;
    QSettings().setValue(QStringLiteral("audio/countdownElapsed"), m_cdElapsed);
    if (m_cdLbl)
        m_cdLbl->setText(m_cdElapsed ? QCoreApplication::translate("AudioPage", "ĐÃ PHÁT")
                                     : QCoreApplication::translate("AudioPage", "ĐẾM NGƯỢC"));
    updateCountdown(m_cdPos, m_cdLen);
}

bool AudioPage::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj == m_countdown && ev->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(ev);
        if (me->button() == Qt::LeftButton) {
            toggleCountdownMode();
            return true;
        }
    }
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
    for (int c = 0; c < CtlCount; ++c)
        if (m_ctlKeys[c] == name) {
            emit status(QCoreApplication::translate("AudioPage", "Phím [%1] đang dùng cho nút “%2”. Chọn phím khác (Esc = hủy).")
                            .arg(name, ctlLabel(c)),
                        true);
            return true; // vẫn đang chờ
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
    if (m_listeningCtl >= 0)
        return handleAssignCtlKey(e);
    if (m_listeningKey >= 0)
        return handleAssignKey(e);

    // Phím Cách LUÔN là phát / tạm dừng (không cho gán).
    if (e->key() == Qt::Key_Space) {
        togglePlay();
        return true;
    }

    const QString name = keyName(e);
    if (name.isEmpty())
        return false;
    // Phím của nút điều khiển (MC nói, Fade out...) trước, rồi mới tới phím của bài.
    if (!e->isAutoRepeat()) {
        for (int c = 0; c < CtlCount; ++c)
            if (m_ctlKeys[c] == name) {
                runCtl(c);
                return true;
            }
    } else {
        for (int c = 0; c < CtlCount; ++c)
            if (m_ctlKeys[c] == name)
                return true; // giữ phím lâu: không bật/tắt liên tục
    }
    // Mọi phím khác: nếu khớp hotkey của một bài thì phát bài đó.
    Playlist *pl = activePlaylist();
    if (!pl)
        return false;
    for (int i = 0; i < pl->tracks.size(); ++i)
        if (pl->tracks[i].hotkey == name) {
            armTrack(i);
            switchTo(i, pl);
            return true;
        }
    return false;
}

// =====================================================================
// Điều khiển một chạm: MC nói, Fade out, Điệp khúc, Lặp cả list, Trộn bài,
// Chuyển bài mượt, phím điều khiển gán được.
// =====================================================================

QString AudioPage::ctlId(int c)
{
    switch (c) {
    case CtlMc: return QStringLiteral("mcTalk");
    case CtlFadeOut: return QStringLiteral("fadeOut");
    case CtlChorus: return QStringLiteral("chorus");
    case CtlNext: return QStringLiteral("next");
    case CtlPrev: return QStringLiteral("prev");
    case CtlStop: return QStringLiteral("stop");
    case CtlLoopList: return QStringLiteral("loopList");
    case CtlShuffle: return QStringLiteral("shuffle");
    default: return QString();
    }
}

QString AudioPage::ctlDefaultKey(int c)
{
    // Phím F (ít khi gán cho bài) để không đè phím của các dự án cũ.
    switch (c) {
    case CtlMc: return QStringLiteral("F2");
    case CtlFadeOut: return QStringLiteral("F3");
    case CtlChorus: return QStringLiteral("F4");
    default: return QString();
    }
}

QString AudioPage::ctlLabel(int c) const
{
    switch (c) {
    case CtlMc: return QCoreApplication::translate("AudioPage", "MC nói");
    case CtlFadeOut: return QCoreApplication::translate("AudioPage", "Fade out");
    case CtlChorus: return QCoreApplication::translate("AudioPage", "Điệp khúc");
    case CtlNext: return QCoreApplication::translate("AudioPage", "Bài tiếp theo");
    case CtlPrev: return QCoreApplication::translate("AudioPage", "Bài trước");
    case CtlStop: return QCoreApplication::translate("AudioPage", "Dừng phát");
    case CtlLoopList: return QCoreApplication::translate("AudioPage", "Lặp cả list");
    case CtlShuffle: return QCoreApplication::translate("AudioPage", "Trộn bài");
    default: return QString();
    }
}

QString AudioPage::trackKeyOwner(const QString &key) const
{
    if (key.isEmpty())
        return QString();
    for (const Playlist &pl : m_state->playlists)
        for (const Track &t : pl.tracks)
            if (t.hotkey == key)
                return t.name;
    return QString();
}

void AudioPage::runCtl(int c)
{
    switch (c) {
    case CtlMc: toggleMcTalk(); break;
    case CtlFadeOut: startFadeOut(); break;
    case CtlChorus: jumpToChorus(); break;
    case CtlNext: nextTrack(); break;
    case CtlPrev: prevTrack(); break;
    case CtlStop: stopPlayback(); break;
    case CtlLoopList:
        setLoopList(!m_loopList);
        emit status(m_loopList ? QCoreApplication::translate("AudioPage", "Lặp cả list: BẬT") : QCoreApplication::translate("AudioPage", "Lặp cả list: TẮT"), false);
        break;
    case CtlShuffle:
        setShuffle(!m_shuffle);
        emit status(m_shuffle ? QCoreApplication::translate("AudioPage", "Trộn bài: BẬT") : QCoreApplication::translate("AudioPage", "Trộn bài: TẮT"), false);
        break;
    default: break;
    }
}

void AudioPage::refreshCtlUi()
{
    auto withKey = [this](int c, const QString &text) {
        return m_ctlKeys[c].isEmpty() ? text : QStringLiteral("%1  [%2]").arg(text, m_ctlKeys[c]);
    };
    const QString rightClick = QCoreApplication::translate("AudioPage", "Chuột phải: chỉnh và gán phím.");
    if (m_mcBtn) {
        m_mcBtn->setText(withKey(CtlMc, ctlLabel(CtlMc)));
        m_mcBtn->setChecked(m_engine && m_engine->isDucked());
        m_mcBtn->setToolTip(QCoreApplication::translate("AudioPage", "Hạ nhạc xuống %1% cho MC nói, bấm lại là nhạc lên. Hạ và lên trong %2 s.")
                                .arg(m_duckPct)
                                .arg(QString::number(m_duckRampMs / 1000.0, 'g', 2))
                            + QLatin1Char('\n') + rightClick);
        m_mcBtn->setAccessibleName(ctlLabel(CtlMc));
    }
    if (m_fadeOutBtn) {
        const QString sec = QString::number(m_fadeOutMs / 1000.0, 'g', 3);
        m_fadeOutBtn->setText(withKey(CtlFadeOut, QCoreApplication::translate("AudioPage", "Fade out %1 s").arg(sec)));
        m_fadeOutBtn->setChecked(m_pending == Pending::StopAfterFade);
        m_fadeOutBtn->setToolTip(QCoreApplication::translate("AudioPage", "Nhạc nhỏ dần trong %1 s rồi dừng, không bị cụt. Bấm lại lúc đang nhỏ dần để hủy.").arg(sec)
                                 + QLatin1Char('\n') + rightClick);
        m_fadeOutBtn->setAccessibleName(ctlLabel(CtlFadeOut));
    }
    if (m_chorusBtn) {
        m_chorusBtn->setText(withKey(CtlChorus, ctlLabel(CtlChorus)));
        m_chorusBtn->setToolTip(QCoreApplication::translate("AudioPage", "Nhảy tới điệp khúc đã đánh dấu của bài đang phát. Chưa phát thì phát bài đang chọn từ điệp khúc.")
                                + QLatin1Char('\n') + rightClick);
        m_chorusBtn->setAccessibleName(ctlLabel(CtlChorus));
    }
    if (m_loopListBtn) {
        m_loopListBtn->setText(withKey(CtlLoopList, ctlLabel(CtlLoopList)));
        m_loopListBtn->setChecked(m_loopList);
        m_loopListBtn->setToolTip(QCoreApplication::translate("AudioPage", "Hết bài cuối thì quay lại bài đầu (khi “Khi hết bài” là Kế tiếp). Lặp một bài: chọn Lặp.")
                                  + QLatin1Char('\n') + rightClick);
        m_loopListBtn->setAccessibleName(ctlLabel(CtlLoopList));
    }
    if (m_shuffleBtn) {
        m_shuffleBtn->setText(withKey(CtlShuffle, ctlLabel(CtlShuffle)));
        m_shuffleBtn->setChecked(m_shuffle);
        m_shuffleBtn->setToolTip(QCoreApplication::translate("AudioPage", "Bài kế tiếp chọn ngẫu nhiên, không lặp lại bài đã phát cho tới hết vòng. Bài được chọn sẵn có viền xanh.")
                                 + QLatin1Char('\n') + rightClick);
        m_shuffleBtn->setAccessibleName(ctlLabel(CtlShuffle));
    }
}

void AudioPage::showCtlMenu(int c, QWidget *anchor, const QPoint &globalPos)
{
    QMenu menu(anchor);
    if (c == CtlMc) {
        QMenu *lv = menu.addMenu(QCoreApplication::translate("AudioPage", "Mức nhạc khi MC nói"));
        for (int pct : {20, 30, 40, 50, 60, 70}) {
            QAction *a = lv->addAction(QStringLiteral("%1%").arg(pct));
            a->setCheckable(true);
            a->setChecked(pct == m_duckPct);
            connect(a, &QAction::triggered, this, [this, pct]() {
                m_duckPct = pct;
                if (m_engine->isDucked())
                    m_engine->setDuck(true, pct / 100.0, m_duckRampMs);
                saveAppSettings();
                refreshCtlUi();
            });
        }
        QMenu *rp = menu.addMenu(QCoreApplication::translate("AudioPage", "Thời gian hạ / lên lại"));
        for (int ms : {300, 600, 1000, 2000}) {
            QAction *a = rp->addAction(QString::number(ms / 1000.0, 'g', 2) + QStringLiteral(" s"));
            a->setCheckable(true);
            a->setChecked(ms == m_duckRampMs);
            connect(a, &QAction::triggered, this, [this, ms]() {
                m_duckRampMs = ms;
                saveAppSettings();
                refreshCtlUi();
            });
        }
    } else if (c == CtlFadeOut) {
        QMenu *d = menu.addMenu(QCoreApplication::translate("AudioPage", "Thời gian Fade out"));
        for (int sec : {1, 2, 3, 5, 8, 10}) {
            QAction *a = d->addAction(QStringLiteral("%1 s").arg(sec));
            a->setCheckable(true);
            a->setChecked(sec * 1000 == m_fadeOutMs);
            connect(a, &QAction::triggered, this, [this, sec]() {
                m_fadeOutMs = sec * 1000;
                saveAppSettings();
                refreshCtlUi();
            });
        }
    } else if (c == CtlChorus) {
        Playlist *pl = livePlaylist();
        const bool live = pl && m_live >= 0 && m_live < pl->tracks.size();
        QAction *mk = menu.addAction(QCoreApplication::translate("AudioPage", "Đánh dấu điệp khúc tại vị trí đang phát"),
                                     this, [this]() { markChorusHere(); });
        mk->setEnabled(live);
        QAction *rm = menu.addAction(QCoreApplication::translate("AudioPage", "Bỏ điểm điệp khúc của bài đang phát"),
                                     this, [this]() { clearChorusLive(); });
        rm->setEnabled(live && pl->tracks[m_live].chorusMs >= 0);
        QAction *hint = menu.addAction(QCoreApplication::translate("AudioPage", "Đặt chính xác: chuột phải thẻ bài > ⚙ > Điệp khúc"));
        hint->setEnabled(false);
    }
    if (!menu.isEmpty())
        menu.addSeparator();
    const QString k = m_ctlKeys[c];
    menu.addAction(uiIcon("keyboard"),
                   k.isEmpty() ? QCoreApplication::translate("AudioPage", "Gán phím…")
                               : QCoreApplication::translate("AudioPage", "Đổi phím… (đang là %1)").arg(k),
                   this, [this, c]() { startAssignCtl(c); });
    if (!k.isEmpty())
        menu.addAction(QCoreApplication::translate("AudioPage", "Bỏ phím"), this, [this, c]() {
            m_ctlKeys[c].clear();
            saveAppSettings();
            refreshCtlUi();
        });
    menu.exec(globalPos);
}

void AudioPage::startAssignCtl(int c)
{
    if (c < 0 || c >= CtlCount)
        return;
    m_listeningKey = -1;
    m_listeningCtl = c;
    refreshAll();
    emit status(QCoreApplication::translate("AudioPage", "Nhấn phím muốn gán cho “%1”…  (Esc = hủy · Backspace = bỏ phím · trừ phím Cách)").arg(ctlLabel(c)),
                false);
}

bool AudioPage::handleAssignCtlKey(QKeyEvent *e)
{
    const int c = m_listeningCtl;
    if (c < 0 || c >= CtlCount) {
        m_listeningCtl = -1;
        return true;
    }
    if (e->key() == Qt::Key_Escape) {
        m_listeningCtl = -1;
        emit status(QCoreApplication::translate("AudioPage", "Đã hủy gán phím."), false);
        return true;
    }
    if (e->key() == Qt::Key_Backspace || e->key() == Qt::Key_Delete) {
        m_ctlKeys[c].clear();
        m_listeningCtl = -1;
        saveAppSettings();
        refreshCtlUi();
        emit status(QCoreApplication::translate("AudioPage", "Đã bỏ phím của “%1”.").arg(ctlLabel(c)), false);
        return true;
    }
    const QString name = keyName(e);
    if (name.isEmpty()) {
        emit status(QCoreApplication::translate("AudioPage", "Phím này không gán được (phím Cách để dành cho phát/dừng)."), true);
        return true; // vẫn đang chờ
    }
    const QString owner = trackKeyOwner(name);
    if (!owner.isEmpty()) {
        emit status(QCoreApplication::translate("AudioPage", "Phím [%1] đang gán cho bài “%2”. Chọn phím khác (Esc = hủy).").arg(name, owner),
                    true);
        return true; // vẫn đang chờ
    }
    QString movedFrom;
    for (int d = 0; d < CtlCount; ++d)
        if (d != c && m_ctlKeys[d] == name) {
            m_ctlKeys[d].clear();
            movedFrom = ctlLabel(d);
        }
    m_ctlKeys[c] = name;
    m_listeningCtl = -1;
    saveAppSettings();
    refreshCtlUi();
    emit status(movedFrom.isEmpty()
                    ? QCoreApplication::translate("AudioPage", "Đã gán phím [%1] cho “%2”.").arg(name, ctlLabel(c))
                    : QCoreApplication::translate("AudioPage", "Đã gán phím [%1] cho “%2” (bỏ khỏi “%3”).").arg(name, ctlLabel(c), movedFrom),
                false);
    return true;
}

void AudioPage::toggleMcTalk()
{
    const bool on = !m_engine->isDucked();
    m_engine->setDuck(on, m_duckPct / 100.0, m_duckRampMs);
    refreshCtlUi();
    emit status(on ? QCoreApplication::translate("AudioPage", "MC nói: nhạc hạ còn %1%. Bấm lại để nhạc lên.").arg(m_duckPct)
                   : QCoreApplication::translate("AudioPage", "Nhạc lên lại."),
                false);
}

void AudioPage::cancelPending(bool restoreGain)
{
    const bool had = m_pending != Pending::None;
    m_pending = Pending::None;
    ++m_pendingGen; // hẹn giờ cũ (nếu có) tự bỏ
    m_pendingIndex = -1;
    m_pendingPlaylistId.clear();
    if (had && restoreGain)
        m_engine->rampUserGain(1.0, 400);
    refreshCtlUi();
}

void AudioPage::startFadeOut()
{
    if (m_pending == Pending::StopAfterFade) {
        cancelPending(true);
        emit status(QCoreApplication::translate("AudioPage", "Đã hủy Fade out, nhạc lên lại."), false);
        return;
    }
    if (m_live < 0) {
        refreshCtlUi();
        emit status(QCoreApplication::translate("AudioPage", "Chưa phát bài nào."), false);
        return;
    }
    if (!m_engine->isPlaying()) { // đang tạm dừng: không có tiếng để nhỏ dần
        stopPlayback();
        return;
    }
    if (m_pending != Pending::None)
        cancelPending(false);
    m_pending = Pending::StopAfterFade;
    const int gen = ++m_pendingGen;
    m_engine->rampUserGain(0.0, m_fadeOutMs);
    refreshCtlUi();
    emit status(QCoreApplication::translate("AudioPage", "Fade out %1 s… (bấm lại để hủy)").arg(QString::number(m_fadeOutMs / 1000.0, 'g', 3)),
                false);
    QTimer::singleShot(m_fadeOutMs + 50, this, [this, gen]() {
        if (gen != m_pendingGen || m_pending != Pending::StopAfterFade)
            return;
        stopPlayback();
        emit status(QCoreApplication::translate("AudioPage", "Đã Fade out và dừng."), false);
    });
}

void AudioPage::jumpToChorus()
{
    const QString noMark = QCoreApplication::translate("AudioPage",
        "Bài “%1” chưa đánh dấu điệp khúc. Chuột phải nút Điệp khúc > Đánh dấu tại vị trí đang phát, hoặc đặt trong ⚙ của bài.");
    if (m_live >= 0) {
        Playlist *pl = livePlaylist();
        if (!pl || m_live >= pl->tracks.size() || m_pending == Pending::Switch)
            return;
        const Track &t = pl->tracks[m_live];
        if (t.chorusMs < 0) {
            emit status(noMark.arg(t.name), true);
            return;
        }
        const qint64 at = t.chorusMs;
        if (!m_engine->isPlaying()) {
            seekAudio(at);
            return;
        }
        // nhỏ rất nhanh -> tua -> lên lại: không nghe tiếng "cục" khi nhảy
        cancelPending(false);
        m_pending = Pending::ChorusSeek;
        const int gen = ++m_pendingGen;
        m_engine->rampUserGain(0.0, 150);
        QTimer::singleShot(170, this, [this, gen, at]() {
            if (gen != m_pendingGen || m_pending != Pending::ChorusSeek)
                return;
            m_pending = Pending::None;
            ++m_pendingGen;
            seekAudio(at);
            m_engine->rampUserGain(1.0, 350);
        });
        emit status(QCoreApplication::translate("AudioPage", "Vào điệp khúc (%1).").arg(fmtT(at)), false);
        return;
    }
    // Chưa phát: phát bài đang chọn sẵn, bắt đầu từ điệp khúc.
    Playlist *pl = activePlaylist();
    if (!pl || m_armed < 0 || m_armed >= pl->tracks.size()) {
        emit status(QCoreApplication::translate("AudioPage", "Playlist đang trống — hãy thêm nhạc trước."), false);
        return;
    }
    const Track &t = pl->tracks[m_armed];
    if (t.chorusMs < 0) {
        emit status(noMark.arg(t.name), true);
        return;
    }
    const qint64 at = t.chorusMs;
    m_engine->setUserGain(0.0);
    playTrack(m_armed, pl, at);
    m_engine->rampUserGain(1.0, 350);
}

void AudioPage::markChorusHere()
{
    Playlist *pl = livePlaylist();
    if (!pl || m_live < 0 || m_live >= pl->tracks.size()) {
        emit status(QCoreApplication::translate("AudioPage", "Chưa phát bài nào."), false);
        return;
    }
    Track &t = pl->tracks[m_live];
    t.chorusMs = qMax<qint64>(0, m_engine->time());
    refreshAll();
    emit status(QCoreApplication::translate("AudioPage", "Đã đánh dấu điệp khúc ở %1 cho “%2”. Nhớ lưu dự án.").arg(fmtT(t.chorusMs), t.name),
                false);
}

void AudioPage::clearChorusLive()
{
    Playlist *pl = livePlaylist();
    if (!pl || m_live < 0 || m_live >= pl->tracks.size())
        return;
    pl->tracks[m_live].chorusMs = -1;
    refreshAll();
    emit status(QCoreApplication::translate("AudioPage", "Đã bỏ điểm điệp khúc của “%1”.").arg(pl->tracks[m_live].name), false);
}

void AudioPage::pickShuffleNext(Playlist *pl, int cur)
{
    m_shuffleNextId.clear();
    if (!m_shuffle || !pl || pl->tracks.isEmpty())
        return;
    const int n = int(pl->tracks.size());
    const QString curId = (cur >= 0 && cur < n) ? pl->tracks[cur].id : QString();
    QVector<int> cand;
    for (int k = 0; k < n; ++k)
        if (k != cur && !m_shufflePlayed.contains(pl->tracks[k].id))
            cand << k;
    if (cand.isEmpty()) {
        if (!m_loopList)
            return; // hết vòng trộn, không lặp -> hết bài thì dừng
        // Lặp cả list: vòng trộn mới (không lặp ngay bài vừa phát nếu còn bài khác)
        m_shufflePlayed.clear();
        if (!curId.isEmpty())
            m_shufflePlayed << curId;
        for (int k = 0; k < n; ++k)
            if (k != cur)
                cand << k;
        if (cand.isEmpty() && cur >= 0)
            cand << cur; // list chỉ có 1 bài
    }
    if (cand.isEmpty())
        return;
    m_shuffleNextId = pl->tracks[cand.at(int(QRandomGenerator::global()->bounded(cand.size())))].id;
}

int AudioPage::nextIndex(Playlist *pl, int cur)
{
    if (!pl || pl->tracks.isEmpty())
        return -1;
    const int n = int(pl->tracks.size());
    if (m_shuffle) {
        if (cur != m_live || pl->id != m_livePlaylistId) {
            // tính từ bài khác bài đang phát (đang chờ chuyển bài): chọn mới, chưa lưu
            const QString keep = m_shuffleNextId;
            pickShuffleNext(pl, cur);
            const QString id = m_shuffleNextId;
            m_shuffleNextId = keep;
            for (int k = 0; k < n; ++k)
                if (pl->tracks[k].id == id)
                    return k;
            return -1;
        }
        for (int k = 0; k < n; ++k)
            if (pl->tracks[k].id == m_shuffleNextId)
                return k;
        return -1;
    }
    if (cur + 1 < n)
        return cur + 1;
    return m_loopList ? 0 : -1;
}

void AudioPage::setLoopList(bool on)
{
    m_loopList = on;
    if (Playlist *pl = livePlaylist())
        pickShuffleNext(pl, m_live);
    if (m_live >= 0 && livePlaylist() && livePlaylist() == activePlaylist()) {
        const int n = nextIndex(livePlaylist(), m_live);
        if (n >= 0)
            m_armed = n;
    }
    refreshCtlUi();
    if (m_grid)
        refreshAll();
}

void AudioPage::setShuffle(bool on)
{
    m_shuffle = on;
    m_shufflePlayed.clear();
    m_shuffleNextId.clear();
    if (Playlist *pl = livePlaylist()) {
        if (m_live >= 0 && m_live < pl->tracks.size())
            m_shufflePlayed << pl->tracks[m_live].id;
        pickShuffleNext(pl, m_live);
        if (pl == activePlaylist()) {
            const int n = nextIndex(pl, m_live);
            m_armed = n >= 0 ? n : qMin(m_live + 1, int(pl->tracks.size()) - 1);
        }
    }
    refreshCtlUi();
    if (m_grid)
        refreshAll();
}

void AudioPage::switchTo(int i, Playlist *pl)
{
    if (!pl || i < 0 || i >= pl->tracks.size())
        return;
    if (m_pending == Pending::Switch) { // đang nhỏ dần bài cũ: chỉ đổi bài sẽ phát
        m_pendingIndex = i;
        m_pendingPlaylistId = pl->id;
        return;
    }
    const int xf = m_xfadeBox ? m_xfadeBox->currentData().toInt() : 0;
    if (xf <= 0 || m_live < 0 || !m_engine->isPlaying()) {
        playTrack(i, pl);
        return;
    }
    if (m_pending != Pending::None)
        cancelPending(false); // đang Fade out / nhảy điệp khúc: nhỏ tiếp từ mức đang nghe
    m_pending = Pending::Switch;
    m_pendingIndex = i;
    m_pendingPlaylistId = pl->id;
    const int gen = ++m_pendingGen;
    m_engine->rampUserGain(0.0, xf);
    QTimer::singleShot(xf + 30, this, [this, gen]() {
        if (gen == m_pendingGen && m_pending == Pending::Switch)
            runPendingSwitch();
    });
    emit status(QCoreApplication::translate("AudioPage", "Chuyển bài: đang nhỏ dần bài hiện tại…"), false);
}

void AudioPage::runPendingSwitch()
{
    const int i = m_pendingIndex;
    const QString plId = m_pendingPlaylistId;
    const int xf = m_xfadeBox ? m_xfadeBox->currentData().toInt() : 0;
    m_pending = Pending::None;
    ++m_pendingGen;
    m_pendingIndex = -1;
    m_pendingPlaylistId.clear();
    Playlist *pl = nullptr;
    for (Playlist &p : m_state->playlists)
        if (p.id == plId)
            pl = &p;
    if (!pl || i < 0 || i >= pl->tracks.size()) {
        m_engine->setUserGain(1.0);
        return;
    }
    m_engine->setUserGain(0.0);
    playTrack(i, pl);
    m_engine->rampUserGain(1.0, qBound(300, xf / 2, 3000)); // bài mới lên dần (nửa thời gian chuyển)
}
