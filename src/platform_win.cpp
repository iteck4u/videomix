// Bản Windows (và nền tảng khác không phải macOS) của platform.h.
#include "platform.h"

#include <QByteArray>
#include <QWidget>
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

#ifdef Q_OS_WIN
namespace {
constexpr int kHotkeyBase = 0x4854; // id riêng của app (0x4854..0x485D)
#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif
} // namespace

int registerOutputHotkeys(QWidget *w)
{
    if (!w)
        return 0;
    HWND h = reinterpret_cast<HWND>(w->winId());
    int mask = 0;
    for (int d = 0; d <= 9; ++d) {
        if (RegisterHotKey(h, kHotkeyBase + d, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, '0' + d))
            mask |= 1 << d;
    }
    return mask;
}

void unregisterOutputHotkeys(QWidget *w)
{
    if (!w || !w->internalWinId())
        return;
    HWND h = reinterpret_cast<HWND>(w->internalWinId());
    for (int d = 0; d <= 9; ++d)
        UnregisterHotKey(h, kHotkeyBase + d);
}

int outputHotkeyFromNativeEvent(const QByteArray &eventType, void *message)
{
    if (eventType != "windows_generic_MSG" || !message)
        return -1;
    const MSG *m = static_cast<const MSG *>(message);
    if (m->message != WM_HOTKEY)
        return -1;
    const int id = int(m->wParam) - kHotkeyBase;
    return (id >= 0 && id <= 9) ? id : -1;
}
#else
int registerOutputHotkeys(QWidget *) { return 0; }
void unregisterOutputHotkeys(QWidget *) {}
int outputHotkeyFromNativeEvent(const QByteArray &, void *) { return -1; }
#endif

} // namespace platform
