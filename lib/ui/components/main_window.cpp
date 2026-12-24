module;
#include <visage/app.h>
module main_window;

import std;

import title_bar;
import colors;
import dropdown;
import toggle_button;
import button;
import toast_stack;
import native_window;
import channel_strip;
import mixer;

namespace ui::components {

namespace {

// Between the window's edges and its controls. Messages keep it too, so they line up with the Settings button
constexpr float PADDING { 10.f };

}

class MainWindow::MainWindowImplementation final {
public:
    MainWindowImplementation();

    auto configureSettingsButton(std::function<void()> onClick) -> void;
    auto configureRecordingToggle(std::function<bool(bool)> onToggle) -> void;
    auto configureHide(std::function<void()> onHide) -> void;
    auto configurePolling(std::chrono::milliseconds interval, std::function<void()> onTimer) -> void;
    auto updateRecordingToggle(bool isOn) -> void;

    auto enableControls(bool enabled, bool allowRecordingButton = false) -> void;
    auto enableRecordingToggle(bool enabled) -> void;
    auto postToast(std::string_view message) -> void;

    visage::ApplicationWindow m_applicationWindow;
    Mixer m_mixer;

private:
    auto resize() -> void;

    // In the client decoration's title bar, which drags the window
    TitleBar m_titleBar;
    ToggleButton m_recordingButton;
    Button m_settingsButton;
    ToastStack m_toastStack;

