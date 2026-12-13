#include "volume_slider.h"
#include "track_settings_dialog.h"

#include "media_engine.h"
#include "waveform_widget.h"
#include "app_icons.h"

#include "dialog_fit.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QButtonGroup>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QStringList>
#include <QTime>
#include <QVBoxLayout>

// "1:23" / "1:23.5" / "83" / "0:00:12" -> mili-giây. Ô rỗng -> -1 (không đặt).
static qint64 parseTime(const QString &s, bool *ok)
{
    const QString t = s.trimmed();
    if (t.isEmpty()) {
        if (ok)
            *ok = true;
        return -1;
    }
    const QStringList p = t.split(':');
    double sec = 0.0;
    bool good = true;
    if (p.size() == 1) {
        sec = p[0].toDouble(&good);
    } else if (p.size() == 2) {
        bool a = false, b = false;
        sec = p[0].toInt(&a) * 60 + p[1].toDouble(&b);
        good = a && b;
    } else if (p.size() == 3) {
        bool a = false, b = false, c = false;
        sec = p[0].toInt(&a) * 3600 + p[1].toInt(&b) * 60 + p[2].toDouble(&c);
        good = a && b && c;
    } else {
        good = false;
    }
    if (ok)
        *ok = good && sec >= 0.0;
    return good ? qint64(sec * 1000.0 + 0.5) : 0;
}

static QString endPlain(const QString &v)
{
    if (v == "loop")
        return QCoreApplication::translate("TrackSettings", "Lặp lại");
    if (v == "stop")
        return QCoreApplication::translate("TrackSettings", "Dừng");
    return QCoreApplication::translate("TrackSettings", "Bài kế tiếp");
}
static const char *endIconName(const QString &v)
{
    if (v == "loop")
        return "refresh-cw";
    if (v == "stop")
        return "square";
    return "skip-forward";
}

