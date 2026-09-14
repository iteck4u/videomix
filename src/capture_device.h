// Liệt kê thiết bị thu hình / thu tiếng qua DirectShow COM (ICreateDevEnum +
// CLSID_VideoInputDeviceCategory / CLSID_AudioInputDeviceCategory) — đúng cách
// VLC/ffmpeg tự làm nội bộ. Trả về tên FriendlyName để dùng cho :dshow-vdev / -adev.
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// A4: FriendlyName KHÔNG đủ để phân biệt 2 thiết bị CÙNG TÊN (vd 2 "USB Video
// Device") — deviceId là định danh nội bộ đáng tin hơn: DevicePath (Hardware
// ID + cổng USB vật lý) nếu đọc được, nếu không thì fallback FriendlyName kèm
// số thứ tự ("... #1", "... #2"). deviceId KHÔNG BAO GIỜ rỗng và LUÔN duy
// nhất trong 1 lần liệt kê.
struct CaptureDeviceInfo
{
    QString friendlyName; // tên DirectShow gốc — vẫn là thứ dùng để mở qua
                          // :dshow-vdev/-adev (xem ghi chú giới hạn ở .cpp)
    QString deviceId;
};

QVector<CaptureDeviceInfo> enumerateVideoCaptureDevicesInfo();
QVector<CaptureDeviceInfo> enumerateAudioCaptureDevicesInfo();

// API cũ — vẫn trả về FriendlyName (để chỗ nào chỉ cần tên không phải sửa),
// nhưng KHÔNG còn lọc bỏ thiết bị chỉ vì trùng tên với thiết bị khác nữa
// (trước đây `!names.contains(n)` làm mất hẳn thiết bị thứ 2).
QStringList enumerateVideoCaptureDevices();
QStringList enumerateAudioCaptureDevices();

// TẠM (A4): test logic dedupe/fallback bằng dữ liệu giả lập (máy dev không có
// sẵn 2 card capture cùng tên để cắm thật) — names[i]/paths[i] mô phỏng đúng
// những gì enumRaw() đọc được từ IPropertyBag (paths[i] rỗng = không đọc được
// DevicePath, giống thiết bị capture ảo/software).
QVector<CaptureDeviceInfo> dbgBuildCaptureInfo(const QStringList &names, const QStringList &paths);
