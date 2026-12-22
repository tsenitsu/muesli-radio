export module folder_picker;

import std;

// Visage's class, declared here instead of including its header. With the header, GCC 16 rejects the files that import this
// module and include Visage too: it meets one of Visage's functions twice and wrongly reports a conflict. extern "C++" says
// that the class isn't this module's: without it, this would be a different class from Visage's
extern "C++" namespace visage { class Window; }

namespace ui::components {

// Made by makeFolderPicker, which starts NFD: the picker stops it when it goes
export class FolderPicker {
public:
    FolderPicker() = default;
    ~FolderPicker();

    FolderPicker(const FolderPicker&)            = delete;
    FolderPicker& operator=(const FolderPicker&) = delete;
    FolderPicker(FolderPicker&&)                 = delete;
    FolderPicker& operator=(FolderPicker&&)      = delete;

    // Opens the system's folder picker over parentWindow, or over no window without one
    [[nodiscard]] std::expected<std::optional<std::filesystem::path>, std::string>
    pick(const visage::Window* parentWindow, const std::filesystem::path& defaultPath = std::filesystem::path {},
         std::string_view title = "Select folder...") const;
};

// Starts NFD for a picker, or returns NFD's error when it fails to start
export [[nodiscard]] auto makeFolderPicker() -> std::expected<std::unique_ptr<FolderPicker>, std::string>;

}
