// Chọn thiết bị thu hình (+ thu tiếng) để tạo 1 cue loại "capture".
#pragma once

#include <QDialog>
#include <QString>

class QComboBox;

class CaptureDeviceDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CaptureDeviceDialog(QWidget *parent = nullptr);

    QString videoDevice() const;
    QString audioDevice() const;   // "" = không lấy tiếng
    QString videoDeviceId() const; // A4: định danh nội bộ (DevicePath/fallback) của lựa chọn hiện tại
    QString audioDeviceId() const; // "" nếu chưa chọn thiết bị tiếng

private:
    void refresh();

    QComboBox *m_video = nullptr;
    QComboBox *m_audio = nullptr;
};
