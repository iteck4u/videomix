// Một "cue" video trong hướng Video (tương đương object cue bên control.html).
#pragma once

#include <QPixmap>
#include <QString>

struct Cue
{
    QString id;
    QString filePath;                 // đường dẫn thật trên đĩa (rỗng nếu type=="capture")
    QString name;                     // tên hiển thị (đổi được, không đụng file gốc)
    bool loop = false;                // giữ để tương thích dự án cũ; nghĩa hiện tại = (endBehavior=="loop")
    // "" = theo "Khi hết video" MẶC ĐỊNH chung; "next" | "loop" | "stop" = riêng cue này.
    // Cùng nguyên tắc null/override với Track::endBehavior bên hướng Âm thanh.
    QString endBehavior;
    qint64 durationMs = -1;           // -1 = chưa biết
    QString type = QStringLiteral("video"); // "video" | "audio" | "image" | "capture"

    // Chỉ dùng khi type == "capture" (nguồn sống DirectShow — card thu hình USB/UVC)
    QString captureVideoDev;          // FriendlyName thiết bị thu hình — vẫn là giá trị
                                      // dùng để MỞ qua :dshow-vdev (libVLC chỉ khớp theo tên)
    QString captureAudioDev;          // FriendlyName thiết bị thu tiếng ("" = không lấy tiếng)
    // A4: định danh nội bộ (DevicePath, hoặc "Tên #N" nếu thiết bị không có
    // DevicePath) — phân biệt 2 thiết bị CÙNG captureVideoDev/captureAudioDev
    // ở tầng ứng dụng/lưu dự án. "" = cue cũ trước khi có trường này.
    QString captureVideoDevId;
    QString captureAudioDevId;
    bool isCapture() const { return type == QLatin1String("capture"); }
    bool isImage() const { return type == QLatin1String("image"); }

    qint64 inPointMs = 0;
    qint64 outPointMs = -1;           // -1 = phát đến hết

    // "contain" = vừa khung, giữ tỉ lệ (viền đen nếu lệch tỉ lệ)
    // "cover"   = lấp đầy, giữ tỉ lệ, CROP bớt cạnh dư
    // "stretch" = "Widescreen" — lấp đầy TOÀN BỘ khung, KHÔNG giữ tỉ lệ gốc,
    //             KHÔNG crop (có thể méo hình nếu tỉ lệ khung khác tỉ lệ gốc)
    QString fitMode = QStringLiteral("contain");
    double zoom = 1.0;                // 1.0 = 100% — phóng ĐỀU cả 2 chiều (giữ nguyên hành vi cũ)
    double scaleX = 1.0;             // 1.0 = 100% — kéo giãn NGANG, chồng lên zoom (nhân dồn)
    double scaleY = 1.0;             // 1.0 = 100% — kéo giãn DỌC, chồng lên zoom (nhân dồn)
    int panX = 0;                     // % -50..50
    int panY = 0;                     // % -50..50

    QString hotkey;                   // "" = chưa gán; vd "A", "F5"
    QPixmap thumb;                    // ảnh nhỏ ~96x54 (rỗng nếu chưa có)

    bool hasTrim() const { return inPointMs > 0 || outPointMs >= 0; }
    bool isCropped() const
    {
        return fitMode == QLatin1String("cover") || zoom > 1.0 || scaleX != 1.0 || scaleY != 1.0
               || panX != 0 || panY != 0;
    }
};
