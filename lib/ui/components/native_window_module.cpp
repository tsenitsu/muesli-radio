export module native_window;

// Visage's class, declared here instead of including its header. With the header, GCC 16 rejects the files that import this
// module and include Visage too: it meets one of Visage's functions twice and wrongly reports a conflict. extern "C++" says
// that the class isn't this module's: without it, this would be a different class from Visage's
extern "C++" namespace visage { class Window; }

namespace ui::components {

// What Visage does not do with its windows, done by each platform's own calls on their native handles

// Restores window if minimized and brings it to the front. Nothing on Wayland, where only the desktop raises a window
export auto bringToFront(const visage::Window& window) -> void;
// Hides the title macOS draws in the title bar of window, which draws its own. Nothing elsewhere
export auto hideSystemTitle(const visage::Window& window) -> void;

}
