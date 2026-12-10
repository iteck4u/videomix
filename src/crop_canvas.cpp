#include "crop_canvas.h"

#include "media_engine.h"
#include "theme.h"

#include <QFontDatabase>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

// Cùng phép tính với sân khấu (stage_compositor.cpp) — KHÔNG sao chép công thức,
// để canvas luôn khớp đúng hình chiếu thật.
QRectF targetRect(const QSize &frame, const QRect &box, const Cue &geo);

namespace {
constexpr double kScreenFill = 0.76; // màn chiếu chiếm 72% canvas -> chừa lề thấy phần tràn
constexpr int kInfoH = 22;           // dòng chữ trên / dưới khung

QFont monoFont(int px)
{
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    f.setFamilies({"Consolas", "Cascadia Mono", "Menlo", f.family()});
    f.setPixelSize(px);
    return f;
}
} // namespace

CropCanvas::CropCanvas(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMinimumHeight(280);
    setCursor(Qt::OpenHandCursor);
    setToolTip("Kéo để dịch hình · Lăn chuột để zoom · Nhấp đúp để về giữa");
}

void CropCanvas::setSource(MediaEngine *e)
{
    m_src = e;
    if (e)
        connect(e, &MediaEngine::frameReady, this, qOverload<>(&QWidget::update),
                Qt::UniqueConnection);
    update();
}

void CropCanvas::setOutputSize(const QSize &s)
{
    if (!s.isEmpty())
        m_out = s;
    update();
}

QRectF CropCanvas::screenRect() const
{
    const QRectF area = QRectF(rect()).adjusted(theme::kSp8, kInfoH + theme::kSp4,
                                                -theme::kSp8, -(kInfoH + theme::kSp4));
    if (area.width() <= 0 || area.height() <= 0)
        return {};
    const double ar = double(m_out.width()) / m_out.height();
    double w = area.width() * kScreenFill;
    double h = w / ar;
    if (h > area.height() * kScreenFill) {
        h = area.height() * kScreenFill;
        w = h * ar;
    }
    return QRectF(area.center().x() - w / 2.0, area.center().y() - h / 2.0, w, h);
}

void CropCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), theme::color(theme::C::bg0));
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF sr = screenRect();
    if (sr.isEmpty())
        return;
    const QRect box = sr.toRect();

    // Màn chiếu: nền đen như sân khấu thật (chỗ không có hình = viền đen).
    p.fillRect(box, Qt::black);

    bool haveFrame = false;
    QSize frameSize(1920, 1080); // chưa có khung hình (nguồn trực tiếp / đang mở): giả 16:9
    QRectF tr;
    if (m_src && m_src->hasFrame()) {
        m_src->lockFrame();
        const QImage &img = m_src->currentFrame();
        if (!img.isNull()) {
            haveFrame = true;
            frameSize = img.size();
            tr = targetRect(frameSize, box, m_geo);
            // 1) Phần tràn ra ngoài (sẽ bị cắt): vẽ mờ.
            p.setOpacity(0.25);
            p.drawImage(tr, img, img.rect());
            // 2) Phần nằm trong màn chiếu: vẽ rõ, đúng như sân khấu.
            p.setOpacity(1.0);
            p.save();
            p.setClipRect(box);
            p.drawImage(tr, img, img.rect());
            p.restore();
        }
        m_src->unlockFrame();
    }
    if (!haveFrame) {
        tr = targetRect(frameSize, box, m_geo);
        QColor ghost = theme::color(theme::C::bg3);
        p.fillRect(tr, ghost);
        p.save();
        p.setClipRect(box);
        p.fillRect(tr, theme::color(theme::C::borderStrong));
        p.restore();
        if (!m_placeholder.isEmpty()) {
            QFont f = font();
            f.setPixelSize(theme::kFsBody);
            p.setFont(f);
            p.setPen(theme::color(theme::C::text));
            p.drawText(box.adjusted(theme::kSp8, 0, -theme::kSp8, 0),
                       Qt::AlignCenter | Qt::TextWordWrap, m_placeholder);
        }
    }

    // Lớp tối phủ phần ngoài màn chiếu -> làm nổi khung màn hình.
    {
        QPainterPath outside;
        outside.addRect(QRectF(rect()));
        QPainterPath inside;
        inside.addRect(sr);
        QColor dim = theme::color(theme::C::bg0);
        dim.setAlphaF(0.45);
        p.fillPath(outside.subtracted(inside), dim);
    }

    // Đường giữa (canh tâm).
    QColor guide = theme::color(theme::C::textDim);
    guide.setAlphaF(0.35);
    p.setPen(QPen(guide, 1, Qt::DotLine));
    p.drawLine(QPointF(sr.center().x(), sr.top()), QPointF(sr.center().x(), sr.bottom()));
    p.drawLine(QPointF(sr.left(), sr.center().y()), QPointF(sr.right(), sr.center().y()));

    // Viền khung video (cam, nét đứt) — thấy cả phần tràn ra ngoài.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(theme::color(theme::C::go), 1.5, Qt::DashLine));
    p.drawRect(tr);

    // Viền màn chiếu (cyan).
    p.setPen(QPen(theme::color(theme::C::armed), 2));
    p.drawRect(sr);

    // ---- Chữ thông tin (trải theo bề rộng canvas, không chỉ theo khung màn) ----
    const double lx = theme::kSp8, lw = width() - 2.0 * theme::kSp8;
    const QFont mono = monoFont(theme::kFsSmall);
    p.setFont(mono);
    const QRectF top(lx, sr.top() - kInfoH - theme::kSp4, lw, kInfoH);
    p.setPen(theme::color(theme::C::armed));
    p.drawText(top, Qt::AlignLeft | Qt::AlignVCenter,
               QString("MÀN CHIẾU %1×%2").arg(m_out.width()).arg(m_out.height()));
    p.setPen(theme::color(theme::C::go));
    p.drawText(top, Qt::AlignRight | Qt::AlignVCenter, "- - KHUNG VIDEO");

    // Bao nhiêu % hình còn thấy, có viền đen không.
    const QRectF vis = tr.intersected(sr);
    const double trA = tr.width() * tr.height();
    const double shown = trA > 0 ? (vis.width() * vis.height()) / trA * 100.0 : 0.0;
    const bool bars = vis.width() < sr.width() - 0.5 || vis.height() < sr.height() - 0.5;
    QString info = QString("Hiện %1% hình").arg(qRound(shown));
    if (shown < 99.5)
        info += QString(" · cắt mất %1%").arg(qRound(100.0 - shown));
    info += bars ? QStringLiteral(" · có viền đen") : QStringLiteral(" · phủ kín màn");
    const QRectF bottom(lx, sr.bottom() + theme::kSp4, lw, kInfoH);
    p.setPen(theme::color(theme::C::text));
    p.drawText(bottom, Qt::AlignLeft | Qt::AlignVCenter, info);
    const int infoW = QFontMetrics(mono).horizontalAdvance(info);

    QFont small = font();
    small.setPixelSize(theme::kFsSmall);
    const QString hint = QStringLiteral("Kéo: dịch · Lăn: zoom · Nhấp đúp: về giữa");
    // Hẹp quá thì bỏ dòng gợi ý (vẫn có trong tooltip) — không để chữ chồng nhau.
    if (infoW + theme::kSp16 + QFontMetrics(small).horizontalAdvance(hint) <= lw) {
        p.setFont(small);
        p.setPen(theme::color(theme::C::textDim));
        p.drawText(bottom, Qt::AlignRight | Qt::AlignVCenter, hint);
    }
}

void CropCanvas::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return QWidget::mousePressEvent(e);
    m_dragging = true;
    m_last = e->position();
    setCursor(Qt::ClosedHandCursor);
}

void CropCanvas::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_dragging)
        return QWidget::mouseMoveEvent(e);
    const QRectF sr = screenRect();
    if (sr.isEmpty())
        return;
    const QPointF d = e->position() - m_last;
    m_last = e->position();
    // targetRect(): pan% * bề rộng/cao màn chiếu = độ dịch -> đổi ngược px -> %.
    emit panDragged(d.x() / sr.width() * 100.0, d.y() / sr.height() * 100.0);
}

void CropCanvas::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        setCursor(Qt::OpenHandCursor);
    }
    QWidget::mouseReleaseEvent(e);
}

void CropCanvas::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
        emit resetRequested();
}

void CropCanvas::wheelEvent(QWheelEvent *e)
{
    const int steps = e->angleDelta().y() / 120;
    if (steps != 0)
        emit zoomStepped(steps);
    e->accept();
}
