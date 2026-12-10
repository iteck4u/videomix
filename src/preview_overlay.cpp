#include "preview_overlay.h"

#include "audio_meter.h"
#include "seek_bar.h"
#include "media_engine.h"
#include "stage_compositor.h"
#include "app_icons.h"
#include "elide_label.h"
#include "theme.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSizePolicy>
#include <QTime>
#include <QVBoxLayout>

namespace {
constexpr int kBorder = 8;   // bề dày viền để rê chuột resize (khớp contentsMargins bên dưới)
constexpr int kMinW = 260;
constexpr int kMinH = 180;
} // namespace

PreviewOverlay::PreviewOverlay(libvlc_instance_t *sharedVlc, QWidget *parent) : QWidget(parent)
{
    setObjectName("previewOverlay");
    // Viền CAM (GO) — khác hẳn "live" đỏ của Program Monitor. Màu: style.qss #previewOverlay.
    setAttribute(Qt::WA_StyledBackground, true);
    setMouseTracking(true); // để mouseMoveEvent chạy cả khi KHÔNG bấm chuột (đổi con trỏ khi rê tới mép)

    auto *root = new QVBoxLayout(this);
    // Margin = kBorder: chừa 1 viền THẬT SỰ thuộc về PreviewOverlay (không bị con
    // nào che) để rê chuột resize — nếu để margin nhỏ hơn kBorder thì vùng rê sẽ bị
    // widget con (bar/stage/transport) nuốt mất, không bao giờ tới được mousePressEvent.
    root->setContentsMargins(kBorder, kBorder, kBorder, kBorder);
    root->setSpacing(0);

    // ---- thanh tiêu đề: nhãn XEM TRƯỚC + tên cue + nút ✕ (đóng) — kéo ở đây ----
    auto *bar = new QWidget;
    m_bar = bar;
    bar->setObjectName("prevBar");
    bar->setFixedHeight(theme::kPrimaryH); // đủ chỗ cho nút ✕ 32px
    bar->setAttribute(Qt::WA_StyledBackground, true);
    bar->setCursor(Qt::SizeAllCursor);
    auto *bh = new QHBoxLayout(bar);
    bh->setContentsMargins(theme::kSp12, 0, theme::kSp4, 0);
    bh->setSpacing(theme::kSp8);
    auto *tag = new QLabel(QStringLiteral("● XEM TRƯỚC"));
    tag->setObjectName("previewTag");
    m_title = new ElideLabel; // tên file dài -> "…" thay vì bị cắt cụt
    m_title->setObjectName("previewTitle");
    // Ignored -> tên file dài không đẩy nút ✕ ra ngoài mép
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *closeBtn = new QPushButton;
    closeBtn->setObjectName("prevCloseBtn");
    closeBtn->setFixedSize(theme::kControlH, theme::kControlH);
    setUiIcon(closeBtn, "x", 16);
    closeBtn->setAccessibleName(QStringLiteral("Đóng khung xem trước"));
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setToolTip(QStringLiteral("Đóng khung xem trước (Esc)"));
    bh->addWidget(tag, 0);
    bh->addWidget(m_title, 1);
    bh->addWidget(closeBtn, 0);
    root->addWidget(bar);

    // ---- vùng hình (compositor) + thông báo capture ----
    auto *stageWrap = new QWidget;
    auto *sw = new QVBoxLayout(stageWrap);
    sw->setContentsMargins(0, 0, 0, 0);
    m_comp = new StageCompositor(stageWrap);
    m_comp->setMinimumHeight(120);
    sw->addWidget(m_comp);
    m_noPrev = new QLabel(QStringLiteral("Không xem trước được nguồn trực tiếp"), stageWrap);
    m_noPrev->setAlignment(Qt::AlignCenter);
    m_noPrev->setObjectName("previewNoSrc");
    m_noPrev->hide();
    sw->addWidget(m_noPrev, 1);
    root->addWidget(stageWrap, 1);

    // ---- transport riêng ----
    auto *tp = new QWidget;
    tp->setObjectName("previewTransport");
    tp->setAttribute(Qt::WA_StyledBackground, true);
    auto *tpv = new QVBoxLayout(tp);
    tpv->setContentsMargins(theme::kSp8, theme::kSp8, theme::kSp8, theme::kSp8);
    tpv->setSpacing(theme::kSp8);

    auto *tcRow = new QHBoxLayout;
    m_tcCur = new QLabel("0:00");
    m_tcTotal = new QLabel("0:00");
    m_tcRemain = new QLabel("-0:00");
    for (QLabel *l : {m_tcCur, m_tcTotal, m_tcRemain}) {
        l->setObjectName("mono");
    }
    m_tcTotal->setAlignment(Qt::AlignCenter);
    m_tcRemain->setAlignment(Qt::AlignRight);
    tcRow->addWidget(m_tcCur);
    tcRow->addWidget(m_tcTotal, 1);
    tcRow->addWidget(m_tcRemain);
    tpv->addLayout(tcRow);

    m_seek = new SeekBar; // cùng style thanh tiến trình với hướng Âm thanh
    tpv->addWidget(m_seek);

    auto *btnRow = new QHBoxLayout;
    auto *restartBtn = new QPushButton(QStringLiteral("Restart"));
    setUiIcon(restartBtn, "skip-back", 16);
    m_playBtn = new QPushButton;
    setUiIcon(m_playBtn, "pause", 16);
    // The mute icon describes the action the button will perform.
    m_muteBtn = new QPushButton;
    setUiIcon(m_muteBtn, "volume-2", 16);
    m_muteBtn->setCheckable(true);
    m_muteBtn->setToolTip(QStringLiteral("Bật tiếng nghe thử"));
    for (QPushButton *b : {restartBtn, m_playBtn, m_muteBtn})
        b->setObjectName("ghostBtn");
    m_playBtn->setFixedWidth(theme::kPrimaryH);
    m_muteBtn->setFixedWidth(theme::kPrimaryH);
    m_playBtn->setAccessibleName(QStringLiteral("Phát / tạm dừng xem trước"));
    m_muteBtn->setAccessibleName(QStringLiteral("Bật / tắt tiếng xem trước"));
    btnRow->setSpacing(theme::kSp8);
    btnRow->addWidget(restartBtn);
    btnRow->addWidget(m_playBtn);
    btnRow->addWidget(m_muteBtn);
    btnRow->addStretch();
    m_meter = new AudioMeter;
    btnRow->addWidget(m_meter);
    tpv->addLayout(btnRow);

    root->addWidget(tp);

    // ---- engine RIÊNG ----
    m_eng = new MediaEngine(this, sharedVlc);
    m_comp->setSources(m_eng, nullptr);

    connect(m_eng, &MediaEngine::positionChanged, this, [this](qint64 t, qint64 len) {
        if (!m_scrubbing)
            m_seek->setPlayhead(t, len);
        updateTimecodes(t, len);
    });
    connect(m_eng, &MediaEngine::playingChanged, this, [this](bool p) {
        m_playing = p;
        setUiIcon(m_playBtn, p ? "pause" : "play", 16);
    });
    connect(m_eng, &MediaEngine::audioLevel, this, [this](float v) { m_meter->setLevel(v); });
    connect(m_eng, &MediaEngine::endReached, this, [this]() {
        m_eng->seek(m_inMs); // xem trước: quay lại đầu đoạn, không tự chuyển cue
    });
    connect(m_eng, &MediaEngine::errorOccurred, this, [this](const QString &) {
        m_noPrev->setText(QStringLiteral("Không xem trước được (lỗi mở nguồn)"));
        m_comp->hide();
        m_noPrev->show();
    });

    connect(closeBtn, &QPushButton::clicked, this, &PreviewOverlay::closeOverlay);
    connect(restartBtn, &QPushButton::clicked, this, [this]() { m_eng->seek(m_inMs); });
    connect(m_playBtn, &QPushButton::clicked, this, [this]() { m_eng->togglePause(); });
    connect(m_muteBtn, &QPushButton::toggled, this, [this](bool muted) {
        // checked = đang câm. Chỉ chỉnh volume trên player đang chạy — không mở lại.
        m_eng->setPreviewAudible(!muted);
        setUiIcon(m_muteBtn, muted ? "volume-2" : "volume-x", 16);
        m_muteBtn->setToolTip(muted ? QStringLiteral("Bật tiếng nghe thử")
                                    : QStringLiteral("Tắt tiếng"));
    });
    m_muteBtn->setChecked(true); // Start muted; the icon offers to unmute.

    // Giữ hành vi cũ: kéo -> chỉ đổi nhãn giờ; tua thật khi THẢ tay (hoặc click).
    connect(m_seek, &SeekBar::seekPressed, this, [this]() { m_scrubbing = true; });
    connect(m_seek, &SeekBar::seekRequested, this,
            [this](qint64 ms) { updateTimecodes(ms, m_seek->lengthMs()); });
    connect(m_seek, &SeekBar::seekReleased, this, [this]() {
        m_scrubbing = false;
        m_eng->seek(m_seek->timeMs());
    });

    hide();
}

