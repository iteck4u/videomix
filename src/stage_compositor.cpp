#include "stage_compositor.h"

#include "media_engine.h"

#include <QPainter>

StageCompositor::StageCompositor(QWidget *parent) : QWidget(parent)
{
    QPalette pal = palette();
    pal.setColor(QPalette::Window, Qt::black);
    setPalette(pal);
    setAutoFillBackground(true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
}

void StageCompositor::setSources(MediaEngine *outgoing, MediaEngine *incoming)
{
    auto rewire = [this](MediaEngine *e) {
        if (e)
            connect(e, &MediaEngine::frameReady, this, qOverload<>(&QWidget::update),
                    Qt::UniqueConnection);
    };
    m_out = outgoing;
    m_in = incoming;
    rewire(m_out);
    rewire(m_in);
    update();
}

QRectF targetRect(const QSize &frame, const QRect &box, const Cue &geo);

QRectF StageCompositor::dbgTargetRect(const QSize &frame, const QRect &box, const Cue &geo)
{
    return targetRect(frame, box, geo);
}

QRectF targetRect(const QSize &frame, const QRect &box, const Cue &geo)
{
    if (frame.isEmpty() || box.isEmpty())
        return box;
    double w, h;
    if (geo.fitMode == QLatin1String("stretch")) {
        // "Widescreen" / giãn hình: LẤP ĐẦY toàn bộ khung, không giữ tỉ lệ
        // khung hình gốc — không crop, không viền đen (khác "cover" — cover
        // giữ tỉ lệ nhưng crop bớt cạnh dư; "stretch" giữ NGUYÊN cạnh dư,
        // kéo giãn/nén ảnh cho vừa khít, có thể méo hình).
        w = box.width();
        h = box.height();
    } else {
        const double fAR = double(frame.width()) / frame.height();
        const double bAR = double(box.width()) / box.height();
        const bool cover = geo.fitMode == QLatin1String("cover");
        // contain: khớp cạnh "hẹp hơn"; cover: khớp cạnh "rộng hơn" (tràn viền)
        if ((fAR > bAR) != cover) {
            w = box.width();
            h = w / fAR;
        } else {
            h = box.height();
            w = h * fAR;
        }
    }
    // base-scale (contain/cover/stretch) -> NHÂN DỒN zoom với scaleX/scaleY (2 trục) -> pan
    const double z = geo.zoom > 0.0 ? geo.zoom : 1.0;
    const double sx = geo.scaleX > 0.0 ? geo.scaleX : 1.0;
    const double sy = geo.scaleY > 0.0 ? geo.scaleY : 1.0;
    w *= z * sx;
    h *= z * sy;
    double x = box.x() + (box.width() - w) / 2.0 + geo.panX / 100.0 * box.width();
    double y = box.y() + (box.height() - h) / 2.0 + geo.panY / 100.0 * box.height();
    return QRectF(x, y, w, h);
}

void StageCompositor::drawSource(QPainter &p, MediaEngine *e, const Cue &geo, qreal opacity)
{
    if (!e || !e->hasFrame() || opacity <= 0.0)
        return;
    e->lockFrame();
    const QImage &img = e->currentFrame();
    if (!img.isNull()) {
        p.setOpacity(opacity);
        p.setClipRect(rect());
        p.drawImage(targetRect(img.size(), rect(), geo), img, img.rect());
    }
    e->unlockFrame();
}

void StageCompositor::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    if (m_blackout)
        return;
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    drawSource(p, m_out, m_geoOut, 1.0);
    drawSource(p, m_in, m_geoIn, m_mix);
}