    // Declared last, so that it stops first: its callback can reach any of the above
    visage::EventTimer m_pollingTimer;
};

MainWindow::MainWindow()
 :  m_mainWindowImplementation { std::make_unique<MainWindowImplementation>() } {}

MainWindow::~MainWindow() = default;

auto MainWindow::run() const -> void {
    m_mainWindowImplementation->m_applicationWindow.showMaximized();
    // Its own title bar draws the title. Visage leaves no window when it fails to open one
    if (const auto* window { m_mainWindowImplementation->m_applicationWindow.window() }; window != nullptr)
        hideSystemTitle(*window);

    m_mainWindowImplementation->m_applicationWindow.runEventLoop();
}

auto MainWindow::configureSettingsButton(std::function<void()> onClick) const -> void {
    m_mainWindowImplementation->configureSettingsButton(std::move(onClick));
}

auto MainWindow::configureRecordingToggle(std::function<bool(bool)> onToggle) const -> void {
    m_mainWindowImplementation->configureRecordingToggle(std::move(onToggle));
}

auto MainWindow::configureHide(std::function<void()> onHide) const -> void {
    m_mainWindowImplementation->configureHide(std::move(onHide));
}

auto MainWindow::configureMeters(std::function<std::span<const std::span<const float>>()> onMeter) const -> void {
    m_mainWindowImplementation->m_mixer.onMeter(std::move(onMeter));
}

auto MainWindow::configurePolling(const std::chrono::milliseconds interval, std::function<void()> onTimer) const -> void {
    m_mainWindowImplementation->configurePolling(interval, std::move(onTimer));
}

auto MainWindow::updateRecordingToggle(const bool isOn) const -> void {
    m_mainWindowImplementation->updateRecordingToggle(isOn);
}

auto MainWindow::addInputStrip(std::string_view inputName, std::function<void(std::string)> onTextChange,
        std::function<std::vector<MenuItem>()> onInputMenuOpen, std::function<bool(unsigned int, std::string_view)> onInputSelection,
        std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) const -> void {
    auto strip { std::make_unique<ChannelStrip>(colors::BackgroundColor, inputName, std::move(onTextChange)) };
    strip->addRouting(0, "In", std::move(onInputMenuOpen), std::move(onInputSelection));
    strip->addRouting(1, "To", std::move(onOutputMenuOpen), std::move(onOutputSelection));
    m_mainWindowImplementation->m_mixer.add(std::move(strip));
}

auto MainWindow::addOutputStrip(std::string_view outputName, std::function<void(std::string)> onTextChange,
        std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) const -> void {
    auto strip { std::make_unique<ChannelStrip>(colors::DarkBackgroundColor, outputName, std::move(onTextChange)) };
    // Level with an input's "To"
    strip->addRouting(1, "Out", std::move(onOutputMenuOpen), std::move(onOutputSelection));
    m_mainWindowImplementation->m_mixer.add(std::move(strip));
}

auto MainWindow::clearMixer() const -> void {
    m_mainWindowImplementation->m_mixer.clear();
}

auto MainWindow::enableControls(const bool enabled, const bool allowRecordingButton) const -> void {
    m_mainWindowImplementation->enableControls(enabled, allowRecordingButton);
}

auto MainWindow::enableRecordingToggle(const bool enabled) const -> void {
    m_mainWindowImplementation->enableRecordingToggle(enabled);
}

auto MainWindow::postToast(std::string_view message) const -> void {
    m_mainWindowImplementation->postToast(message);
}

MainWindow::MainWindowImplementation::MainWindowImplementation()
 :  m_applicationWindow {},
    m_mixer {},
    m_titleBar { "Muesli Radio" },
    m_recordingButton { "Start recording", "Stop recording" },
    m_settingsButton { "Settings" },
    m_toastStack { m_applicationWindow, PADDING, 0.f } {

    // Visage draws the minimize, maximize and close buttons, and the title bar shows the name
    m_applicationWindow.setWindowDecoration(visage::Window::Decoration::Client);
    m_applicationWindow.addChild(m_titleBar);

    m_applicationWindow.addChild(m_recordingButton);
    m_applicationWindow.addChild(m_settingsButton);

    m_applicationWindow.addChild(m_mixer);

    m_applicationWindow.onResize() = [&] () { resize(); };
    m_applicationWindow.setTitle("Muesli Radio");

    m_applicationWindow.onDraw() = [this] (visage::Canvas& canvas) {
        canvas.setColor(ui::colors::BackgroundColor);
        canvas.fill(0, 0, m_applicationWindow.width(), m_applicationWindow.height());
    };
}

auto MainWindow::MainWindowImplementation::configureSettingsButton(std::function<void()> onClick) -> void {
    m_settingsButton.onClick(std::move(onClick));
}

auto MainWindow::MainWindowImplementation::configureRecordingToggle(std::function<bool(bool)> onToggle) -> void {
    m_recordingButton.onToggle(std::move(onToggle));
}

auto MainWindow::MainWindowImplementation::configureHide(std::function<void()> onHide) -> void {
    m_applicationWindow.onHide() += std::move(onHide);
}

auto MainWindow::MainWindowImplementation::configurePolling(const std::chrono::milliseconds interval, std::function<void()> onTimer) -> void {
    m_pollingTimer.onTimerCallback().add(std::move(onTimer));
    m_pollingTimer.startTimer(static_cast<int>(interval.count()));
}

auto MainWindow::MainWindowImplementation::updateRecordingToggle(const bool isOn) -> void {
    m_recordingButton.toggleState(isOn, false);
}

auto MainWindow::MainWindowImplementation::enableControls(const bool enabled, const bool allowRecordingButton) -> void {
    m_settingsButton.enabled(enabled);

    if (allowRecordingButton)
        m_recordingButton.enabled(true);
    else
        m_recordingButton.enabled(enabled);

    m_mixer.enabled(enabled);
}

auto MainWindow::MainWindowImplementation::enableRecordingToggle(const bool enabled) -> void {
    m_recordingButton.enabled(enabled);
}

auto MainWindow::MainWindowImplementation::postToast(std::string_view message) -> void {
    m_toastStack.post(message);
}

auto MainWindow::MainWindowImplementation::resize() -> void {
    const float totalW { m_applicationWindow.width() };

    // Protect against asynchronous mapping traps on Linux
    if (totalW <= 0.0f or m_applicationWindow.height() <= 0.0f) {
        return;
    }

    // The client decoration's title bar, which drags the window
    constexpr float titleH { 30.0f };
    constexpr float topButtonH { 36.0f };
    constexpr float topButtonW { 180.0f };

    m_titleBar.setBounds(0, 0, totalW, titleH);

    // The recording toggle and the settings, in the top right corner
    constexpr float topRowY { titleH + PADDING };
    m_settingsButton.setBounds(totalW - PADDING - topButtonW, topRowY, topButtonW, topButtonH);
    m_recordingButton.setBounds(m_settingsButton.x() - PADDING - topButtonW, topRowY, topButtonW, topButtonH);

    // Down to the bottom of the window
    constexpr float mixerY { topRowY + topButtonH + PADDING };
    m_mixer.setBounds(0, mixerY, totalW, m_applicationWindow.height() - mixerY);

    m_toastStack.layout();
}

}