TrackSettingsDialog::TrackSettingsDialog(const Track &track, const QString &globalEnd,
                                        qint64 defFadeInMs, qint64 defFadeOutMs, QWidget *parent)
    : QDialog(parent), m_t(track), m_globalEnd(globalEnd.isEmpty() ? QStringLiteral("next") : globalEnd)
{
    // Bài chưa chỉnh riêng (-1) -> hiển thị giá trị mặc định đang hiệu lực, và
    // CHỐT luôn thành giá trị riêng (mở modal = đã đụng vào).
    if (m_t.fadeInMs < 0)
        m_t.fadeInMs = qMax<qint64>(0, defFadeInMs);
    if (m_t.fadeOutMs < 0)
        m_t.fadeOutMs = qMax<qint64>(0, defFadeOutMs);

    setWindowTitle(QCoreApplication::translate("TrackSettings", "Âm lượng & cắt đoạn — ") + track.name);
    setModal(true);
    QVBoxLayout *outer = nullptr;
    auto *root = dialogfit::makeScrollable(this, &outer);

    // ---- hướng dẫn nhanh (như app cũ) ----
    auto *help = new QLabel(
        QCoreApplication::translate("TrackSettings", "🎚  <b>Kéo tay nắm xanh = điểm VÀO</b>, <b>tay nắm cam = điểm RA</b> ngay trên sóng.  "
        "Bấm chỗ khác trên sóng để nghe thử tại đó — nhạc <b>không tự phát</b>, bấm <b>▶ Nghe</b> khi cần.  "
        "Có thể <b>gõ thẳng thời gian</b> (dạng <i>phút:giây</i>, ví dụ 1:05) vào ô Vào / Ra."));
    help->setWordWrap(true);
    help->setObjectName("dialogNote");
    root->addWidget(help);

    // ---- waveform tương tác ----
    m_wave = new WaveformWidget(this);
    m_wave->setMinimumHeight(140);
    m_wave->setInteractive(true);
    m_wave->load(m_t.filePath);
    // đặt độ dài + IN/OUT SAU load() vì load() gọi clearWave() làm m_lenMs về 0
    m_wave->setPlayhead(0, m_t.durationMs > 0 ? m_t.durationMs : 0);
    m_wave->setTrim(m_t.inPointMs, m_t.outPointMs);
    root->addWidget(m_wave);

    // ---- dòng tóm tắt trực quan ----
    m_summary = new QLabel(this);
    m_summary->setObjectName("dialogSummary");
    root->addWidget(m_summary);

    // ---- transport nghe thử: play/pause + scrub ----
    m_playBtn = new QPushButton(QCoreApplication::translate("TrackSettings", "Nghe"), this);
    m_playBtn->setObjectName("primaryBtn");
    setUiIcon(m_playBtn, "play");
    m_scrub = new QSlider(Qt::Horizontal, this);
    m_scrub->setRange(0, track.durationMs > 0 ? int(track.durationMs) : 0);
    m_timeLbl = new QLabel("0:00 / 0:00", this);
    auto *sr = new QHBoxLayout;
    sr->addWidget(m_playBtn);
    sr->addWidget(m_scrub, 1);
    sr->addWidget(m_timeLbl);
    root->addLayout(sr);

    // âm lượng riêng
    auto *vr = new QHBoxLayout;
    vr->addWidget(new QLabel(QCoreApplication::translate("TrackSettings", "🔊  Âm lượng riêng của bài"), this));
    m_vol = new VolumeSlider(this); // vạch đỏ + khựng ở 100%
    m_vol->setRange(0, 150);
    m_vol->setValue(m_t.volume);
    m_volLbl = new QLabel(this);
    vr->addWidget(m_vol, 1);
    vr->addWidget(m_volLbl);
    root->addLayout(vr);

    // in / out — gõ được thời gian
    auto *io = new QGroupBox(QCoreApplication::translate("TrackSettings", "✂  Điểm vào / ra  (gõ phút:giây hoặc bấm “Lấy tại đây”)"), this);
    auto *iog = new QGridLayout(io);
    m_inEdit = new QLineEdit(this);
    m_inEdit->setPlaceholderText("0:00");
    m_outEdit = new QLineEdit(this);
    m_outEdit->setPlaceholderText(QCoreApplication::translate("TrackSettings", "để trống = đến hết"));
    auto *setIn = new QPushButton(QCoreApplication::translate("TrackSettings", "Lấy tại đây"), this);
    auto *rstIn = new QPushButton(QCoreApplication::translate("TrackSettings", "Về 0:00"), this);
    auto *setOut = new QPushButton(QCoreApplication::translate("TrackSettings", "Lấy tại đây"), this);
    auto *rstOut = new QPushButton(QCoreApplication::translate("TrackSettings", "Đến hết"), this);
    iog->addWidget(new QLabel(QCoreApplication::translate("TrackSettings", "Vào:"), this), 0, 0);
    iog->addWidget(m_inEdit, 0, 1);
    iog->addWidget(setIn, 0, 2);
    iog->addWidget(rstIn, 0, 3);
    iog->addWidget(new QLabel(QCoreApplication::translate("TrackSettings", "Ra:"), this), 1, 0);
    iog->addWidget(m_outEdit, 1, 1);
    iog->addWidget(setOut, 1, 2);
    iog->addWidget(rstOut, 1, 3);
    // Điệp khúc: nút "Điệp khúc" ở trang chính nhảy thẳng tới đây khi đang phát.
    m_chorusEdit = new QLineEdit(this);
    m_chorusEdit->setPlaceholderText(QCoreApplication::translate("TrackSettings", "chưa đánh dấu"));
    auto *setChorus = new QPushButton(QCoreApplication::translate("TrackSettings", "Lấy tại đây"), this);
    auto *rstChorus = new QPushButton(QCoreApplication::translate("TrackSettings", "Bỏ"), this);
    iog->addWidget(new QLabel(QCoreApplication::translate("TrackSettings", "Điệp khúc:"), this), 2, 0);
    iog->addWidget(m_chorusEdit, 2, 1);
    iog->addWidget(setChorus, 2, 2);
    iog->addWidget(rstChorus, 2, 3);
    root->addWidget(io);

    // fade
    auto *fg = new QGroupBox("◗  Fade", this);
    auto *fgg = new QGridLayout(fg);
    m_fadeIn = new QSlider(Qt::Horizontal, this);
    m_fadeIn->setRange(0, 10000);
    m_fadeIn->setValue(int(m_t.fadeInMs));
    m_fadeOut = new QSlider(Qt::Horizontal, this);
    m_fadeOut->setRange(0, 10000);
    m_fadeOut->setValue(int(m_t.fadeOutMs));
    m_fadeInLbl = new QLabel(this);
    m_fadeOutLbl = new QLabel(this);
    fgg->addWidget(new QLabel("Fade in", this), 0, 0);
    fgg->addWidget(m_fadeIn, 0, 1);
    fgg->addWidget(m_fadeInLbl, 0, 2);
    fgg->addWidget(new QLabel("Fade out", this), 1, 0);
    fgg->addWidget(m_fadeOut, 1, 1);
    fgg->addWidget(m_fadeOutLbl, 1, 2);
    root->addWidget(fg);

    // end behavior — có icon; "Theo mặc định" hiện luôn nó đang trỏ tới đâu
    auto *eg = new QGroupBox(QCoreApplication::translate("TrackSettings", "Khi hết bài"), this);
    auto *egr = new QHBoxLayout(eg);
    m_endDef = new QPushButton(
        QCoreApplication::translate("TrackSettings", "Theo mặc định  (%1)").arg(endPlain(m_globalEnd)), this);
    setUiIcon(m_endDef, endIconName(m_globalEnd), 16);
    m_endNext = new QPushButton(QCoreApplication::translate("TrackSettings", "Bài kế tiếp"), this);
    m_endLoop = new QPushButton(QCoreApplication::translate("TrackSettings", "Lặp lại"), this);
    m_endStop = new QPushButton(QCoreApplication::translate("TrackSettings", "Dừng"), this);
    setUiIcon(m_endNext, "skip-forward", 16);
    setUiIcon(m_endLoop, "refresh-cw", 16);
    setUiIcon(m_endStop, "square", 16);
    auto *endGrp = new QButtonGroup(this);
    endGrp->setExclusive(true);
    for (QPushButton *b : {m_endDef, m_endNext, m_endLoop, m_endStop}) {
        b->setCheckable(true);
        endGrp->addButton(b);
        egr->addWidget(b);
    }
    root->addWidget(eg);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    bb->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("TrackSettings", "Xong"));
    bb->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("TrackSettings", "Hủy"));
    outer->addWidget(bb); // ngoài vùng cuộn -> nút luôn bấm được
    dialogfit::fitToScreen(this, 620, 660);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updateLabels();
    setEnd(m_t.endBehavior);

    m_prev = new MediaEngine(this);
    m_prev->setAudioOnly(true);
    connect(m_prev, &MediaEngine::positionChanged, this, [this](qint64 t, qint64 len) {
        if (len > 0 && m_scrub->maximum() != int(len))
            m_scrub->setRange(0, int(len));
        if (!m_scrubbing)
            m_scrub->setValue(int(t));
        m_wave->setPlayhead(t, len > 0 ? len : m_t.durationMs);
        m_timeLbl->setText(fmt(t) + " / " + fmt(len));
    });
    connect(m_prev, &MediaEngine::playingChanged, this, [this](bool p) {
        m_playBtn->setText(p ? QCoreApplication::translate("TrackSettings", "Tạm dừng") : QCoreApplication::translate("TrackSettings", "Nghe"));
        setUiIcon(m_playBtn, p ? "pause" : "play");
    });
    m_prev->setVolume(80);
    m_prev->open(m_t.filePath);
    // KHÔNG tự phát: chờ libVLC chạy 1 nhịp rồi tạm dừng ngay ở điểm VÀO.
    m_primeConn = connect(m_prev, &MediaEngine::playingChanged, this, [this](bool p) {
        if (!p || m_primed)
            return;
        m_primed = true;
        m_prev->seek(m_t.inPointMs > 0 ? m_t.inPointMs : 0);
        m_prev->pause();
        disconnect(m_primeConn);
    });

    connect(m_playBtn, &QPushButton::clicked, this, [this]() { m_prev->togglePause(); });

    // ---- waveform: kéo tay nắm + bấm để nghe thử ----
    connect(m_wave, &WaveformWidget::seekRequested, this, [this](qint64 ms) {
        m_prev->seek(ms);
        m_scrub->setValue(int(ms));
        m_timeLbl->setText(fmt(ms) + " / " + fmt(m_scrub->maximum()));
    });
    connect(m_wave, &WaveformWidget::inChanged, this, [this](qint64 ms) {
        m_t.inPointMs = ms;
        if (m_t.outPointMs >= 0 && m_t.outPointMs <= m_t.inPointMs)
            m_t.outPointMs = -1;
        updateLabels();
    });
    connect(m_wave, &WaveformWidget::outChanged, this, [this](qint64 ms) {
        m_t.outPointMs = ms > m_t.inPointMs ? ms : -1;
        updateLabels();
    });

    connect(m_scrub, &QSlider::sliderPressed, this, [this]() { m_scrubbing = true; });
    connect(m_scrub, &QSlider::sliderMoved, this, [this](int v) {
        m_wave->setPlayhead(v, m_scrub->maximum());
        m_timeLbl->setText(fmt(v) + " / " + fmt(m_scrub->maximum()));
    });
    connect(m_scrub, &QSlider::sliderReleased, this, [this]() {
        m_scrubbing = false;
        m_prev->seek(m_scrub->value());
    });
    connect(m_vol, &QSlider::valueChanged, this, [this](int v) {
        m_t.volume = v;
        updateLabels();
    });

    // ---- ô Vào / Ra: gõ thời gian ----
    connect(m_inEdit, &QLineEdit::editingFinished, this, [this]() {
        bool ok = false;
        const qint64 ms = parseTime(m_inEdit->text(), &ok);
        if (!ok) {
            updateLabels(); // gõ sai -> khôi phục
            return;
        }
        m_t.inPointMs = ms < 0 ? 0 : ms;
        if (m_t.outPointMs >= 0 && m_t.outPointMs <= m_t.inPointMs)
            m_t.outPointMs = -1;
        updateLabels();
    });
    connect(m_outEdit, &QLineEdit::editingFinished, this, [this]() {
        bool ok = false;
        const qint64 ms = parseTime(m_outEdit->text(), &ok);
        if (!ok) {
            updateLabels();
            return;
        }
        m_t.outPointMs = (ms > 0 && ms > m_t.inPointMs) ? ms : -1;
        updateLabels();
    });

    connect(setIn, &QPushButton::clicked, this, [this]() {
        m_t.inPointMs = m_scrub->value();
        if (m_t.outPointMs >= 0 && m_t.outPointMs <= m_t.inPointMs)
            m_t.outPointMs = -1;
        updateLabels();
    });
    connect(rstIn, &QPushButton::clicked, this, [this]() { m_t.inPointMs = 0; updateLabels(); });
    connect(setOut, &QPushButton::clicked, this, [this]() {
        const qint64 v = m_scrub->value();
        m_t.outPointMs = v > m_t.inPointMs ? v : -1;
        updateLabels();
    });
    connect(rstOut, &QPushButton::clicked, this, [this]() { m_t.outPointMs = -1; updateLabels(); });
    connect(m_chorusEdit, &QLineEdit::editingFinished, this, [this]() {
        if (m_chorusEdit->text().trimmed().isEmpty()) {
            m_t.chorusMs = -1;
            updateLabels();
            return;
        }
        bool ok = false;
        const qint64 ms = parseTime(m_chorusEdit->text(), &ok);
        if (ok)
            m_t.chorusMs = qMax<qint64>(0, ms);
        updateLabels(); // gõ sai -> khôi phục
    });
    connect(setChorus, &QPushButton::clicked, this, [this]() {
        m_t.chorusMs = m_scrub->value();
        updateLabels();
    });
    connect(rstChorus, &QPushButton::clicked, this, [this]() { m_t.chorusMs = -1; updateLabels(); });
    connect(m_fadeIn, &QSlider::valueChanged, this, [this](int v) { m_t.fadeInMs = v; updateLabels(); });
    connect(m_fadeOut, &QSlider::valueChanged, this, [this](int v) { m_t.fadeOutMs = v; updateLabels(); });
    connect(m_endDef, &QPushButton::clicked, this, [this]() { setEnd(""); });
    connect(m_endNext, &QPushButton::clicked, this, [this]() { setEnd("next"); });
    connect(m_endLoop, &QPushButton::clicked, this, [this]() { setEnd("loop"); });
    connect(m_endStop, &QPushButton::clicked, this, [this]() { setEnd("stop"); });
}