QString PreviewOverlay::tc(qint64 ms) const
{
    if (ms < 0)
        ms = 0;
    const QTime t = QTime(0, 0).addMSecs(int(ms));
    return t.hour() > 0 ? t.toString("h:mm:ss") : t.toString("m:ss");
}

void PreviewOverlay::updateTimecodes(qint64 t, qint64 len)
{
    m_tcCur->setText(tc(t));
    m_tcTotal->setText(tc(len));
    m_tcRemain->setText("-" + tc(len > 0 ? len - t : 0));
}

void PreviewOverlay::showCue(const Cue &cue)
{
    m_cue = cue;
    m_title->setText(cue.name);
    m_inMs = cue.inPointMs > 0 ? cue.inPointMs : 0;

    // Reset trạng thái nghe: mỗi lần đổi cue lại về câm mặc định.
    m_muteBtn->setChecked(true);
    m_eng->setPreviewAudible(false);
    m_meter->setLevel(0.0f);

    m_seek->setPlayhead(0, 0);
    if (cue.isCapture()) {
        m_eng->stop();
        m_comp->hide();
        m_noPrev->setText(QStringLiteral("Không xem trước được nguồn trực tiếp"));
        m_noPrev->show();
        m_seek->setEnabled(false);
        m_playBtn->setEnabled(false);
        m_muteBtn->setEnabled(false);
        updateTimecodes(0, 0);
    } else {
        m_noPrev->hide();
        m_comp->show();
        m_seek->setEnabled(true);
        m_playBtn->setEnabled(true);
        m_muteBtn->setEnabled(true);
        m_comp->setGeometryOut(cue);
        m_eng->openPreview(cue.filePath, m_inMs);
    }
    applyInitialGeometryOnce(); // chỉ đặt mặc định ở LẦN ĐẦU; sau đó giữ nguyên chỗ người dùng để
    show();
    raise();
}

