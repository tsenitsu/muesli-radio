export module ui_manager;

import std;

import main_window;
import audio_device;
import app_controller;
import channel_routing;

namespace managers {

struct InputRowState {
    std::optional<unsigned int> fromRoutingIndex;
    std::optional<unsigned int> toRoutingIndex;
};

export class UiManager final {
public:
    // Reaches the managers only through appController. Without one, the window shows why, with its controls disabled
    explicit UiManager(std::expected<AppController*, std::string>&& appController);
    auto run() const -> void;

private:
    auto setupDriverDropdown(std::pair<int, std::string> defaultDriver) -> void;
    auto setupSampleRateDropdown() -> void;
    auto setupDeviceDropdowns() -> void;
    auto setupBufferLengthDropdown() -> void;
    auto setupOpenDevicesButton() -> void;
    auto setupSampleFormatDropdown() -> void;
    auto setupRecordingToggle() const -> void;
    auto setupSelectFolderButton() -> void;
    auto setupLoopbackToggle() -> void;
    // Every POLL_INTERVAL, the controller reacts to the managers' events, and the window shows what it did
    auto setupEventPolling() -> void;

    // The rows and meters of the open devices, from scratch: a stream that opens starts the mixer's strips over, with nothing routed
    auto showDevices() -> void;
    // Removes them once the devices closed by themselves. The selections stay, to open the devices again
    auto hideDevices() -> void;
    auto showReaction(const Reaction& reaction) -> void;
    auto addInputRows() -> void;
    auto addOutputRows() const -> void;
    [[nodiscard]] auto canPairDevices(std::optional<unsigned int> inputIndex, std::optional<unsigned int> outputIndex) const -> bool;

    static constexpr std::chrono::milliseconds POLL_INTERVAL { 100 };

    AppController* m_appController;
    std::vector<audio_engine::audio_device::AudioDeviceSummary> m_inputAudioDeviceSummaryList;
    std::vector<audio_engine::audio_device::AudioDeviceSummary> m_outputAudioDeviceSummaryList;
    std::optional<unsigned int> m_selectedSampleRateIndex;
    std::optional<unsigned int> m_selectedInputDeviceIndex;
    std::optional<unsigned int> m_selectedOutputDeviceIndex;
    std::optional<unsigned int> m_selectedBufferLengthIndex;
    std::optional<unsigned int> m_selectedSampleFormatIndex;
    std::filesystem::path m_selectedFolder;
    std::vector<float> m_inputLevels;
    std::vector<float> m_outputLevels;
    std::vector<InputRowState> m_inputRowStates;
    std::vector<std::unique_ptr<audio_engine::audio_mixer::ChannelRouting>> m_inputRoutingList;
    std::vector<std::unique_ptr<audio_engine::audio_mixer::ChannelRouting>> m_outputRoutingList;
    bool m_loopbackToggleOn;
    std::unique_ptr<ui::components::MainWindow> m_mainWindow;
};

export [[nodiscard]] auto makeUiManager(std::expected<AppController*, std::string>&& appController) -> std::unique_ptr<UiManager>;

}