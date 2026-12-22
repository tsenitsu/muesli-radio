module;
#include <visage/app.h>
#include <visage_widgets/text_editor.h>
module main_window;

import std;

import title_bar;
import colors;
import label;
import dropdown;
import toggle_button;
import button;
import toast_stack;
import native_window;
import level_meter;
import fonts;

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
    auto configureMeters(unsigned int inputs, unsigned int outputs, std::function<std::span<const float>()> onTimerCallbackInput, std::function<std::span<const float>()> onTimerCallbackOutput) -> void;
    auto configurePolling(std::chrono::milliseconds interval, std::function<void()> onTimer) -> void;
    auto updateRecordingToggle(bool isOn) -> void;

    auto addInputRow(std::string_view inputName, std::function<void(std::string)> onTextChange, std::function<std::vector<MenuItem>()> onInputMenuOpen, std::function<bool(unsigned int, std::string_view)> onInputSelection,
        std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) -> void;
    auto addOutputRow(std::string_view outputName, std::function<void(std::string)> onTextChange,
        std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) -> void;

    auto enableControls(bool enabled, bool allowRecordingButton = false) -> void;
    auto enableRecordingToggle(bool enabled) -> void;
    auto postToast(std::string_view message) -> void;
    auto clearInputs() -> void;
    auto clearOutputs() -> void;
    auto clearMeters() -> void;

    visage::ApplicationWindow m_applicationWindow;

private:
    auto resize() -> void;
    // An open list keeps the size and place it opened with
    auto closeLists() const -> void;

    // In the client decoration's title bar, which drags the window
    TitleBar m_titleBar;
    ToggleButton m_recordingButton;
    Button m_settingsButton;
    TitleBar m_inputTitleBar;
    TitleBar m_outputTitleBar;
    TitleBar m_meteringTitleBar;

    std::vector<std::unique_ptr<visage::TextEditor>> m_inputNames;
    std::vector<std::unique_ptr<Label>> m_inputFromLabels;
    std::vector<std::unique_ptr<DropdownButton>> m_inputFromDropdowns;
    std::vector<std::unique_ptr<Label>> m_inputToLabels;
    std::vector<std::unique_ptr<DropdownButton>> m_inputToDropdowns;

    std::vector<std::unique_ptr<visage::TextEditor>> m_outputNames;
    std::vector<std::unique_ptr<Label>> m_outputToLabels;
    std::vector<std::unique_ptr<DropdownButton>> m_outputToDropdowns;

    std::unique_ptr<LevelMeter> m_inputMeter;
    std::unique_ptr<LevelMeter> m_outputMeter;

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

auto MainWindow::configureMeters(const unsigned int inputs, const unsigned int outputs, std::function<std::span<const float>()> onTimerCallbackInput, std::function<std::span<const float>()> onTimerCallbackOutput) const -> void {
    m_mainWindowImplementation->configureMeters(inputs, outputs, std::move(onTimerCallbackInput), std::move(onTimerCallbackOutput));
}

auto MainWindow::configurePolling(const std::chrono::milliseconds interval, std::function<void()> onTimer) const -> void {
    m_mainWindowImplementation->configurePolling(interval, std::move(onTimer));
}

auto MainWindow::updateRecordingToggle(const bool isOn) const -> void {
    m_mainWindowImplementation->updateRecordingToggle(isOn);
}

