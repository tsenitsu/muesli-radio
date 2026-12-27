export module ui_manager;

import std;

import main_window;
import settings_dialog;
import app_controller;
import mixer_section_manager;
import audio_settings_manager;
import recording_settings_manager;

namespace managers {

export class UiManager final {
public:
    // Reaches the managers only through appController. Without one, the window shows why, with its controls disabled
    explicit UiManager(std::expected<AppController*, std::string>&& appController);
    auto run() const -> void;

private:
    // The settings button opens the dialog, whose pages wait for Apply. Recording waits for the dialog to close
    auto setupSettingsDialog() const -> void;
    auto setupRecordingToggle() const -> void;
    // Every POLL_INTERVAL, the controller reacts to the managers' events, and the window shows what it did
    auto setupEventPolling() -> void;
    auto showReaction(const Reaction& reaction) -> void;

    static constexpr std::chrono::milliseconds POLL_INTERVAL { 100 };

    AppController* m_appController;
    std::unique_ptr<ui::components::MainWindow> m_mainWindow;
    std::unique_ptr<ui::components::SettingsDialog> m_settingsDialog;
    // Made once the controller works: none of them without it
    std::unique_ptr<MixerSectionManager> m_mixerSectionManager;
    std::unique_ptr<AudioSettingsManager> m_audioSettingsManager;
    std::unique_ptr<RecordingSettingsManager> m_recordingSettingsManager;
};

export [[nodiscard]] auto makeUiManager(std::expected<AppController*, std::string>&& appController) -> std::unique_ptr<UiManager>;

}
