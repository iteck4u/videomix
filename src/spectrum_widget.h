// Vẽ phổ tần thời gian thực từ SpectrumAnalyzer (KissFFT). Tự chạy QTimer ~30fps.
// Nhiều kiểu vẽ (bấm chữ "PHỔ TẦN" để chọn). Vẽ rẻ cho máy yếu: không cấp phát mỗi
// khung trừ đường cong, kiểu VU không chạy FFT.
#pragma once

#include <QStringList>
#include <QVector>
#include <QFont>
#include <QPixmap>
#include <QWidget>

class SpectrumAnalyzer;
class QPainter;
class QTimer;

class SpectrumWidget : public QWidget
{
    Q_OBJECT
public:
    enum Style { Bars = 0, Led, Curve, Mirror, Circle, Vu, StyleCount };

    explicit SpectrumWidget(QWidget *parent = nullptr);

    void setAnalyzer(SpectrumAnalyzer *a) { m_analyzer = a; }
    void setActive(bool on);

    void setStyle(int s);
    int style() const { return m_style; }
    static QStringList styleNames();

    // Giữ đỉnh cho các kiểu dạng cột (digital): mỗi dải có vạch đỉnh giữ một lúc
    // rồi rơi chậm hơn cột chính. Không áp cho đồng hồ VU (kim analog).
    void setPeakHold(bool on);
    bool peakHold() const { return m_peakHold; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    void tick();
    void drawLogo(QPainter &p, const QRect &r, int px, qreal alpha = 0.10);
    void drawHzTicks(QPainter &p, int w, int areaH, int labelH);
    void paintBars(QPainter &p, int w, int areaH);
    void paintLed(QPainter &p, int w, int areaH);
    void paintCurve(QPainter &p, int w, int areaH);
    void paintMirror(QPainter &p, int w, int areaH);
    void paintCircle(QPainter &p, int w, int h);
    void paintVu(QPainter &p, int w, int h);

    SpectrumAnalyzer *m_analyzer = nullptr;
    QTimer *m_timer = nullptr;
    QVector<float> m_bars;
    QVector<float> m_peaks;   // vạch đỉnh từng dải (khi bật giữ đỉnh)
    QVector<int> m_peakHoldTicks; // số khung còn giữ đỉnh trước khi rơi
    bool m_peakHold = false;
    int m_nBars = 48;
    int m_style = Bars;
    // Đồng hồ VU kim analog: vị trí kim 0..1 (theo điện áp, 0 VU ~ 0.71) + vận tốc,
    // mô phỏng cơ cấu kim thật (~300 ms, vọt nhẹ ~1%).
    float m_needle[2] = {0, 0};
    float m_needleVel[2] = {0, 0};
    void drawVuDial(QPainter &p, const QRectF &r, float pos, const QString &chan);
    void drawVuFace(QPainter &p, const QRectF &r, const QString &chan);
    struct VuFaceCache
    {
        QPixmap pm;
        QSizeF size;
        qreal dpr = 0;
        QString chan;
        QFont font;
    };
    VuFaceCache m_vuFace[2];
};
