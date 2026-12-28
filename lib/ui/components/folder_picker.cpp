module;
#include <nfd.hpp>
#include <visage_windowing/windowing.h>
#if defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>
#endif
module folder_picker;

import utils;

namespace ui::components {

static std::string lastError() {
    const char* err { NFD::GetError() };
    return err? err : std::string { "unknown NFD error" };
}

// The handle NFD takes for window. On macOS, Visage's handle is the window's view, and NFD takes the NSWindow holding it,
// asked through the Objective-C runtime. On Linux, Visage chooses X11 or Wayland at run time: under Wayland NFD takes the
// window's surface, which it shares with the desktop portal through the app's display
static auto toNfdHandle(const visage::Window* window) noexcept -> nfdwindowhandle_t {
    if (window == nullptr)
        return {};

#if defined(_WIN32)
    return { NFD_WINDOW_HANDLE_TYPE_WINDOWS, window->nativeHandle() };
#elif defined(__APPLE__)
    const auto windowOfView { reinterpret_cast<id (*)(id, SEL)>(objc_msgSend) };
    return { NFD_WINDOW_HANDLE_TYPE_COCOA, windowOfView(static_cast<id>(window->nativeHandle()), sel_registerName("window")) };
#else
    if (window->waylandDisplay()) {
        NFD_SetWaylandDisplay(static_cast<wl_display*>(window->globalDisplay()));
        return { NFD_WINDOW_HANDLE_TYPE_WAYLAND, window->nativeHandle() };
    }

    return { NFD_WINDOW_HANDLE_TYPE_X11, window->nativeHandle() };
#endif
}

auto openFolderPicker(const visage::Window* parentWindow) -> std::expected<std::optional<std::filesystem::path>, std::string> {
    if (NFD::Init() != NFD_OKAY)
        return std::unexpected { lastError() };

    // Quits NFD on return, whatever is returned
    const struct NfdQuitter { ~NfdQuitter() { NFD::Quit(); } } nfdQuitter {};

    // Raw overload: the UniquePath overloads don't accept a title.
    switch (nfdu8char_t* raw { nullptr }; NFD::PickFolder(raw, nullptr, toNfdHandle(parentWindow), "Select folder...")) {
        case NFD_OKAY: {
            const NFD::UniquePathU8 path { raw };  // freed at scope exit
            return utils::pathFromUtf8(path.get());
        }
        case NFD_CANCEL:
            return std::nullopt;
        default:
            return std::unexpected { lastError() };
    }
}

}