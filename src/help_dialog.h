// Hộp thoại hướng dẫn dùng chung (nút "?" ở giao diện Video và Âm thanh).
#pragma once

#include <QString>

class QWidget;

// title: tiêu đề cửa sổ. bodyHtml: nội dung rich-text (đã là HTML).
void showHelp(QWidget *parent, const QString &title, const QString &bodyHtml);

// Nội dung sẵn cho 2 giao diện.
QString helpHtmlVideo();
QString helpHtmlAudio();
