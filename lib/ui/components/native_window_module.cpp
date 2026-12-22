module;
#include <visage_windowing/windowing.h>
export module native_window;

namespace ui::components {

// What Visage does not do with its windows, done by each platform's own calls on their native handles

// Restores window if minimized and brings it to the front. Nothing on Wayland, where only the desktop raises a window
export auto bringToFront(const visage::Window& window) -> void;
// Hides the title macOS draws in the title bar of window, which draws its own. Nothing elsewhere
export auto hideSystemTitle(const visage::Window& window) -> void;

}
