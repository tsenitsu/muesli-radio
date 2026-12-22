module;
#include <visage_windowing/windowing.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>
#else
#include <X11/Xlib.h>
#endif
module native_window;

namespace ui::components {

#if defined(__APPLE__)
// Visage's handle is the window's view: the NSWindow holding it, asked through the Objective-C runtime
static auto nsWindow(const visage::Window& window) -> id {
    return reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(static_cast<id>(window.nativeHandle()), sel_registerName("window"));
}
#endif

auto bringToFront(const visage::Window& window) -> void {
#if defined(_WIN32)
    const auto handle { static_cast<HWND>(window.nativeHandle()) };

    if (IsIconic(handle))
        ShowWindow(handle, SW_RESTORE);

    SetForegroundWindow(handle);
#elif defined(__APPLE__)
    const auto handle { nsWindow(window) };
    reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend)(handle, sel_registerName("deminiaturize:"), nullptr);
    reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend)(handle, sel_registerName("makeKeyAndOrderFront:"), nullptr);
#else
    // The display is locked as Visage locks it: it uses the display from more than one thread
    if (not window.waylandDisplay()) {
        auto* const display { static_cast<Display*>(window.globalDisplay()) };
        XLockDisplay(display);
        XMapRaised(display, reinterpret_cast<::Window>(window.nativeHandle()));
        XFlush(display);
        XUnlockDisplay(display);
    }
#endif
}

auto hideSystemTitle([[maybe_unused]] const visage::Window& window) -> void {
#if defined(__APPLE__)
    // NSWindowTitleHidden
    constexpr long TITLE_HIDDEN { 1 };
    reinterpret_cast<void (*)(id, SEL, long)>(objc_msgSend)(nsWindow(window), sel_registerName("setTitleVisibility:"), TITLE_HIDDEN);
#endif
}

}
