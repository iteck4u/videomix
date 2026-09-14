// Nút GO tròn có vòng tiến trình bao ngoài (như bản Electron).
#pragma once

#include <QWidget>

class GoButton : public QWidget
{
    Q_OBJECT
public:
    explicit GoButton(QWidget *parent = nullptr);

    void setProgress(double frac01); // 0..1 vòng ngoài
    void setEnabledGo(bool on);

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    double m_prog = 0.0;
    bool m_enabled = false;
    bool m_down = false;
    bool m_hover = false;
};
