// Màn chọn hướng vận hành (Video / Âm thanh) — trang đầu tiên, như bản Electron.
#pragma once

#include <QWidget>

class ModeSelect : public QWidget
{
    Q_OBJECT
public:
    explicit ModeSelect(QWidget *parent = nullptr);

signals:
    void pickVideo();
    void pickAudio();
    void showAbout();

protected:
    void paintEvent(QPaintEvent *) override;
};
