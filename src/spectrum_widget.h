// Vẽ phổ tần thời gian thực từ SpectrumAnalyzer (KissFFT). Tự chạy QTimer ~30fps.
// Nhiều kiểu vẽ (bấm chữ "PHỔ TẦN" để chọn). Vẽ rẻ cho máy yếu: không cấp phát mỗi
// khung trừ đường cong, kiểu VU không chạy FFT.
#pragma once

#include <QStringList>
#include <QVector>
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
    QVector<float> m_peaks; // giữ đỉnh (LED), rơi chậm
    int m_nBars = 48;
    int m_style = Bars;
    // Đồng hồ VU: mức hiển thị (0..1, đã đổi thang dB) + vạch đỉnh rơi chậm
    float m_vu[2] = {0, 0};
    float m_vuPeak[2] = {0, 0};
};
