// Xem store_license.h. Dùng Windows.Services.Store (C++/WinRT, có sẵn trong
// Windows SDK) — StoreContext::GetAppLicenseAsync().
#include "store_license.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <appmodel.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Services.Store.h>

#include <chrono>
#include <vector>

namespace storelicense {

static std::wstring currentPackageFamilyName(bool *packaged)
{
    *packaged = false;
    UINT32 len = 0;
    LONG rc = GetCurrentPackageFamilyName(&len, nullptr);
    if (rc == APPMODEL_ERROR_NO_PACKAGE)
        return {};
    if (rc != ERROR_INSUFFICIENT_BUFFER || len == 0)
        return {};
    std::vector<wchar_t> buf(len);
    rc = GetCurrentPackageFamilyName(&len, buf.data());
    if (rc != ERROR_SUCCESS)
        return {};
    *packaged = true;
    return std::wstring(buf.data());
}

bool isPackaged()
{
    bool p = false;
    currentPackageFamilyName(&p);
    return p;
}

Info query()
{
    Info info;
    info.packageFamilyName = currentPackageFamilyName(&info.packaged);
    if (!info.packaged)
        return info; // bản zip / chạy thẳng .exe: không có giấy phép Store, không khoá

    bool comInit = false;
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        comInit = true;
    } catch (...) {
        // Luồng đã có COM sẵn (chế độ khác) -> vẫn thử gọi Store.
    }

    try {
        const auto ctx = winrt::Windows::Services::Store::StoreContext::GetDefault();
        const auto lic = ctx.GetAppLicenseAsync().get();
        info.isActive = lic.IsActive();
        info.isTrial = lic.IsTrial();
        const auto exp = lic.ExpirationDate();
        const auto sinceEpoch = winrt::clock::to_sys(exp).time_since_epoch();
        info.expiresUnixMs = std::chrono::duration_cast<std::chrono::milliseconds>(sinceEpoch).count();
        info.queried = true;
    } catch (const winrt::hresult_error &e) {
        info.error = std::wstring(e.message().c_str());
    } catch (...) {
        info.error = L"Không hỏi được Microsoft Store.";
    }

    if (comInit)
        winrt::uninit_apartment();
    return info;
}

} // namespace storelicense
