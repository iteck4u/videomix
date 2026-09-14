#include "capture_device.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <QHash>
#include <QString>

#include <windows.h>
// dshow.h cần các CLSID trong strmiids.lib
#include <dshow.h>

#pragma comment(lib, "strmiids.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace {
struct RawDevice
{
    QString name;
    QString path; // DevicePath thô từ IPropertyBag, "" nếu không đọc được
};
}

static QVector<RawDevice> enumRaw(const GUID &category)
{
    QVector<RawDevice> raw;

    // Qt thường đã CoInitialize luồng GUI (STA). Nếu thế, gọi lại sẽ trả
    // RPC_E_CHANGED_MODE — vẫn dùng COM được, chỉ là ta không được CoUninitialize.
    const HRESULT hrInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool weInited = (hrInit == S_OK || hrInit == S_FALSE);

    ICreateDevEnum *devEnum = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ICreateDevEnum, reinterpret_cast<void **>(&devEnum)))
        && devEnum) {
        IEnumMoniker *enumMon = nullptr;
        // trả S_FALSE nếu không có thiết bị nào -> enumMon = null
        if (devEnum->CreateClassEnumerator(category, &enumMon, 0) == S_OK && enumMon) {
            IMoniker *mon = nullptr;
            while (enumMon->Next(1, &mon, nullptr) == S_OK) {
                IPropertyBag *bag = nullptr;
                if (SUCCEEDED(mon->BindToStorage(nullptr, nullptr, IID_IPropertyBag,
                                                 reinterpret_cast<void **>(&bag)))
                    && bag) {
                    QString name, path;
                    VARIANT v;
                    VariantInit(&v);
                    if (SUCCEEDED(bag->Read(L"FriendlyName", &v, nullptr)) && v.vt == VT_BSTR)
                        name = QString::fromWCharArray(v.bstrVal);
                    VariantClear(&v);

                    // DevicePath: chứa Hardware ID + cổng USB vật lý -> phân
                    // biệt được 2 thiết bị CÙNG FriendlyName. Không phải
                    // thiết bị nào cũng có (vd capture ảo/software) -> đọc
                    // lỗi/rỗng thì path để trống, xử lý fallback ở nơi gọi.
                    VariantInit(&v);
                    if (SUCCEEDED(bag->Read(L"DevicePath", &v, nullptr)) && v.vt == VT_BSTR)
                        path = QString::fromWCharArray(v.bstrVal);
                    VariantClear(&v);

                    if (!name.isEmpty())
                        raw.push_back({name, path});
                    bag->Release();
                }
                mon->Release();
                mon = nullptr;
            }
            enumMon->Release();
        }
        devEnum->Release();
    }

    if (weInited)
        CoUninitialize();
    return raw;
}

// Tách riêng phần xử lý thuần (không đụng COM) để TẠM test được bằng dữ liệu
// giả lập (dbgBuildCaptureInfo) — máy dev không có sẵn 2 card capture cùng
// tên để cắm thật.
static QVector<CaptureDeviceInfo> buildInfoFromRaw(const QVector<RawDevice> &raw)
{
    // Chỉ cần đánh số thứ tự fallback cho nhóm KHÔNG có DevicePath VÀ có tên
    // trùng nhau — thiết bị có DevicePath luôn đã tự nhiên duy nhất, thiết bị
    // không có DevicePath nhưng tên không trùng ai thì giữ nguyên tên, không
    // cần thêm số cho rối.
    QHash<QString, int> totalNoPath;
    for (const RawDevice &r : raw)
        if (r.path.isEmpty())
            totalNoPath[r.name]++;

    QHash<QString, int> seenNoPath;
    QVector<CaptureDeviceInfo> out;
    out.reserve(raw.size());
    for (const RawDevice &r : raw) {
        CaptureDeviceInfo info;
        info.friendlyName = r.name;
        if (!r.path.isEmpty()) {
            info.deviceId = r.path;
        } else if (totalNoPath.value(r.name) > 1) {
            info.deviceId = QStringLiteral("%1 #%2").arg(r.name).arg(++seenNoPath[r.name]);
        } else {
            info.deviceId = r.name;
        }
        out.push_back(info);
    }
    return out;
}

static QVector<CaptureDeviceInfo> enumCategoryInfo(const GUID &category)
{
    return buildInfoFromRaw(enumRaw(category));
}

QVector<CaptureDeviceInfo> enumerateVideoCaptureDevicesInfo()
{
    return enumCategoryInfo(CLSID_VideoInputDeviceCategory);
}

QVector<CaptureDeviceInfo> enumerateAudioCaptureDevicesInfo()
{
    return enumCategoryInfo(CLSID_AudioInputDeviceCategory);
}

QVector<CaptureDeviceInfo> dbgBuildCaptureInfo(const QStringList &names, const QStringList &paths)
{
    QVector<RawDevice> raw;
    raw.reserve(names.size());
    for (int i = 0; i < names.size(); ++i)
        raw.push_back({names.at(i), i < paths.size() ? paths.at(i) : QString()});
    return buildInfoFromRaw(raw);
}

QStringList enumerateVideoCaptureDevices()
{
    QStringList names;
    for (const CaptureDeviceInfo &d : enumerateVideoCaptureDevicesInfo())
        names << d.friendlyName;
    return names;
}

QStringList enumerateAudioCaptureDevices()
{
    QStringList names;
    for (const CaptureDeviceInfo &d : enumerateAudioCaptureDevicesInfo())
        names << d.friendlyName;
    return names;
}

#else  // không phải Windows

QVector<CaptureDeviceInfo> enumerateVideoCaptureDevicesInfo() { return {}; }
QVector<CaptureDeviceInfo> enumerateAudioCaptureDevicesInfo() { return {}; }
QStringList enumerateVideoCaptureDevices() { return {}; }
QStringList enumerateAudioCaptureDevices() { return {}; }
QVector<CaptureDeviceInfo> dbgBuildCaptureInfo(const QStringList &, const QStringList &) { return {}; }

#endif
