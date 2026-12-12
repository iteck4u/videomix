// Lưu / mở toàn bộ trạng thái làm việc (cue Video + playlist Âm thanh) ra 1 file
// JSON. Không lưu thumbnail — tự sinh lại khi mở.
#pragma once

#include <QByteArray>
#include <QString>

class AppState;

namespace ProjectIO {

// Trả chuỗi rỗng nếu OK, ngược lại là thông báo lỗi.
QString save(const AppState &state, const QString &path);
// Nội dung JSON y hệt file sẽ ghi (dùng để biết dự án có thay đổi chưa lưu).
QByteArray serialize(const AppState &state);
QString load(AppState &state, const QString &path);

} // namespace ProjectIO