void PreviewOverlay::dbgToggleMute() { m_muteBtn->toggle(); }
bool PreviewOverlay::dbgErrorShown() const { return m_noPrev->isVisible(); }
bool PreviewOverlay::dbgVideoShown() const { return m_comp->isVisible(); }

void PreviewOverlay::closeOverlay()
{
    m_eng->stop();
    m_meter->setLevel(0.0f);
    hide();
    emit closed();
}

// Mặc định hợp lý ở lần mở ĐẦU TIÊN trong phiên làm việc (góc trên-phải trang
// Video, ~40% bề rộng cha). Các lần mở sau KHÔNG đụng vào geometry nữa — widget
// sống suốt vòng đời app nên hide()/show() tự giữ nguyên vị trí/kích thước cuối
// người dùng để lại (đúng yêu cầu "nhớ trong phiên", không cần lưu ra project).
void PreviewOverlay::applyInitialGeometryOnce()
{
    if (m_everShown)
        return;
    m_everShown = true;
    const QSize ps = parentWidget() ? parentWidget()->size() : QSize(1200, 800);
    const int w = qBound(360, ps.width() * 2 / 5, 720);
    const int h = qBound(kMinH, w * 11 / 16 + 90, qMax(kMinH, ps.height() - 40));
    move(qMax(20, ps.width() - w - 20), 20);
    resize(w, h);
}

PreviewOverlay::DragMode PreviewOverlay::hitTest(const QPoint &p) const
{
    const int w = width(), h = height();
    const bool onL = p.x() <= kBorder;
    const bool onR = p.x() >= w - kBorder;
    const bool onT = p.y() <= kBorder;
    const bool onB = p.y() >= h - kBorder;
    if (onT && onL) return DragMode::ResizeTL;
    if (onT && onR) return DragMode::ResizeTR;
    if (onB && onL) return DragMode::ResizeBL;
    if (onB && onR) return DragMode::ResizeBR;
    if (onL) return DragMode::ResizeL;
    if (onR) return DragMode::ResizeR;
    if (onT) return DragMode::ResizeT;
    if (onB) return DragMode::ResizeB;
    // Click rơi tới đây nghĩa là KHÔNG trúng widget con nào (nút/seek đã tự nuốt
    // click của nó) — nếu nằm trong thanh tiêu đề thì đó là kéo cửa sổ.
    if (m_bar && m_bar->geometry().contains(p))
        return DragMode::Move;
    return DragMode::None;
}

