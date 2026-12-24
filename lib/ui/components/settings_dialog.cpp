module;
#include <visage/app.h>
module settings_dialog;

import std;

import title_bar;
import colors;
import label;
import list_box;
import toggle_button;
import button;
import fonts;
import folder_picker;
import native_window;
import toast_stack;

namespace ui::components {

namespace {

// What a dropdown shows until its page shows its selection
constexpr std::string_view NO_SELECTION { "..." };
// The client decoration's title bar, which drags the window
constexpr float TITLE_H { 30.f };
constexpr float LIST_W { 200.f };
constexpr float PADDING { 20.f };
// The sizes and positions of a page's rows are multiples of 4: at any multiple of 25% these are whole pixels, which makes all
// the rows look the same
constexpr float GAP { 8.f };
constexpr float ROW_H { 36.f };
constexpr float ROW_PITCH { ROW_H + GAP };
constexpr float LABEL_W { 160.f };
constexpr float LABEL_H { 25.f };
constexpr float CHECKBOX_SIZE { 24.f };
constexpr float BUTTON_W { 120.f };
constexpr float CHECKBOX_LABEL_GAP { 6.f };
constexpr float LOOPBACK_LABEL_W { 75.f };
// On the audio page, the loopback toggle's row, as tall as a label, above the output device dropdown: further from the input
// device dropdown than from the output device one, which it belongs to
constexpr float LOOPBACK_Y { (2.f * ROW_PITCH) + ROW_H + PADDING };
constexpr float OUTPUT_DEVICE_Y { LOOPBACK_Y + LABEL_H + 7.f };
// The output device list shows this many devices, and the buffer length list this many lengths, the engine's five: both
// scroll through any others
constexpr float VISIBLE_DEVICE_ROWS { 6.f };
constexpr float VISIBLE_BUFFER_LENGTH_ROWS { 5.f };
// Wide enough for long device names and paths
constexpr float DIALOG_W { 1100.f };
// Down to whichever list ends lower: the output device dropdown's or the buffer length dropdown's, each right under its dropdown
constexpr float DIALOG_H { TITLE_H + PADDING
                           + std::max(OUTPUT_DEVICE_Y + ROW_H + (VISIBLE_DEVICE_ROWS * LIST_ROW_HEIGHT),
                                      OUTPUT_DEVICE_Y + ROW_PITCH + ROW_H + (VISIBLE_BUFFER_LENGTH_ROWS * LIST_ROW_HEIGHT))
                           + PADDING };
// At most this share of the screen, in percent, for small screens
constexpr float MAX_SCREEN_SHARE { 95.f };
// The smallest size where nothing overlaps: names get shorter, and the lists show fewer rows
constexpr float MIN_DIALOG_W { 700.f };
constexpr float MIN_DIALOG_H { 384.f };
// On macOS the window's own buttons sit at the top left, over the list: its rows start below them
#if defined(__APPLE__)
constexpr float LIST_TOP_INSET { TITLE_H };
#else
constexpr float LIST_TOP_INSET { 0.f };
#endif

}

class SettingsDialog::SettingsDialogImplementation final {
public:
    SettingsDialogImplementation();

    auto show() -> void;
    auto hide() -> void;
    [[nodiscard]] auto dropdown(SettingsDropdown which) -> DropdownButton&;
    auto showOutputFolder(std::string_view path) -> void;
    auto postToast(std::string_view message) -> void;

    visage::ApplicationWindow m_applicationWindow;
    ToggleButton m_loopbackToggle;
    Button m_selectFolderButton;
    std::function<bool(SettingsPage)> m_onApply;

private:
    auto showPage(SettingsPage page) -> void;
    auto resize() -> void;
    // The path, cut at its start to fit its label
    auto fitOutputFolder() -> void;
    // An open list keeps the size and place it opened with
    auto closeLists() -> void;

