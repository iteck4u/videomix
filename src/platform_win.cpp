// Bản Windows (và nền tảng khác không phải macOS) của platform.h.
#include "platform.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace platform {

void disableAppNap() {}

void setPresentationActive(bool on)
{
#ifdef Q_OS_WIN
    // Giữ màn hình sáng + máy không vào Sleep khi đang trình chiếu (Windows
    // không tự biết app đang chiếu vì video vẽ qua callback, không qua MF/DShow).
    SetThreadExecutionState(on ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED)
                               : ES_CONTINUOUS);
#else
    Q_UNUSED(on);
#endif
}

void configureOutputWindow(QWidget *) {}

} // namespace platform
