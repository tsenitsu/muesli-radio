export module main_window;

import std;

import dropdown;

namespace ui::components {

export class MainWindow final {
public:
    MainWindow();
    ~MainWindow();

    auto run() const -> void;

    auto configureSettingsButton(std::function<void()> onClick) const -> void;
    auto configureRecordingToggle(std::function<bool(bool)> onToggle) const -> void;
    // Called when the window closes
    auto configureHide(std::function<void()> onHide) const -> void;
    // Calls onMeter at each frame, while the window runs, for the peaks of each strip's channels, in the order the strips were added
    auto configureMeters(std::function<std::span<const std::span<const float>>()> onMeter) const -> void;
    // Calls onTimer every interval on the UI thread, while the window runs
    auto configurePolling(std::chrono::milliseconds interval, std::function<void()> onTimer) const -> void;
    // Turns the recording toggle on or off without calling its callback, e.g. once a recording stopped by itself
    auto updateRecordingToggle(bool isOn) const -> void;

    // The mixer's strips, each on the right of the ones added before
    auto addInputStrip(std::string_view inputName, std::function<bool(std::string)> onTextChange,
        std::function<std::vector<MenuItem>()> onInputMenuOpen, std::function<bool(unsigned int, std::string_view)> onInputSelection,
        std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) const -> void;
    auto addOutputStrip(std::string_view outputName, std::function<bool(std::string)> onTextChange,
            std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) const -> void;
    auto clearMixer() const -> void;

    auto enableControls(bool enabled, bool allowRecordingButton = false) const -> void;
    // The recording toggle alone, e.g. while the settings are open
    auto enableRecordingToggle(bool enabled) const -> void;
    auto postToast(std::string_view message) const -> void;

private:
    // Pimpl, for an MSVC bug: with Visage's types as members, the files that import this module get the warnings of Visage's
    // headers: /external:W0 does not silence them there, and /WX makes them errors
    class MainWindowImplementation;
    std::unique_ptr<MainWindowImplementation> m_mainWindowImplementation;
};

}
