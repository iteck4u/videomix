#include "cue_settings_dialog.h"

#include "media_engine.h"
#include "seek_bar.h"
#include "crop_canvas.h"
#include "theme.h"
#include "app_icons.h"

#include <QButtonGroup>
#include "dialog_fit.h"

#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTime>
#include <QVBoxLayout>

static QString endPlain(const QString &v)
{
    return v == "loop" ? QStringLiteral("Lặp") : (v == "stop" ? QStringLiteral("Dừng")
                                                             : QStringLiteral("Kế tiếp"));
}
static const char *endIconName(const QString &v)
{
    return v == "loop" ? "refresh-cw" : (v == "stop" ? "square" : "skip-forward");
}

CueSettingsDialog::CueSettingsDialog(libvlc_instance_t *sharedVlc, const Cue &cue,
                                    const QString &globalEnd, QWidget *parent)
    : QDialog(parent), m_cue(cue),
      m_globalEnd(globalEnd == "loop" || globalEnd == "stop" ? globalEnd : QStringLiteral("next"))
{
    setWindowTitle("Cắt đoạn & Crop / Scale — " + cue.name);
    setModal(true);

    const bool cap = m_cue.isCapture();

    QVBoxLayout *outer = nullptr;
    auto *root = dialogfit::makeScrollable(this, &outer);

    // --- Xem trước ---
    m_comp = new CropCanvas(this);
    m_comp->setMinimumHeight(360);
    root->addWidget(m_comp, 1);

    if (cap) {
        auto *note = new QLabel(
            "📷  Nguồn TRỰC TIẾP (card thu hình) — không có thời lượng, không cắt đoạn.\n"
            "Crop / Scale / fit vẫn dùng được và áp dụng khi phát ra sân khấu.", this);
        note->setObjectName("dialogNote");
        note->setWordWrap(true);
        root->addWidget(note);
    }

    m_playBtn = new QPushButton("Nghe", this); // mở modal KHÔNG tự phát (như bên Âm thanh)
    m_playBtn->setObjectName("primaryBtn");
    setUiIcon(m_playBtn, "play");
    m_scrub = new SeekBar; // CÙNG thanh tiến trình với Program Monitor / Xem trước
    if (cue.durationMs > 0)
        m_scrub->setPlayhead(0, cue.durationMs);
    m_timeLbl = new QLabel("0:00 / 0:00", this);
    auto *scrubRow = new QHBoxLayout;
    scrubRow->addWidget(m_playBtn);
    scrubRow->addWidget(m_scrub, 1);
    scrubRow->addWidget(m_timeLbl);
    root->addLayout(scrubRow);

    // --- Điểm vào / ra ---
    auto *ioBox = new QGroupBox("Điểm vào / ra (phát từ đâu đến đâu)", this);
    auto *ioGrid = new QGridLayout(ioBox);
    m_inLbl = new QLabel(this);
    m_outLbl = new QLabel(this);
    auto *setIn = new QPushButton("Lấy tại đây", this);
    auto *resetIn = new QPushButton("Về 0:00", this);
    auto *setOut = new QPushButton("Lấy tại đây", this);
    auto *resetOut = new QPushButton("Đến hết", this);
    ioGrid->addWidget(new QLabel("Điểm vào (In):", this), 0, 0);
    ioGrid->addWidget(m_inLbl, 0, 1);
    ioGrid->addWidget(setIn, 0, 2);
    ioGrid->addWidget(resetIn, 0, 3);
    ioGrid->addWidget(new QLabel("Điểm ra (Out):", this), 1, 0);
    ioGrid->addWidget(m_outLbl, 1, 1);
    ioGrid->addWidget(setOut, 1, 2);
    ioGrid->addWidget(resetOut, 1, 3);
    root->addWidget(ioBox);

    if (cap) {
        // Nguồn sống: không có thời lượng -> ẩn hẳn cắt đoạn + thanh tua.
        ioBox->hide();
        m_scrub->hide();
        m_timeLbl->hide();
        m_playBtn->hide();
    }

    // --- Khung hình ---
    auto *fitBox = new QGroupBox("Khung hình", this);
    auto *fitRow = new QHBoxLayout(fitBox);
    m_fitContain = new QPushButton("Vừa khung hình", this);
    m_fitCover = new QPushButton("Lấp đầy && crop", this);
    m_fitStretch = new QPushButton("Widescreen (giãn hình)", this);
    m_fitStretch->setToolTip("Kéo giãn lấp đầy toàn bộ khung, không crop mất mép,\n"
                            "nhưng có thể làm hình bị méo.");
    m_fitContain->setCheckable(true);
    m_fitCover->setCheckable(true);
    m_fitStretch->setCheckable(true);
    fitRow->addWidget(m_fitContain);
    fitRow->addWidget(m_fitCover);
    fitRow->addWidget(m_fitStretch);
    fitRow->addStretch();
    root->addWidget(fitBox);

    // --- Khi cue này hết (4 nút icon, có "Theo mặc định" như hướng Âm thanh) ---
    auto *endBox = new QGroupBox("Khi cue này hết", this);
    auto *endRow = new QHBoxLayout(endBox);
    m_endDef = new QPushButton(
        QString("Theo mặc định  (%1)").arg(endPlain(m_globalEnd)), this);
    setUiIcon(m_endDef, endIconName(m_globalEnd), 16);
    m_endNext = new QPushButton("Kế tiếp", this);
    m_endLoop = new QPushButton("Lặp", this);
    m_endStop = new QPushButton("Dừng", this);
    setUiIcon(m_endNext, "skip-forward", 16);
    setUiIcon(m_endLoop, "refresh-cw", 16);
    setUiIcon(m_endStop, "square", 16);
    auto *endGrp = new QButtonGroup(this);
    endGrp->setExclusive(true);
    for (QPushButton *b : {m_endDef, m_endNext, m_endLoop, m_endStop}) {
        b->setCheckable(true);
        endGrp->addButton(b);
        endRow->addWidget(b);
    }
    root->addWidget(endBox);
    if (cap)
        endBox->hide(); // nguồn sống chạy liên tục -> không có "khi hết"
    connect(m_endDef, &QPushButton::clicked, this, [this]() { setEnd(QString()); });
    connect(m_endNext, &QPushButton::clicked, this, [this]() { setEnd("next"); });
    connect(m_endLoop, &QPushButton::clicked, this, [this]() { setEnd("loop"); });
    connect(m_endStop, &QPushButton::clicked, this, [this]() { setEnd("stop"); });
    setEnd(m_cue.endBehavior);

    // --- Crop / Scale ---
    auto *cropBox = new QGroupBox("Crop / Scale thủ công", this);
    auto *cropGrid = new QGridLayout(cropBox);
    m_zoom = new QSlider(Qt::Horizontal, this);
    m_zoom->setRange(100, 300);
    m_scaleX = new QSlider(Qt::Horizontal, this);
    m_scaleX->setRange(50, 200); // 50%..200%, bước 1%
    m_scaleY = new QSlider(Qt::Horizontal, this);
    m_scaleY->setRange(50, 200);
    m_panX = new QSlider(Qt::Horizontal, this);
    m_panX->setRange(-50, 50);
    m_panY = new QSlider(Qt::Horizontal, this);
    m_panY->setRange(-50, 50);
    m_zoomLbl = new QLabel(this);
    m_scaleXLbl = new QLabel(this);
    m_scaleYLbl = new QLabel(this);
    m_panXLbl = new QLabel(this);
    m_panYLbl = new QLabel(this);
    cropGrid->addWidget(new QLabel("Zoom", this), 0, 0);
    cropGrid->addWidget(m_zoom, 0, 1);
    cropGrid->addWidget(m_zoomLbl, 0, 2);
    cropGrid->addWidget(new QLabel("Scale ngang", this), 1, 0);
    cropGrid->addWidget(m_scaleX, 1, 1);
    cropGrid->addWidget(m_scaleXLbl, 1, 2);
    cropGrid->addWidget(new QLabel("Scale dọc", this), 2, 0);
    cropGrid->addWidget(m_scaleY, 2, 1);
    cropGrid->addWidget(m_scaleYLbl, 2, 2);
    cropGrid->addWidget(new QLabel("Dịch ngang", this), 3, 0);
    cropGrid->addWidget(m_panX, 3, 1);
    cropGrid->addWidget(m_panXLbl, 3, 2);
    cropGrid->addWidget(new QLabel("Dịch dọc", this), 4, 0);
    cropGrid->addWidget(m_panY, 4, 1);
    cropGrid->addWidget(m_panYLbl, 4, 2);
    root->addWidget(cropBox);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    bb->button(QDialogButtonBox::Ok)->setText("Xong");
    bb->button(QDialogButtonBox::Cancel)->setText("Hủy");
    outer->addWidget(bb); // ngoài vùng cuộn -> nút luôn bấm được
    dialogfit::fitToScreen(this, 760, 760);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // --- Giá trị ban đầu ---
    m_zoom->setValue(int(m_cue.zoom * 100));
    m_scaleX->setValue(int(m_cue.scaleX * 100 + 0.5));
    m_scaleY->setValue(int(m_cue.scaleY * 100 + 0.5));
    m_panX->setValue(m_cue.panX);
    m_panY->setValue(m_cue.panY);
    m_fitContain->setChecked(m_cue.fitMode != QLatin1String("cover")
                             && m_cue.fitMode != QLatin1String("stretch"));
    m_fitCover->setChecked(m_cue.fitMode == QLatin1String("cover"));
    m_fitStretch->setChecked(m_cue.fitMode == QLatin1String("stretch"));
    updateLabels();

    // --- Engine xem trước ---
    // Nguồn capture là exclusive (thường chỉ 1 tiến trình mở được) — KHÔNG mở
    // thiết bị ở đây để khỏi tranh chấp với sân khấu; chỉ chỉnh crop/scale.
    if (!cap) {
        m_prev = new MediaEngine(this, sharedVlc);
        connect(m_prev, &MediaEngine::positionChanged, this, [this](qint64 t, qint64 len) {
            if (!m_scrubbing)
                m_scrub->setPlayhead(t, len);
            m_timeLbl->setText(fmt(t) + " / " + fmt(len));
        });
        connect(m_prev, &MediaEngine::playingChanged, this, [this](bool p) {
            m_playBtn->setText(p ? "Tạm dừng" : "Nghe");
            setUiIcon(m_playBtn, p ? "pause" : "play");
        });
        m_comp->setSource(m_prev);
        m_prev->setVolume(0);
        m_prev->open(m_cue.filePath, m_cue.inPointMs > 0 ? m_cue.inPointMs : -1);
        // KHÔNG tự phát: mở xong -> nhảy đúng điểm VÀO -> tạm dừng ngay, chỉ hiện 1
        // khung hình TĨNH (giống modal ⚙ bên hướng Âm thanh). Người dùng bấm ▶ mới chạy.
        m_primeConn = connect(m_prev, &MediaEngine::playingChanged, this, [this](bool p) {
            if (!p || m_primed)
                return;
            m_primed = true;
            m_prev->seek(m_cue.inPointMs > 0 ? m_cue.inPointMs : 0);
            m_prev->pause();
            disconnect(m_primeConn);
        });
        connect(m_playBtn, &QPushButton::clicked, this, [this]() { m_prev->togglePause(); });
    }
    if (cap)
        m_comp->setPlaceholderText("Nguồn trực tiếp — chưa có hình xem trước.\n"
                                   "Khung xám là vị trí hình 16:9 trên màn chiếu.");
    applyGeometryToPreview();

    // --- Canvas: kéo / lăn / nhấp đúp chỉ chỉnh các thanh trượt bên dưới ---
    connect(m_comp, &CropCanvas::panDragged, this, [this](double dx, double dy) {
        if (qRound(m_dragPanX) != m_panX->value())
            m_dragPanX = m_panX->value();
        if (qRound(m_dragPanY) != m_panY->value())
            m_dragPanY = m_panY->value();
        m_dragPanX = qBound(double(m_panX->minimum()), m_dragPanX + dx, double(m_panX->maximum()));
        m_dragPanY = qBound(double(m_panY->minimum()), m_dragPanY + dy, double(m_panY->maximum()));
        m_panX->setValue(qRound(m_dragPanX));
        m_panY->setValue(qRound(m_dragPanY));
    });
    connect(m_comp, &CropCanvas::zoomStepped, this, [this](int steps) {
        m_zoom->setValue(m_zoom->value() + steps * 5);
    });
    connect(m_comp, &CropCanvas::resetRequested, this, [this]() {
        m_panX->setValue(0);
        m_panY->setValue(0);
    });

    // --- Kết nối thanh tua (kéo/bấm = tua tới đó ngay để thấy đúng khung hình) ---
    connect(m_scrub, &SeekBar::seekPressed, this, [this]() { m_scrubbing = true; });
    connect(m_scrub, &SeekBar::seekReleased, this, [this]() { m_scrubbing = false; });
    connect(m_scrub, &SeekBar::seekRequested, this, [this](qint64 ms) {
        if (m_prev)
            m_prev->seek(ms);
        m_timeLbl->setText(fmt(ms) + " / " + fmt(m_scrub->lengthMs()));
    });
    connect(setIn, &QPushButton::clicked, this, [this]() {
        m_cue.inPointMs = m_scrub->timeMs();
        if (m_cue.outPointMs >= 0 && m_cue.outPointMs <= m_cue.inPointMs)
            m_cue.outPointMs = -1;
        updateLabels();
    });
    connect(resetIn, &QPushButton::clicked, this, [this]() { m_cue.inPointMs = 0; updateLabels(); });
    connect(setOut, &QPushButton::clicked, this, [this]() {
        const qint64 v = m_scrub->timeMs();
        m_cue.outPointMs = v > m_cue.inPointMs ? v : -1;
        updateLabels();
    });
    connect(resetOut, &QPushButton::clicked, this, [this]() { m_cue.outPointMs = -1; updateLabels(); });

    connect(m_fitContain, &QPushButton::clicked, this, [this]() {
        m_cue.fitMode = "contain";
        m_fitContain->setChecked(true);
        m_fitCover->setChecked(false);
        m_fitStretch->setChecked(false);
        applyGeometryToPreview();
    });
    connect(m_fitCover, &QPushButton::clicked, this, [this]() {
        m_cue.fitMode = "cover";
        m_fitCover->setChecked(true);
        m_fitContain->setChecked(false);
        m_fitStretch->setChecked(false);
        applyGeometryToPreview();
    });
    connect(m_fitStretch, &QPushButton::clicked, this, [this]() {
        m_cue.fitMode = "stretch";
        m_fitStretch->setChecked(true);
        m_fitContain->setChecked(false);
        m_fitCover->setChecked(false);
        applyGeometryToPreview();
    });
    connect(m_zoom, &QSlider::valueChanged, this, [this](int v) {
        m_cue.zoom = v / 100.0;
        updateLabels();
        applyGeometryToPreview();
    });
    connect(m_scaleX, &QSlider::valueChanged, this, [this](int v) {
        m_cue.scaleX = v / 100.0;
        updateLabels();
        applyGeometryToPreview();
    });
    connect(m_scaleY, &QSlider::valueChanged, this, [this](int v) {
        m_cue.scaleY = v / 100.0;
        updateLabels();
        applyGeometryToPreview();
    });
    connect(m_panX, &QSlider::valueChanged, this, [this](int v) {
        m_cue.panX = v;
        updateLabels();
        applyGeometryToPreview();
    });
    connect(m_panY, &QSlider::valueChanged, this, [this](int v) {
        m_cue.panY = v;
        updateLabels();
        applyGeometryToPreview();
    });
}