    TitleBar m_titleBar;
    ListBox m_pageList;
    visage::Frame m_audioPage;
    visage::Frame m_recordingPage;
    Label m_driverLabel;
    DropdownButton m_driverDropdown;
    Label m_sampleRateLabel;
    DropdownButton m_sampleRateDropdown;
    Label m_inputDeviceLabel;
    DropdownButton m_inputDeviceDropdown;
    Label m_outputDeviceLabel;
    DropdownButton m_outputDeviceDropdown;
    Label m_loopbackLabel;
    Label m_bufferLengthLabel;
    DropdownButton m_bufferLengthDropdown;
    Label m_sampleFormatLabel;
    DropdownButton m_sampleFormatDropdown;
    Label m_outputFolderLabel;
    Label m_outputFolderPathLabel;
    Button m_cancelButton;
    Button m_applyButton;
    ToastStack m_toastStack;
    SettingsPage m_page;
    std::string m_outputFolderPath;
};

SettingsDialog::SettingsDialog()
 :  m_settingsDialogImplementation { std::make_unique<SettingsDialogImplementation>() } {}

SettingsDialog::~SettingsDialog() = default;

auto SettingsDialog::show() const -> void {
    m_settingsDialogImplementation->show();
}

auto SettingsDialog::hide() const -> void {
    m_settingsDialogImplementation->hide();
}

auto SettingsDialog::onVisibilityChange(std::function<void(bool)> callback) const -> void {
    m_settingsDialogImplementation->m_applicationWindow.onShow() += [callback] { callback(true); };
    m_settingsDialogImplementation->m_applicationWindow.onHide() += [callback] { callback(false); };
}

auto SettingsDialog::onApply(std::function<bool(SettingsPage)> callback) const -> void {
    m_settingsDialogImplementation->m_onApply = std::move(callback);
}

auto SettingsDialog::configureDropdown(const SettingsDropdown dropdown, std::function<std::vector<MenuItem>()> onMenuOpen,
                                       std::function<bool(unsigned int, std::string_view)> onSelection) const -> void {
    auto& button { m_settingsDialogImplementation->dropdown(dropdown) };
    button.onMenuOpen(std::move(onMenuOpen));
    button.onSelection(std::move(onSelection));
}

auto SettingsDialog::showSelection(const SettingsDropdown dropdown, const MenuItem& item) const -> void {
    auto& button { m_settingsDialogImplementation->dropdown(dropdown) };
    button.selectedId(item.id);
    button.text(item.label);
}

auto SettingsDialog::configureLoopbackToggle(std::function<bool(bool)> onToggle) const -> void {
    m_settingsDialogImplementation->m_loopbackToggle.onToggle(std::move(onToggle));
}

auto SettingsDialog::showLoopback(const bool isOn) const -> void {
    m_settingsDialogImplementation->m_loopbackToggle.toggleState(isOn, false);
}

auto SettingsDialog::configureSelectFolderButton(std::function<void()> onClick) const -> void {
    m_settingsDialogImplementation->m_selectFolderButton.onClick(std::move(onClick));
}

auto SettingsDialog::pickFolder() const -> std::expected<std::optional<std::filesystem::path>, std::string> {
    return makeFolderPicker().and_then([this](const std::unique_ptr<FolderPicker>& picker) {
        return picker->pick(m_settingsDialogImplementation->m_applicationWindow.window());
    });
}

auto SettingsDialog::showOutputFolder(std::string_view path) const -> void {
    m_settingsDialogImplementation->showOutputFolder(path);
}

auto SettingsDialog::postToast(std::string_view message) const -> void {
    m_settingsDialogImplementation->postToast(message);
}

SettingsDialog::SettingsDialogImplementation::SettingsDialogImplementation()
 :  m_applicationWindow {},
    m_loopbackToggle { "", "\xE2\x9C\x93" },
    m_selectFolderButton { "Select" },
    m_onApply { nullptr },
    m_titleBar { "Settings", colors::BackgroundColor },
    m_pageList { std::vector<std::string> { "Audio", "Recording" }, LIST_TOP_INSET },
    m_audioPage {},
    m_recordingPage {},
    m_driverLabel { "Audio driver:" },
    m_driverDropdown { NO_SELECTION },
    m_sampleRateLabel { "Sample rate:" },
    m_sampleRateDropdown { NO_SELECTION },
    m_inputDeviceLabel { "Input device:" },
    m_inputDeviceDropdown { NO_SELECTION },
    m_outputDeviceLabel { "Output device:" },
    m_outputDeviceDropdown { NO_SELECTION },
    m_loopbackLabel { "Loopback" },
    m_bufferLengthLabel { "Buffer length:" },
    m_bufferLengthDropdown { NO_SELECTION },
    m_sampleFormatLabel { "Sample format:" },
    m_sampleFormatDropdown { NO_SELECTION },
    m_outputFolderLabel { "Output folder:" },
    m_outputFolderPathLabel { "" },
    m_cancelButton { "Cancel" },
    m_applyButton { "Apply" },
    // Above Cancel and Apply
    m_toastStack { m_applicationWindow, PADDING, ROW_H + GAP },
    m_page { SettingsPage::Audio },
    m_outputFolderPath {} {

    m_applicationWindow.setWindowDecoration(visage::Window::Decoration::Client);
    m_applicationWindow.setTitle("Settings");
    // Visage keeps the maximize button and the resizable border, so the layout follows any size
    m_applicationWindow.setMinimumDimensions(MIN_DIALOG_W, MIN_DIALOG_H);

    m_applicationWindow.addChild(m_titleBar);
    m_applicationWindow.addChild(m_pageList);
    m_applicationWindow.addChild(m_audioPage);
    m_applicationWindow.addChild(m_recordingPage);
    m_applicationWindow.addChild(m_cancelButton);
    m_applicationWindow.addChild(m_applyButton);

    m_audioPage.addChild(m_driverLabel);
    m_audioPage.addChild(m_driverDropdown);
    m_audioPage.addChild(m_sampleRateLabel);
    m_audioPage.addChild(m_sampleRateDropdown);
    m_audioPage.addChild(m_inputDeviceLabel);
    m_audioPage.addChild(m_inputDeviceDropdown);
    m_audioPage.addChild(m_outputDeviceLabel);
    m_audioPage.addChild(m_outputDeviceDropdown);
    m_audioPage.addChild(m_loopbackLabel);
    m_audioPage.addChild(m_loopbackToggle);
    m_audioPage.addChild(m_bufferLengthLabel);
    m_audioPage.addChild(m_bufferLengthDropdown);

    m_recordingPage.addChild(m_sampleFormatLabel);
    m_recordingPage.addChild(m_sampleFormatDropdown);
    m_recordingPage.addChild(m_outputFolderLabel);
    m_recordingPage.addChild(m_outputFolderPathLabel);
    m_recordingPage.addChild(m_selectFolderButton);

    m_pageList.onSelection([this](const std::size_t item) { showPage(static_cast<SettingsPage>(item)); });
    m_cancelButton.onClick([this] { hide(); });
    m_applyButton.onClick([this] {
        if (m_onApply and m_onApply(m_page))
            hide();
    });

    m_applicationWindow.onResize() += [this] {
        closeLists();
        resize();
    };
    m_applicationWindow.onDraw() += [this](visage::Canvas& canvas) {
        canvas.setColor(colors::BackgroundColor);
        canvas.fill(0, 0, m_applicationWindow.width(), m_applicationWindow.height());
    };

    // A list left open would show again with the dialog, and so would the button that closed it, still hovered where the window
    // closes without telling it that the mouse left
    m_applicationWindow.onHide() += [this] {
        closeLists();
        m_cancelButton.reset();
        m_applyButton.reset();
    };

    showPage(SettingsPage::Audio);
}

auto SettingsDialog::SettingsDialogImplementation::show() -> void {
    // Open already, or minimized, which macOS doesn't count as showing: brought to the front as it is. Shown again, it would take
    // its first size back
    if (const auto* window { m_applicationWindow.window() }; window != nullptr and not window->isClosed()) {
        bringToFront(*window);
        return;
    }

    using visage::Dimension;
    m_applicationWindow.show(Dimension::min(Dimension::logicalPixels(DIALOG_W), Dimension::widthPercent(MAX_SCREEN_SHARE)),
                             Dimension::min(Dimension::logicalPixels(DIALOG_H), Dimension::heightPercent(MAX_SCREEN_SHARE)));

    // Each time, as each time it opens a new native window. Visage leaves none when it fails to open one
    if (const auto* window { m_applicationWindow.window() }; window != nullptr)
        hideSystemTitle(*window);
}

auto SettingsDialog::SettingsDialogImplementation::hide() -> void {
    // Closed rather than hidden, as its close button does: Visage draws nothing in a hidden window, so showing it again would
    // show its last frame for a moment, while a new window is drawn before it shows. Once closed, closing it again would tell
    // that it closed a second time
    if (m_applicationWindow.isShowing())
        m_applicationWindow.close();
}

auto SettingsDialog::SettingsDialogImplementation::dropdown(const SettingsDropdown which) -> DropdownButton& {
    switch (which) {
        case SettingsDropdown::AudioDriver:  return m_driverDropdown;
        case SettingsDropdown::SampleRate:   return m_sampleRateDropdown;
        case SettingsDropdown::InputDevice:  return m_inputDeviceDropdown;
        case SettingsDropdown::OutputDevice: return m_outputDeviceDropdown;
        case SettingsDropdown::BufferLength: return m_bufferLengthDropdown;
        case SettingsDropdown::SampleFormat: return m_sampleFormatDropdown;
    }

    std::unreachable();
}

auto SettingsDialog::SettingsDialogImplementation::showOutputFolder(std::string_view path) -> void {
    m_outputFolderPath = path;
    fitOutputFolder();
}

auto SettingsDialog::SettingsDialogImplementation::postToast(std::string_view message) -> void {
    m_toastStack.post(message);
}

auto SettingsDialog::SettingsDialogImplementation::showPage(const SettingsPage page) -> void {
    m_page = page;
    m_audioPage.setVisible(page == SettingsPage::Audio);
    m_recordingPage.setVisible(page == SettingsPage::Recording);
}

auto SettingsDialog::SettingsDialogImplementation::resize() -> void {
    const float windowW { m_applicationWindow.width() };
    const float windowH { m_applicationWindow.height() };

    if (windowW <= 0.f or windowH <= 0.f)
        return;

    // The list takes the whole left side, the title bar what is right of it
    m_pageList.setBounds(0.f, 0.f, LIST_W, windowH);
    m_titleBar.setBounds(LIST_W, 0.f, windowW - LIST_W, TITLE_H);

    // Apply in the bottom right corner, Cancel on its left
    const float buttonsY { windowH - PADDING - ROW_H };
    m_applyButton.setBounds(windowW - PADDING - BUTTON_W, buttonsY, BUTTON_W, ROW_H);
    m_cancelButton.setBounds(m_applyButton.x() - GAP - BUTTON_W, buttonsY, BUTTON_W, ROW_H);

    // The pages, right of the list and above the buttons
    constexpr float pageX { LIST_W + PADDING };
    constexpr float pageY { TITLE_H + PADDING };
    const float pageW { windowW - pageX - PADDING };
    m_audioPage.setBounds(pageX, pageY, pageW, buttonsY - PADDING - pageY);
    m_recordingPage.setBounds(pageX, pageY, pageW, buttonsY - PADDING - pageY);

    // A row of a page, from rowY: its label, then its control, both centered on the row
    const float controlW { pageW - LABEL_W - GAP };
    const auto layoutRow { [](const float rowY, visage::Frame& label, visage::Frame& control, const float controlWidth, const float controlHeight) {
        label.setBounds(0.f, rowY + ((ROW_H - LABEL_H) * 0.5f), LABEL_W, LABEL_H);
        control.setBounds(LABEL_W + GAP, rowY + ((ROW_H - controlHeight) * 0.5f), controlWidth, controlHeight);
    } };

    layoutRow(0.f, m_driverLabel, m_driverDropdown, controlW, ROW_H);
    layoutRow(ROW_PITCH, m_sampleRateLabel, m_sampleRateDropdown, controlW, ROW_H);
    layoutRow(2.f * ROW_PITCH, m_inputDeviceLabel, m_inputDeviceDropdown, controlW, ROW_H);

    // The loopback checkbox and its label, above the output device dropdown and ending with it
    m_loopbackLabel.setBounds(pageW - LOOPBACK_LABEL_W, LOOPBACK_Y, LOOPBACK_LABEL_W, LABEL_H);
    m_loopbackToggle.setBounds(m_loopbackLabel.x() - CHECKBOX_LABEL_GAP - CHECKBOX_SIZE, LOOPBACK_Y + ((LABEL_H - CHECKBOX_SIZE) * 0.5f),
                               CHECKBOX_SIZE, CHECKBOX_SIZE);

    layoutRow(OUTPUT_DEVICE_Y, m_outputDeviceLabel, m_outputDeviceDropdown, controlW, ROW_H);
    layoutRow(OUTPUT_DEVICE_Y + ROW_PITCH, m_bufferLengthLabel, m_bufferLengthDropdown, controlW, ROW_H);

    layoutRow(0.f, m_sampleFormatLabel, m_sampleFormatDropdown, controlW, ROW_H);
    // The Select button ends with the sample format dropdown, and the path takes the room left of it
    layoutRow(ROW_PITCH, m_outputFolderLabel, m_outputFolderPathLabel, controlW - GAP - BUTTON_W, LABEL_H);
    m_selectFolderButton.setBounds(pageW - BUTTON_W, ROW_PITCH, BUTTON_W, ROW_H);
    fitOutputFolder();

    m_toastStack.layout();
}

auto SettingsDialog::SettingsDialogImplementation::fitOutputFolder() -> void {
    const visage::Font font { LABEL_H / 2.f, fonts::jetbrainsMonoRegular, m_applicationWindow.dpiScale() };
    m_outputFolderPathLabel.text(fitStart(m_outputFolderPath, font, m_outputFolderPathLabel.width()));
}

auto SettingsDialog::SettingsDialogImplementation::closeLists() -> void {
    m_driverDropdown.closePopup();
    m_sampleRateDropdown.closePopup();
    m_inputDeviceDropdown.closePopup();
    m_outputDeviceDropdown.closePopup();
    m_bufferLengthDropdown.closePopup();
    m_sampleFormatDropdown.closePopup();
}

}
