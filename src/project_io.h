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

// Tên file trong 1 đường dẫn, hiểu cả dấu "\" của Windows (dự án lưu trên Windows
// rồi mở trên Mac: QFileInfo trên Mac coi "C:\Nhac\a.mp3" là 1 tên duy nhất).
QString fileNameAnyOs(const QString &path);

// File media (cue Video + bài Âm thanh) không còn ở đường dẫn cũ (chép sang máy
// khác, Windows -> Mac, đổi ổ đĩa...): tìm file CÙNG TÊN trong thư mục dự án và
// các thư mục con, sửa lại đường dẫn. Trả số file đã tìm lại; *stillMissing = số
// file vẫn không thấy.
int relinkMissing(AppState &state, const QString &projectPath, int *stillMissing);

} // namespace ProjectIO
