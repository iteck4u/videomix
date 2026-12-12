// Bản macOS của platform.h (Objective-C++).
#include "platform.h"

#include <QWidget>

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>

namespace platform {

namespace {
id<NSObject> g_appNapToken = nil;       // giữ suốt vòng đời app
id<NSObject> g_presentationToken = nil; // chỉ khi màn chiếu mở
} // namespace

void disableAppNap()
{
    if (g_appNapToken)
        return;
    // UserInitiated: tắt App Nap; LatencyCritical: không gộp/trì hoãn timer.
    // KHÔNG chặn ngủ màn hình ở đây (để máy vẫn ngủ bình thường khi chỉ mở app).
    g_appNapToken = [[NSProcessInfo processInfo]
        beginActivityWithOptions:(NSActivityUserInitiated | NSActivityLatencyCritical)
                          reason:@"HTE ProPlayer: điều khiển phát media theo thời gian thực"];
    [g_appNapToken retain];
}

void setPresentationActive(bool on)
{
    if (on && !g_presentationToken) {
        g_presentationToken = [[NSProcessInfo processInfo]
            beginActivityWithOptions:(NSActivityUserInitiated | NSActivityLatencyCritical
                                      | NSActivityIdleDisplaySleepDisabled)
                              reason:@"HTE ProPlayer: đang trình chiếu"];
        [g_presentationToken retain];
    } else if (!on && g_presentationToken) {
        [[NSProcessInfo processInfo] endActivity:g_presentationToken];
        [g_presentationToken release];
        g_presentationToken = nil;
    }
}

void configureOutputWindow(QWidget *w)
{
    if (!w)
        return;
    NSView *view = reinterpret_cast<NSView *>(w->winId());
    NSWindow *win = view ? view.window : nil;
    if (!win)
        return;
    // Trên thanh menu (NSMainMenuWindowLevel = 24) và Dock (20), dưới screensaver.
    win.level = NSMainMenuWindowLevel + 1;
    win.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces
                           | NSWindowCollectionBehaviorStationary
                           | NSWindowCollectionBehaviorIgnoresCycle
                           | NSWindowCollectionBehaviorFullScreenAuxiliary;
    win.hidesOnDeactivate = NO;
    // Phủ TRỌN màn hình (kể cả dải thanh menu): cửa sổ borderless không bị
    // macOS ép xuống dưới menu bar, nhưng đặt lại frame theo NSScreen cho chắc.
    if (NSScreen *scr = win.screen)
        [win setFrame:scr.frame display:YES];
}

// macOS: chưa đăng ký phím toàn hệ thống (cần quyền Trợ năng). App tự bắt
// Ctrl+Shift+0..9 trong cửa sổ của mình (ControlWindow::eventFilter).
int registerOutputHotkeys(QWidget *) { return 0; }
void unregisterOutputHotkeys(QWidget *) {}
int outputHotkeyFromNativeEvent(const QByteArray &, void *) { return -1; }

} // namespace platform
