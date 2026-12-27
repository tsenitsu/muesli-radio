export module audio_settings_manager;

import std;

import main_window;
import settings_dialog;
import audio_device;
import audio_driver;
import app_controller;
import mixer_section_manager;

namespace managers {

// What the Audio page selects: the first sample rate and buffer length until others are chosen. Devices by name and channels,
// so that a selection stays right when the list of devices changes
struct AudioSelection final {
    unsigned int m_sampleRateIndex { 0 };
    std::optional<audio_engine::audio_device::AudioDeviceSummary> m_inputDevice { std::nullopt };
    std::optional<audio_engine::audio_device::AudioDeviceSummary> m_outputDevice { std::nullopt };
    unsigned int m_bufferLengthIndex { 0 };
    bool m_loopback { false };

    auto operator==(const AudioSelection&) const -> bool = default;
};

// The settings dialog's Audio page. Its selections wait for Apply, which opens the devices, except the driver: the other
// selections depend on it, so it changes at once
export class AudioSettingsManager final {
public:
    AudioSettingsManager(AppController& appController, audio_engine::audio_driver::AudioDriver audioDriver,
                         const ui::components::MainWindow& mainWindow, const ui::components::SettingsDialog& settingsDialog,
                         MixerSectionManager& mixerSectionManager);

    // Opens the devices selected, unless they are open already. Returns whether they are, after telling the user why not
    [[nodiscard]] auto apply() -> bool;
    // Back to the selections last applied
    auto revert() -> void;

private:
    auto setupDriverDropdown(audio_engine::audio_driver::AudioDriver audioDriver) -> void;
    auto setupSampleRateDropdown() -> void;
    auto setupDeviceDropdowns() -> void;
    auto setupBufferLengthDropdown() -> void;
    auto setupLoopbackToggle() -> void;
    // Keeps the devices listed, with "No device" first, or the previous list after telling the user why
    auto listDevices(std::expected<std::vector<audio_engine::audio_device::AudioDeviceSummary>, std::string> listed,
                     std::vector<audio_engine::audio_device::AudioDeviceSummary>& devices) -> void;
    // Shows the pending selections
    auto display() const -> void;
    // Returns false, after telling the user, when the input and output devices can not be used together
    [[nodiscard]] auto canPairDevices(const std::optional<audio_engine::audio_device::AudioDeviceSummary>& input,
                                      const std::optional<audio_engine::audio_device::AudioDeviceSummary>& output) const -> bool;

    AppController& m_appController;
    const ui::components::MainWindow& m_mainWindow;
    const ui::components::SettingsDialog& m_settingsDialog;
    MixerSectionManager& m_mixerSectionManager;
    // The devices their menus listed last
    std::vector<audio_engine::audio_device::AudioDeviceSummary> m_inputDevices;
    std::vector<audio_engine::audio_device::AudioDeviceSummary> m_outputDevices;
    AudioSelection m_pending;
    AudioSelection m_applied;
};

}
