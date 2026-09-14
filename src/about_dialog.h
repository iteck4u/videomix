// "Giới thiệu Hải Tú Event" — phần giới thiệu chuyển từ bản Electron.
#pragma once

#include <QDialog>

class AboutDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AboutDialog(QWidget *parent = nullptr);
};