auto MainWindow::addInputRow(std::string_view inputName, std::function<void(std::string)> onTextChange,
        std::function<std::vector<MenuItem>()> onInputMenuOpen, std::function<bool(unsigned int, std::string_view)> onInputSelection,
        std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) const -> void {

    m_mainWindowImplementation->addInputRow(inputName, std::move(onTextChange), std::move(onInputMenuOpen), std::move(onInputSelection),
    std::move(onOutputMenuOpen), std::move(onOutputSelection));
}

    auto MainWindow::addOutputRow(std::string_view outputName, std::function<void(std::string)> onTextChange,
                std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) const -> void {
    m_mainWindowImplementation->addOutputRow(outputName, std::move(onTextChange), std::move(onOutputMenuOpen), std::move(onOutputSelection));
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

auto MainWindow::clearInputs() const -> void {
    m_mainWindowImplementation->clearInputs();
}

auto MainWindow::clearOutputs() const -> void {
    m_mainWindowImplementation->clearOutputs();
}

auto MainWindow::clearMeters() const -> void {
    m_mainWindowImplementation->clearMeters();
}

MainWindow::MainWindowImplementation::MainWindowImplementation()
 :  m_applicationWindow {},
    m_titleBar { "Muesli Radio", colors::BackgroundColor },
    m_recordingButton { "Start recording", "Stop recording" },
    m_settingsButton { "Settings" },
    m_inputTitleBar { "Inputs" },
    m_outputTitleBar { "Outputs" },
    m_meteringTitleBar { "Metering" },
    m_inputNames { std::vector<std::unique_ptr<visage::TextEditor>> {} },
    m_inputFromLabels { std::vector<std::unique_ptr<Label>> {} },
    m_inputFromDropdowns { std::vector<std::unique_ptr<DropdownButton>> {} },
    m_inputToLabels { std::vector<std::unique_ptr<Label>> {} },
    m_inputToDropdowns { std::vector<std::unique_ptr<DropdownButton>> {} },
    m_outputNames { std::vector<std::unique_ptr<visage::TextEditor>> {} },
    m_outputToLabels { std::vector<std::unique_ptr<Label>> {} },
    m_outputToDropdowns { std::vector<std::unique_ptr<DropdownButton>> {} },
    m_inputMeter { std::make_unique<LevelMeter>(0, nullptr, true) },
    m_outputMeter { std::make_unique<LevelMeter>(0, nullptr, false) },
    m_toastStack { m_applicationWindow, PADDING, 0.f } {

    // Visage draws the minimize, maximize and close buttons, and the title bar shows the name
    m_applicationWindow.setWindowDecoration(visage::Window::Decoration::Client);
    m_applicationWindow.addChild(m_titleBar);

    m_applicationWindow.addChild(m_recordingButton);
    m_applicationWindow.addChild(m_settingsButton);

    m_applicationWindow.addChild(m_inputTitleBar);
    m_applicationWindow.addChild(m_outputTitleBar);
    m_applicationWindow.addChild(m_meteringTitleBar);

    m_applicationWindow.addChild(m_inputMeter.get());
    m_applicationWindow.addChild(m_outputMeter.get());

    m_applicationWindow.onResize() = [&] () {
        closeLists();
        resize();
    };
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

auto MainWindow::MainWindowImplementation::configureMeters(const unsigned int inputs, const unsigned int outputs, std::function<std::span<const float>()> onTimerCallbackInput, std::function<std::span<const float>()> onTimerCallbackOutput) -> void {
    if (m_inputMeter != nullptr)
        m_applicationWindow.removeChild(m_inputMeter.get());

    m_inputMeter = std::make_unique<LevelMeter>(inputs, std::move(onTimerCallbackInput), true);
    m_applicationWindow.addChild(m_inputMeter.get());

    if (m_outputMeter != nullptr)
        m_applicationWindow.removeChild(m_outputMeter.get());

    m_outputMeter = std::make_unique<LevelMeter>(outputs, std::move(onTimerCallbackOutput), false);
    m_applicationWindow.addChild(m_outputMeter.get());

    resize();
}

auto MainWindow::MainWindowImplementation::configurePolling(const std::chrono::milliseconds interval, std::function<void()> onTimer) -> void {
    m_pollingTimer.onTimerCallback().add(std::move(onTimer));
    m_pollingTimer.startTimer(static_cast<int>(interval.count()));
}

auto MainWindow::MainWindowImplementation::updateRecordingToggle(const bool isOn) -> void {
    m_recordingButton.toggleState(isOn, false);
}

auto MainWindow::MainWindowImplementation::addInputRow(std::string_view inputName, std::function<void(std::string)> onTextChange,
    std::function<std::vector<MenuItem>()> onInputMenuOpen, std::function<bool(unsigned int, std::string_view)> onInputSelection,
    std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) -> void {
    auto name { std::make_unique<visage::TextEditor>() };
    name->setFont(visage::Font(25.0f * 0.5f, fonts::jetbrainsMonoRegular));
    name->setText(inputName.data());
    name->onTextChange().add([name_ptr = name.get(), cb = std::move(onTextChange)] () {
        cb(name_ptr->text().toUtf8());
    });

    m_applicationWindow.addChild(name.get());
    m_inputNames.push_back(std::move(name));

    auto fromLabel { std::make_unique<Label>("In:") };
    m_applicationWindow.addChild(fromLabel.get());
    m_inputFromLabels.push_back(std::move(fromLabel));

    auto fromDrop { std::make_unique<DropdownButton>("...") };
    fromDrop->onMenuOpen(std::move(onInputMenuOpen));
    fromDrop->onSelection(std::move(onInputSelection));
    m_applicationWindow.addChild(fromDrop.get());
    m_inputFromDropdowns.push_back(std::move(fromDrop));

    auto toLabel { std::make_unique<Label>("To:") };
    m_applicationWindow.addChild(toLabel.get());
    m_inputToLabels.push_back(std::move(toLabel));

    auto toDrop { std::make_unique<DropdownButton>("...") };
    toDrop->onMenuOpen(std::move(onOutputMenuOpen));
    toDrop->onSelection(std::move(onOutputSelection));
    m_applicationWindow.addChild(toDrop.get());
    m_inputToDropdowns.push_back(std::move(toDrop));

    resize();
}

auto MainWindow::MainWindowImplementation::addOutputRow(std::string_view outputName, std::function<void(std::string)> onTextChange,
                std::function<std::vector<MenuItem>()> onOutputMenuOpen, std::function<bool(unsigned int, std::string_view)> onOutputSelection) -> void {
    auto name { std::make_unique<visage::TextEditor>() };
    name->setFont(visage::Font(25.0f * 0.5f, fonts::jetbrainsMonoRegular));
    name->setText(outputName.data());
    name->onTextChange().add([name_ptr = name.get(), cb = std::move(onTextChange)] () {
        cb(name_ptr->text().toUtf8());
    });

    m_applicationWindow.addChild(name.get());
    m_outputNames.push_back(std::move(name));

    auto label { std::make_unique<Label>("Out:") };
    m_applicationWindow.addChild(label.get());
    m_outputToLabels.push_back(std::move(label));

    auto drop { std::make_unique<DropdownButton>("...") };
    drop->onMenuOpen(std::move(onOutputMenuOpen));
    drop->onSelection(std::move(onOutputSelection));
    m_applicationWindow.addChild(drop.get());
    m_outputToDropdowns.push_back(std::move(drop));

    resize();
}

auto MainWindow::MainWindowImplementation::enableControls(const bool enabled, const bool allowRecordingButton) -> void {
    m_settingsButton.enabled(enabled);

    if (allowRecordingButton)
        m_recordingButton.enabled(true);
    else
        m_recordingButton.enabled(enabled);

    auto enableTextEditor { [enabled] (visage::TextEditor* const editor) {
        editor->setActive(enabled);

        // Invert 'enabled' so it ignores mouse events ONLY when disabled
        editor->setIgnoresMouseEvents(!enabled, true);

        if (!enabled) {
            editor->deselect();
            editor->setBackgroundColorId(colors::ComponentBackgroundDisabled);
        } else {
            editor->setBackgroundColorId(visage::TextEditor::TextEditorBackground);
        }

        editor->resized();
    } };

    for (auto& nameEditor : m_inputNames) {
        if (nameEditor)
            enableTextEditor(nameEditor.get());
    }

    for (auto& fromDropdown : m_inputFromDropdowns) {
        if (fromDropdown)
            fromDropdown->enabled(enabled);
    }
    for (auto& toDropdown : m_inputToDropdowns) {
        if (toDropdown)
            toDropdown->enabled(enabled);
    }

    for (auto& nameEditor : m_outputNames) {
        if (nameEditor)
            enableTextEditor(nameEditor.get());
    }
    for (auto& toDropdown : m_outputToDropdowns) {
        if (toDropdown)
            toDropdown->enabled(enabled);
    }

    resize();
}

auto MainWindow::MainWindowImplementation::enableRecordingToggle(const bool enabled) -> void {
    m_recordingButton.enabled(enabled);
}

auto MainWindow::MainWindowImplementation::closeLists() const -> void {
    for (const auto* dropdowns : { &m_inputFromDropdowns, &m_inputToDropdowns, &m_outputToDropdowns }) {
        for (const auto& dropdown : *dropdowns)
            dropdown->closePopup();
    }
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
    constexpr float dropdownH { 35.0f };
    constexpr float verticalGap { 5.0f };
    constexpr float topButtonW { 180.0f };

    m_titleBar.setBounds(0, 0, totalW, titleH);

    // The recording toggle and the settings, in the top right corner
    constexpr float topRowY { titleH + PADDING };
    m_settingsButton.setBounds(totalW - PADDING - topButtonW, topRowY, topButtonW, dropdownH);
    m_recordingButton.setBounds(m_settingsButton.x() - PADDING - topButtonW, topRowY, topButtonW, dropdownH);

    constexpr float ioSectionY { topRowY + dropdownH + (PADDING * 2) };
    const float thirdColW { totalW / 3.0f };

    m_inputTitleBar.setBounds(0, ioSectionY, thirdColW, titleH);
    m_outputTitleBar.setBounds(thirdColW, ioSectionY, thirdColW, titleH);
    m_meteringTitleBar.setBounds(thirdColW * 2.0f, ioSectionY, thirdColW, titleH);

    constexpr float ioContentY { ioSectionY + titleH + PADDING };

    const float meterColumnX { thirdColW * 2.0f };
    const float halfMeterAreaW { (thirdColW - (PADDING * 2.0f)) / 2.0f };

    auto getMeterHeight = [](const size_t channels) {
        const size_t safeChannels { std::max<size_t>(2, channels) };
        constexpr float barH { 12.0f };
        constexpr float pad { 1.0f };
        return (static_cast<float>(safeChannels) * barH) + ((static_cast<float>(safeChannels) + 1.0f) * pad);
    };

    if (m_inputMeter != nullptr) {
        const float inMeterH { getMeterHeight(m_inputMeter->channelCount()) };
        m_inputMeter->setBounds(meterColumnX + PADDING, ioContentY, halfMeterAreaW, inMeterH);
    }

    if (m_outputMeter != nullptr) {
        const float outMeterH { getMeterHeight(m_outputMeter->channelCount()) };
        m_outputMeter->setBounds(meterColumnX + PADDING + halfMeterAreaW, ioContentY, halfMeterAreaW, outMeterH);
    }

    constexpr float mixerStartY { ioContentY };
    const float rowW { thirdColW - (PADDING * 2.0f) };
    constexpr float rowH { 30.0f };
    constexpr float sectionSpacing { 8.0f };
    constexpr float innerGap { 2.0f };
    constexpr float labelW { 35.0f };

    const float inputSharedComponentW { (rowW - (labelW * 2.0f) - (sectionSpacing * 2.0f) - (innerGap * 2.0f)) / 3.0f };

    for (size_t i { 0 }; i < m_inputNames.size(); ++i) {
        const float y { mixerStartY + (static_cast<float>(i) * (rowH + verticalGap)) };
        float x { PADDING };

        m_inputNames[i]->setBounds(x, y, inputSharedComponentW + 40.0f, rowH);
        x += inputSharedComponentW + 40.0f + sectionSpacing;
        m_inputFromLabels[i]->setBounds(x, y, labelW, rowH);
        x += labelW + innerGap;
        m_inputFromDropdowns[i]->setBounds(x, y, inputSharedComponentW - 20.0f, rowH);
        x += inputSharedComponentW - 20.0f + sectionSpacing;
        m_inputToLabels[i]->setBounds(x, y, labelW, rowH);
        x += labelW + innerGap;
        m_inputToDropdowns[i]->setBounds(x, y, inputSharedComponentW - 20.0f, rowH);
    }

    for (size_t i { 0 }; i < m_outputNames.size(); ++i) {
        const float y { mixerStartY + (static_cast<float>(i) * (rowH + verticalGap)) };
        float x { thirdColW + PADDING };

        m_outputNames[i]->setBounds(x, y, inputSharedComponentW + 40.0f, rowH);
        x += inputSharedComponentW + 40.0f + sectionSpacing;
        m_outputToLabels[i]->setBounds(x, y, labelW, rowH);
        x += labelW + innerGap;
        m_outputToDropdowns[i]->setBounds(x, y, inputSharedComponentW - 20.0f, rowH);
    }

    m_toastStack.layout();
}

auto MainWindow::MainWindowImplementation::clearInputs() -> void {
    for (auto& nameEditor : m_inputNames) {
        m_applicationWindow.removeChild(nameEditor.get());
    }
    m_inputNames.clear();

    for (auto& fromLabel : m_inputFromLabels) {
        m_applicationWindow.removeChild(fromLabel.get());
    }
    m_inputFromLabels.clear();

    for (auto& fromDropdown : m_inputFromDropdowns) {
        // Its list first: an open one would outlive the dropdown it points back to
        fromDropdown->reset();
        m_applicationWindow.removeChild(fromDropdown.get());
    }
    m_inputFromDropdowns.clear();

    for (auto& toLabel : m_inputToLabels) {
        m_applicationWindow.removeChild(toLabel.get());
    }
    m_inputToLabels.clear();

    for (auto& toDropdown : m_inputToDropdowns) {
        toDropdown->reset();
        m_applicationWindow.removeChild(toDropdown.get());
    }
    m_inputToDropdowns.clear();

    resize();
}

auto MainWindow::MainWindowImplementation::clearOutputs() -> void {
    for (auto& nameEditor : m_outputNames) {
        m_applicationWindow.removeChild(nameEditor.get());
    }
    m_outputNames.clear();

    for (auto& toLabel : m_outputToLabels) {
        m_applicationWindow.removeChild(toLabel.get());
    }
    m_outputToLabels.clear();

    for (auto& toDropdown : m_outputToDropdowns) {
        // Its list first: an open one would outlive the dropdown it points back to
        toDropdown->reset();
        m_applicationWindow.removeChild(toDropdown.get());
    }
    m_outputToDropdowns.clear();

    resize();
}

auto MainWindow::MainWindowImplementation::clearMeters() -> void {
    if (m_inputMeter)
        m_applicationWindow.removeChild(*m_inputMeter);

    m_inputMeter.reset();

    if (m_outputMeter)
        m_applicationWindow.removeChild(*m_outputMeter);

    m_outputMeter.reset();

    resize();
}

}