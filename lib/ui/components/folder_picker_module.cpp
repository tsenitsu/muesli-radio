export module folder_picker;

import std;

// Visage's class, declared here instead of including its header. With the header, GCC 16 rejects the files that import this
// module and include Visage too: it meets one of Visage's functions twice and wrongly reports a conflict. extern "C++" says
// that the class isn't this module's: without it, this would be a different class from Visage's
extern "C++" namespace visage { class Window; }

namespace ui::components {

// Opens the system's folder picker over parentWindow, or over no window without one, and returns the folder picked: none when
// the user cancels it
export [[nodiscard]] auto openFolderPicker(const visage::Window* parentWindow) -> std::expected<std::optional<std::filesystem::path>, std::string>;

}
