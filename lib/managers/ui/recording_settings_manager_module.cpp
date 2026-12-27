export module recording_settings_manager;

import std;

import settings_dialog;
import app_controller;

namespace managers {

// What the Recording page selects: the first format until another is chosen
struct RecordingSelection final {
    unsigned int m_formatIndex { 0 };
    std::filesystem::path m_folder {};
};

// The settings dialog's Recording page. Its selections wait for Apply, and recordings use the applied ones
export class RecordingSettingsManager final {
public:
    RecordingSettingsManager(AppController& appController, const ui::components::SettingsDialog& settingsDialog);

    // Makes the selections the ones recordings use
    auto apply() -> void;
    // Back to the selections last applied
    auto revert() -> void;
    // With the selections last applied
    [[nodiscard]] auto startRecording() const -> std::expected<void, std::string>;

private:
    // Shows the pending selections
    auto display() const -> void;

    AppController& m_appController;
    const ui::components::SettingsDialog& m_settingsDialog;
    RecordingSelection m_pending;
    RecordingSelection m_applied;
};

}