void PreviewOverlay::updateCursorFor(const QPoint &p)
{
    switch (hitTest(p)) {
    case DragMode::ResizeL:
    case DragMode::ResizeR:
        setCursor(Qt::SizeHorCursor);
        break;
    case DragMode::ResizeT:
    case DragMode::ResizeB:
        setCursor(Qt::SizeVerCursor);
        break;
    case DragMode::ResizeTL:
    case DragMode::ResizeBR:
        setCursor(Qt::SizeFDiagCursor);
        break;
    case DragMode::ResizeTR:
    case DragMode::ResizeBL:
        setCursor(Qt::SizeBDiagCursor);
        break;
    case DragMode::Move:
        setCursor(Qt::SizeAllCursor);
        break;
    default:
        unsetCursor();
        break;
    }
}

void PreviewOverlay::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(e);
        return;
    }
    m_dragMode = hitTest(e->pos());
    if (m_dragMode == DragMode::None) {
        QWidget::mousePressEvent(e);
        return;
    }
    m_dragStartMouse = e->globalPosition().toPoint();
    m_dragStartGeom = geometry();
    e->accept();
}

void PreviewOverlay::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragMode == DragMode::None) {
        updateCursorFor(e->pos()); // đổi con trỏ khi rê tới mép/góc, kể cả chưa bấm
        QWidget::mouseMoveEvent(e);
        return;
    }
    const QPoint delta = e->globalPosition().toPoint() - m_dragStartMouse;
    QRect g = m_dragStartGeom;
    switch (m_dragMode) {
    case DragMode::Move:
        g.translate(delta);
        break;
    case DragMode::ResizeL:
        g.setLeft(g.left() + delta.x());
        break;
    case DragMode::ResizeR:
        g.setRight(g.right() + delta.x());
        break;
    case DragMode::ResizeT:
        g.setTop(g.top() + delta.y());
        break;
    case DragMode::ResizeB:
        g.setBottom(g.bottom() + delta.y());
        break;
    case DragMode::ResizeTL:
        g.setTopLeft(g.topLeft() + delta);
        break;
    case DragMode::ResizeTR:
        g.setTopRight(g.topRight() + delta);
        break;
    case DragMode::ResizeBL:
        g.setBottomLeft(g.bottomLeft() + delta);
        break;
    case DragMode::ResizeBR:
        g.setBottomRight(g.bottomRight() + delta);
        break;
    default:
        break;
    }
    // Chặn kích thước tối thiểu — kéo quá tay không được để khung "lật"/biến mất.
    if (g.width() < kMinW) {
        const bool fromLeft = (m_dragMode == DragMode::ResizeL || m_dragMode == DragMode::ResizeTL
                               || m_dragMode == DragMode::ResizeBL);
        if (fromLeft)
            g.setLeft(g.right() - kMinW);
        else
            g.setWidth(kMinW);
    }
    if (g.height() < kMinH) {
        const bool fromTop = (m_dragMode == DragMode::ResizeT || m_dragMode == DragMode::ResizeTL
                              || m_dragMode == DragMode::ResizeTR);
        if (fromTop)
            g.setTop(g.bottom() - kMinH);
        else
            g.setHeight(kMinH);
    }
    // Neo an toàn — luôn chừa lại ít nhất 1 góc/thanh tiêu đề trong vùng cha để
    // còn kéo lại được, không để kéo mất hẳn ra ngoài (cha clip widget con).
    if (const QWidget *pw = parentWidget()) {
        const int pw_ = pw->width(), ph_ = pw->height();
        const int minVisible = 60;
        if (g.x() > pw_ - minVisible)
            g.moveLeft(pw_ - minVisible);
        if (g.y() > ph_ - minVisible)
            g.moveTop(ph_ - minVisible);
        if (g.x() + g.width() < minVisible)
            g.moveLeft(minVisible - g.width());
        if (g.y() < 0 && m_dragMode == DragMode::Move)
            g.moveTop(0);
    }
    setGeometry(g);
    e->accept();
}

void PreviewOverlay::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_dragMode != DragMode::None) {
        m_dragMode = DragMode::None;
        e->accept();
        return;
    }
    QWidget::mouseReleaseEvent(e);
}
