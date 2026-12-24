module mixer_section;

import dropdown;

namespace managers {

using RoutingList = std::vector<std::unique_ptr<audio_engine::audio_mixer::ChannelRouting>>;

auto makeRoutingItems(const RoutingList& routingList) -> std::vector<ui::components::MenuItem> {
    std::vector<ui::components::MenuItem> items;
    items.reserve(routingList.size());
    unsigned int id { 0 };
    std::ranges::transform(routingList, std::back_inserter(items), [&id](const auto& routing) {
        return ui::components::MenuItem { id++, toString(*routing) };
    });
    return items;
}

MixerSection::MixerSection(AppController& appController, const ui::components::MainWindow& mainWindow)
 :  m_appController { appController },
    m_mainWindow { mainWindow },
    m_inputLevels {},
    m_outputLevels {},
    m_inputRowStates {},
    m_inputRoutingList {},
    m_outputRoutingList {} {}

auto MixerSection::show(const audio_engine::audio_device::ChannelCount_t inputChannels,
                        const audio_engine::audio_device::ChannelCount_t outputChannels) -> void {
    hide();

    m_inputLevels.assign(inputChannels, 0.f);
    m_outputLevels.assign(outputChannels, 0.f);
    m_inputRowStates.assign(inputChannels, InputRowState {});
    m_inputRoutingList = audio_engine::audio_mixer::makeRoutingList(static_cast<audio_engine::audio_mixer::Routing_t>(inputChannels));
    m_outputRoutingList = audio_engine::audio_mixer::makeStereoRoutingList(static_cast<audio_engine::audio_mixer::Routing_t>(outputChannels));

    m_mainWindow.configureMeters(
        inputChannels,
        outputChannels,
        [this]() -> std::span<const float> {
            m_appController.inputLevels(m_inputLevels);
            return m_inputLevels;
        },
        [this]() -> std::span<const float> {
            m_appController.outputLevels(m_outputLevels);
            return m_outputLevels;
        });

    addInputRows();
    addOutputRows();
}

auto MixerSection::hide() -> void {
    m_mainWindow.clearInputs();
    m_mainWindow.clearOutputs();
    m_mainWindow.clearMeters();

    m_inputLevels.clear();
    m_outputLevels.clear();
    m_inputRowStates.clear();
    m_inputRoutingList.clear();
    m_outputRoutingList.clear();
}

auto MixerSection::addInputRows() -> void {
    for (std::size_t i { 0 }; i < m_inputLevels.size(); ++i) {
        m_mainWindow.addInputRow(
            m_appController.inputChannelName(
                static_cast<audio_engine::audio_device::ChannelCount_t>(i)),
            [this, i](std::string channelName) {
                m_appController.inputChannelName(
                    std::move(channelName),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
            },
            [this] { return makeRoutingItems(m_inputRoutingList); },
            [this, i](unsigned int id, std::string_view) {
                m_inputRowStates[i].fromRoutingIndex = id;
                const auto& toRouting {
                    m_inputRowStates[i].toRoutingIndex.has_value()
                        ? *m_outputRoutingList[m_inputRowStates[i].toRoutingIndex.value()]
                        : *m_outputRoutingList.front()
                };
                m_appController.inputChannelRouting(
                    std::make_pair(*m_inputRoutingList[id], toRouting),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
                return true;
            },
            [this] { return makeRoutingItems(m_outputRoutingList); },
            [this, i](unsigned int id, std::string_view) {
                m_inputRowStates[i].toRoutingIndex = id;
                if (not m_inputRowStates[i].fromRoutingIndex.has_value()) return true; // from not yet selected
                m_appController.inputChannelRouting(
                    std::make_pair(
                        *m_inputRoutingList[m_inputRowStates[i].fromRoutingIndex.value()],
                        *m_outputRoutingList[id]),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
                return true;
            });
    }
}

auto MixerSection::addOutputRows() const -> void {
    for (std::size_t i { 0 }; i < m_outputLevels.size() / 2; ++i) {
        m_mainWindow.addOutputRow(
            m_appController.outputChannelName(
                static_cast<audio_engine::audio_device::ChannelCount_t>(i)),
            [this, i](std::string channelName) {
                m_appController.outputChannelName(
                    std::move(channelName),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
            },
            [this] { return makeRoutingItems(m_outputRoutingList); },
            [this, i](unsigned int id, std::string_view) {
                m_appController.outputChannelRouting(
                    *m_outputRoutingList[id],
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
                return true;
            });
    }
}

}
