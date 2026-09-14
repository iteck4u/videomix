// Vẽ phổ tần thời gian thực từ SpectrumAnalyzer (KissFFT). Tự chạy QTimer ~30fps.
#pragma once

#include <QVector>
#include <QWidget>

class SpectrumAnalyzer;
class QTimer;

class SpectrumWidget : public QWidget
{
    Q_OBJECT
public:
    explicit SpectrumWidget(QWidget *parent = nullptr);

    void setAnalyzer(SpectrumAnalyzer *a) { m_analyzer = a; }
    void setActive(bool on);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    SpectrumAnalyzer *m_analyzer = nullptr;
    QTimer *m_timer = nullptr;
    QVector<float> m_bars;
    int m_nBars = 48;
};