CueSettingsDialog::~CueSettingsDialog()
{
    if (m_prev)
        m_prev->stop();
}

bool CueSettingsDialog::dbgPlaying() const { return m_prev && m_prev->isPlaying(); }

void CueSettingsDialog::applyGeometryToPreview()
{
    if (m_comp)
        m_comp->setGeometryCue(m_cue);
}

void CueSettingsDialog::setOutputSize(const QSize &s)
{
    if (m_comp)
        m_comp->setOutputSize(s);
}

void CueSettingsDialog::setEnd(const QString &v)
{
    m_cue.endBehavior = v;
    m_cue.loop = (v == QLatin1String("loop")); // giữ field cũ đồng bộ
    if (m_endDef)
        m_endDef->setChecked(v.isEmpty());
    if (m_endNext)
        m_endNext->setChecked(v == "next");
    if (m_endLoop)
        m_endLoop->setChecked(v == "loop");
    if (m_endStop)
        m_endStop->setChecked(v == "stop");
}

void CueSettingsDialog::updateLabels()
{
    m_inLbl->setText(fmt(m_cue.inPointMs));
    m_outLbl->setText(m_cue.outPointMs >= 0 ? fmt(m_cue.outPointMs) : QStringLiteral("Đến hết"));
    m_zoomLbl->setText(QString::number(m_zoom->value()) + "%");
    m_scaleXLbl->setText(QString::number(m_scaleX->value()) + "%");
    m_scaleYLbl->setText(QString::number(m_scaleY->value()) + "%");
    m_panXLbl->setText(QString::number(m_panX->value()) + "%");
    m_panYLbl->setText(QString::number(m_panY->value()) + "%");
}

QString CueSettingsDialog::fmt(qint64 ms) const
{
    if (ms <= 0)
        return QStringLiteral("0:00");
    const QTime t = QTime(0, 0).addMSecs(int(ms));
    return t.hour() > 0 ? t.toString("h:mm:ss") : t.toString("m:ss");
}
