// Giấy phép Microsoft Store (dùng thử 7 ngày rồi mua) cho BẢN CHỈ ÂM THANH.
// Chỉ build khi HTE_STORE_LICENSE (Windows + HTE_AUDIO_ONLY). Không dùng Qt ở
// đây để tách header C++/WinRT nặng ra 1 file riêng (store_license_win.cpp).
//
// Nguyên tắc: CHỈ khoá khi Store xác nhận rõ ràng "đang dùng thử VÀ đã hết hạn".
// Chạy ngoài gói MSIX (bản zip để test), gói cài tay không qua Store, máy không
// hỏi được Store... -> KHÔNG khoá gì cả.
#pragma once

#include <cstdint>
#include <string>

namespace storelicense {

struct Info
{
    bool packaged = false;   // app đang chạy trong gói MSIX
    bool queried = false;    // đã hỏi được Store (không lỗi)
    bool isActive = false;   // giấy phép còn hiệu lực
    bool isTrial = false;    // đang là bản dùng thử
    int64_t expiresUnixMs = 0; // hạn dùng thử (ms từ 1970), 0 = không biết
    std::wstring packageFamilyName;
    std::wstring error;      // mô tả lỗi khi queried == false
};

// App đang chạy trong gói MSIX (cài từ Store / gói .msix)? Nhanh, gọi ở đâu cũng được.
bool isPackaged();

// Hỏi Store (CHẶN tới khi xong) — gọi ở luồng nền, KHÔNG gọi ở luồng giao diện.
Info query();

} // namespace storelicense