TrackSettingsDialog::~TrackSettingsDialog()
{
    if (m_prev)
        m_prev->stop();
}

void TrackSettingsDialog::setEnd(const QString &v)
{
    m_t.endBehavior = v;
    m_endDef->setChecked(v.isEmpty());
    m_endNext->setChecked(v == "next");
    m_endLoop->setChecked(v == "loop");
    m_endStop->setChecked(v == "stop");
}

void TrackSettingsDialog::updateLabels()
{
    m_volLbl->setText(QString::number(m_t.volume) + "%");
    if (!m_inEdit->hasFocus())
        m_inEdit->setText(fmt(m_t.inPointMs));
    if (!m_outEdit->hasFocus())
        m_outEdit->setText(m_t.outPointMs >= 0 ? fmt(m_t.outPointMs) : QString());
    if (m_chorusEdit && !m_chorusEdit->hasFocus())
        m_chorusEdit->setText(m_t.chorusMs >= 0 ? fmt(m_t.chorusMs) : QString());
    m_fadeInLbl->setText(QString::number(m_t.fadeInMs / 1000.0, 'g', 2) + "s");
    m_fadeOutLbl->setText(QString::number(m_t.fadeOutMs / 1000.0, 'g', 2) + "s");

    if (m_wave)
        m_wave->setTrim(m_t.inPointMs, m_t.outPointMs);

    if (m_summary) {
        const bool trimmed = m_t.inPointMs > 0 || m_t.outPointMs >= 0;
        QStringList parts;
        if (trimmed)
            parts << QCoreApplication::translate("TrackSettings", "<span style='color:#46d6ff'>✂ Cắt %1 → %2</span>")
                         .arg(fmt(m_t.inPointMs),
                              m_t.outPointMs >= 0 ? fmt(m_t.outPointMs) : QCoreApplication::translate("TrackSettings", "hết"));
        if (m_t.fadeInMs > 0 || m_t.fadeOutMs > 0)
            parts << QString("<span style='color:#ff8a3d'>◗ Fade %1s / %2s</span>")
                         .arg(QString::number(m_t.fadeInMs / 1000.0, 'g', 2),
                              QString::number(m_t.fadeOutMs / 1000.0, 'g', 2));
        if (m_t.volume != 100)
            parts << QString("<span style='color:#9fe8c2'>🔊 %1%</span>").arg(m_t.volume);
        if (m_t.chorusMs >= 0)
            parts << QString("<span style='color:#ffd36a'>♪ %1</span>").arg(fmt(m_t.chorusMs));

        const QString beh = m_t.endBehavior.isEmpty() ? m_globalEnd : m_t.endBehavior;
        parts << QCoreApplication::translate("TrackSettings", "<span style='color:#c9b6ff'>Hết bài: %1%2</span>")
                     .arg(m_t.endBehavior.isEmpty() ? QCoreApplication::translate("TrackSettings", "mặc định → ") : QString(),
                          endPlain(beh));

        m_summary->setText(parts.join("   ·   "));
    }
}

QString TrackSettingsDialog::fmt(qint64 ms) const
{
    if (ms <= 0)
        return QStringLiteral("0:00");
    const QTime t = QTime(0, 0).addMSecs(int(ms));
    return t.hour() > 0 ? t.toString("h:mm:ss") : t.toString("m:ss");
}
