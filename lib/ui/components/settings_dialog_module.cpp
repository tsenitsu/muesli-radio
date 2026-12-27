export module settings_dialog;

import std;

import dropdown;

namespace ui::components {

export enum class SettingsPage {
    Audio,
    Recording
};

export enum class SettingsDropdown {
    AudioDriver,
    SampleRate,
    InputDevice,
    OutputDevice,
    BufferLength,
    SampleFormat
};

// The settings, in a window of their own, a page per kind of setting, chosen in the list on its left. Apply applies the page
// shown and closes the dialog. Cancel and the close button close it, dropping the selections that wait for Apply: the audio
// driver does not wait, as AudioSettingsManager explains
export class SettingsDialog final {
public:
    SettingsDialog();
    ~SettingsDialog();

    // Opens it on the page shown last. Open already, it comes to the front as it is
    auto show() const -> void;
    // Closes its window: onVisibilityChange's callback runs once the window is gone
    auto hide() const -> void;
    // Called with true when it opens, and with false when it closes, whatever closed it
    auto onVisibilityChange(std::function<void(bool)> callback) const -> void;
    // Called by Apply with the page shown: the dialog closes when the callback returns true
    auto onApply(std::function<bool(SettingsPage)> callback) const -> void;

    auto configureDropdown(SettingsDropdown dropdown, std::function<std::vector<MenuItem>()> onMenuOpen,
                           std::function<bool(unsigned int, std::string_view)> onSelection) const -> void;
    // Shows item as the dropdown's selection, without calling its callbacks
    auto showSelection(SettingsDropdown dropdown, const MenuItem& item) const -> void;
    auto configureLoopbackToggle(std::function<bool(bool)> onToggle) const -> void;
    // Without calling its callback
    auto showLoopback(bool isOn) const -> void;
    auto configureSelectFolderButton(std::function<void()> onClick) const -> void;
    // Lets the user pick a folder in the system's folder picker, opened over this dialog: none when they cancel it
    [[nodiscard]] auto pickFolder() const -> std::expected<std::optional<std::filesystem::path>, std::string>;
    auto showOutputFolder(std::string_view path) const -> void;
    // In its bottom right corner, above Cancel and Apply
    auto postToast(std::string_view message) const -> void;

private:
    // Pimpl, for the MSVC bug that MainWindow describes: the module interface exposes no visage types
    class SettingsDialogImplementation;
    std::unique_ptr<SettingsDialogImplementation> m_settingsDialogImplementation;
};

}
