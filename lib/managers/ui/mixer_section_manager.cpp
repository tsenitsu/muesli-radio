module mixer_section_manager;

import dropdown;

namespace managers {

using RoutingList = std::vector<std::unique_ptr<audio_engine::audio_mixer::ChannelRouting>>;

// What the meter of a strip routed to no channel shows: one bar for an input, two for an output, both empty
constexpr std::array<float, 1> UNROUTED_INPUT_LEVELS { 0.f };
constexpr std::array<float, 2> UNROUTED_OUTPUT_LEVELS { 0.f, 0.f };

auto makeRoutingItems(const RoutingList& routingList) -> std::vector<ui::components::MenuItem> {
    std::vector<ui::components::MenuItem> items;
    items.reserve(routingList.size());
    unsigned int id { 0 };
    std::ranges::transform(routingList, std::back_inserter(items), [&id](const auto& routing) {
        return ui::components::MenuItem { id++, toString(*routing) };
    });
    return items;
}

// The levels of the channels of a routing, among those of their device
auto routedLevels(const audio_engine::audio_mixer::ChannelRouting& routing, const std::span<const float> deviceLevels,
                  const std::span<const float> unroutedLevels) -> std::span<const float> {
    if (not routing.m_leftMono.has_value())
        return unroutedLevels;

    return deviceLevels.subspan(routing.m_leftMono.value(), routing.isStereo() ? 2 : 1);
}

MixerSectionManager::MixerSectionManager(AppController& appController, const ui::components::MainWindow& mainWindow)
 :  m_appController { appController },
    m_mainWindow { mainWindow },
    m_inputLevels {},
    m_outputLevels {},
    m_stripLevels {},
    m_inputStripStates {},
    m_inputRoutingList {},
    m_outputRoutingList {} {

    m_mainWindow.configureMeters([this]() -> std::span<const std::span<const float>> {
        m_appController.inputLevels(m_inputLevels);
        m_appController.outputLevels(m_outputLevels);
        return m_stripLevels;
    });
}

auto MixerSectionManager::show(const audio_engine::audio_device::ChannelCount_t inputChannels,
                               const audio_engine::audio_device::ChannelCount_t outputChannels) -> void {
    hide();

    m_inputLevels.assign(inputChannels, 0.f);
    m_outputLevels.assign(outputChannels, 0.f);
    m_inputStripStates.assign(inputChannels, InputStripState {});
    m_inputRoutingList = audio_engine::audio_mixer::makeRoutingList(static_cast<audio_engine::audio_mixer::Routing_t>(inputChannels));
    m_outputRoutingList = audio_engine::audio_mixer::makeStereoRoutingList(static_cast<audio_engine::audio_mixer::Routing_t>(outputChannels));

    addInputStrips();
    addOutputStrips();
}

auto MixerSectionManager::hide() -> void {
    m_mainWindow.clearMixer();

    m_inputLevels.clear();
    m_outputLevels.clear();
    m_stripLevels.clear();
    m_inputStripStates.clear();
    m_inputRoutingList.clear();
    m_outputRoutingList.clear();
}

auto MixerSectionManager::addInputStrips() -> void {
    for (std::size_t i { 0 }; i < m_inputLevels.size(); ++i) {
        m_stripLevels.emplace_back(UNROUTED_INPUT_LEVELS);
        m_mainWindow.addInputStrip(
            m_appController.inputChannelName(
                static_cast<audio_engine::audio_device::ChannelCount_t>(i)),
            [this, i](std::string channelName) {
                m_appController.inputChannelName(
                    std::move(channelName),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
            },
            [this] { return makeRoutingItems(m_inputRoutingList); },
            [this, i](unsigned int id, std::string_view) {
                m_inputStripStates[i].fromRoutingIndex = id;
                m_stripLevels[i] = routedLevels(*m_inputRoutingList[id], m_inputLevels, UNROUTED_INPUT_LEVELS);
                m_appController.inputChannelRouting(
                    std::make_pair(
                        *m_inputRoutingList[id],
                        *m_outputRoutingList[m_inputStripStates[i].toRoutingIndex]),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
                return true;
            },
            [this] { return makeRoutingItems(m_outputRoutingList); },
            [this, i](unsigned int id, std::string_view) {
                m_inputStripStates[i].toRoutingIndex = id;
                m_appController.inputChannelRouting(
                    std::make_pair(
                        *m_inputRoutingList[m_inputStripStates[i].fromRoutingIndex],
                        *m_outputRoutingList[id]),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
                return true;
            });
    }
}

auto MixerSectionManager::addOutputStrips() -> void {
    for (std::size_t i { 0 }; i < m_outputLevels.size() / 2; ++i) {
        m_stripLevels.emplace_back(UNROUTED_OUTPUT_LEVELS);
        m_mainWindow.addOutputStrip(
            m_appController.outputChannelName(
                static_cast<audio_engine::audio_device::ChannelCount_t>(i)),
            [this, i](std::string channelName) {
                m_appController.outputChannelName(
                    std::move(channelName),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
            },
            [this] { return makeRoutingItems(m_outputRoutingList); },
            [this, i](unsigned int id, std::string_view) {
                m_stripLevels[m_inputLevels.size() + i] = routedLevels(*m_outputRoutingList[id], m_outputLevels, UNROUTED_OUTPUT_LEVELS);
                m_appController.outputChannelRouting(
                    *m_outputRoutingList[id],
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
                return true;
            });
    }
}

}
