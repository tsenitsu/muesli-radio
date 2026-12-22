export module mixer_section;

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

// The main window's mixer: a row per input channel and per output pair, with their routing, and the meters of the open devices
export class MixerSection final {
public:
    MixerSection(AppController& appController, const ui::components::MainWindow& mainWindow);

    // The rows and meters of the devices just opened, from scratch: a stream that opens starts the mixer's strips over, with nothing routed
    auto show(audio_engine::audio_device::ChannelCount_t inputChannels, audio_engine::audio_device::ChannelCount_t outputChannels) -> void;
    // Removes them once the devices closed
    auto hide() -> void;

private:
    auto addInputRows() -> void;
    auto addOutputRows() const -> void;

    AppController& m_appController;
    const ui::components::MainWindow& m_mainWindow;
    std::vector<float> m_inputLevels;
    std::vector<float> m_outputLevels;
    std::vector<InputRowState> m_inputRowStates;
    std::vector<std::unique_ptr<audio_engine::audio_mixer::ChannelRouting>> m_inputRoutingList;
    std::vector<std::unique_ptr<audio_engine::audio_mixer::ChannelRouting>> m_outputRoutingList;
};

}
