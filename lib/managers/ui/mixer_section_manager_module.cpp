export module mixer_section_manager;

import std;

import main_window;
import audio_device;
import app_controller;
import channel_routing;

namespace managers {

// Where an input strip's routing is in the lists. It starts on "No audio", the first of each
struct InputStripState {
    unsigned int fromRoutingIndex { 0 };
    unsigned int toRoutingIndex { 0 };
};

// The main window's mixer: a strip per input channel, then one per output pair, with their routing and the meter of the device
// channels they are routed to
export class MixerSectionManager final {
public:
    MixerSectionManager(AppController& appController, const ui::components::MainWindow& mainWindow);

    // The strips of the devices just opened, from scratch: a stream that opens starts the mixer's strips over, with nothing routed
    auto show(audio_engine::audio_device::ChannelCount_t inputChannels, audio_engine::audio_device::ChannelCount_t outputChannels) -> void;
    // Removes them once the devices closed
    auto hide() -> void;

private:
    auto addInputStrips() -> void;
    auto addOutputStrips() -> void;

    AppController& m_appController;
    const ui::components::MainWindow& m_mainWindow;
    std::vector<float> m_inputLevels;
    std::vector<float> m_outputLevels;
    // What each strip's meter shows, the inputs' first: the levels above of the channels it is routed to
    std::vector<std::span<const float>> m_stripLevels;
    std::vector<InputStripState> m_inputStripStates;
    std::vector<std::unique_ptr<audio_engine::audio_mixer::ChannelRouting>> m_inputRoutingList;
    std::vector<std::unique_ptr<audio_engine::audio_mixer::ChannelRouting>> m_outputRoutingList;
};

}
