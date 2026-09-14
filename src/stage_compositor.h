// Widget vẽ khung hình video từ 1–2 MediaEngine bằng QPainter:
//  - nguồn "outgoing" vẽ mờ 100%, nguồn "incoming" vẽ mờ theo `mix` (0→1) => crossfade
//  - fit (contain/cover) + zoom + pan tính bằng QPainter, không cần API crop libVLC
//  - blackout = chỉ tô đen
#pragma once

#include "cue.h"

#include <QRectF>
#include <QWidget>

class MediaEngine;

class StageCompositor : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(qreal mix READ mix WRITE setMix)
public:
    explicit StageCompositor(QWidget *parent = nullptr);

    // outgoing = luồng đang chiếu; incoming = luồng mới (nullptr nếu chỉ 1 nguồn).
    void setSources(MediaEngine *outgoing, MediaEngine *incoming);
    void setGeometryOut(const Cue &c) { m_geoOut = c; update(); }
    void setGeometryIn(const Cue &c) { m_geoIn = c; update(); }
    void setBlackout(bool on) { m_blackout = on; update(); }
    bool isBlackout() const { return m_blackout; }

    qreal mix() const { return m_mix; }
    void setMix(qreal m) { m_mix = m; update(); }

    // TẠM: expose targetRect() (fit/zoom/scale/pan) để test trực tiếp không
    // cần dựng widget/khung hình thật.
    static QRectF dbgTargetRect(const QSize &frame, const QRect &box, const Cue &geo);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    void drawSource(QPainter &p, MediaEngine *e, const Cue &geo, qreal opacity);

    MediaEngine *m_out = nullptr;
    MediaEngine *m_in = nullptr;
    Cue m_geoOut;
    Cue m_geoIn;
    qreal m_mix = 1.0;
    bool m_blackout = false;
};
