export module audio_mixer;

import std;

import audio_channel;
import channel_routing;
import audio_device;
import audio_buffer;

namespace audio_engine::audio_mixer {

export template <typename T>
class AudioMixer {
public:
    AudioMixer(const audio_device::ChannelCount_t inputChannelCount, const audio_device::ChannelCount_t outputChannelCount)
     :  m_inputChannels {},
        m_outputChannels {} {
        std::ranges::generate_n(std::back_inserter(m_inputChannels), inputChannelCount, [] () { return makeMixerChannel<T>(); });
        std::ranges::generate_n(std::back_inserter(m_outputChannels), outputChannelCount, [] () { return makeMixerChannel<T>(); });

        reset();
    }

    virtual ~AudioMixer() = default;

    // Every channel back to how the constructor made it: its default name, unity gain, no routing and no effect
    auto reset() -> void {
        for (audio_device::ChannelCount_t channel { 0 }; channel < m_inputChannels.size(); ++channel) {
            m_inputChannels[channel]->reset(std::format("Input channel {}", channel));
        }

        for (audio_device::ChannelCount_t channel { 0 }; channel < m_outputChannels.size(); ++channel) {
            m_outputChannels[channel]->reset(std::format("Output channel {}", channel));
        }
    }

    auto inputName(std::string_view channelName, const audio_device::ChannelCount_t channel) -> void { if (not mixerChannelExists(channel, m_inputChannels)) { return; } m_inputChannels[channel]->name(channelName); }
    [[nodiscard]] auto inputName(const audio_device::ChannelCount_t channel) const -> std::string { return mixerChannelExists(channel, m_inputChannels)? m_inputChannels[channel]->name(): std::string { "" }; }

    auto outputName(std::string_view channelName, const audio_device::ChannelCount_t channel) -> void { if (not mixerChannelExists(channel, m_outputChannels)) { return; } m_outputChannels[channel]->name(channelName); }
    [[nodiscard]] auto outputName(const audio_device::ChannelCount_t channel) const -> std::string { return mixerChannelExists(channel, m_outputChannels)? m_outputChannels[channel]->name(): std::string { "" }; }

    auto inputGain(const T gain, const audio_device::ChannelCount_t channel) -> void { if (not mixerChannelExists(channel, m_inputChannels)) { return; } m_inputChannels[channel]->gain(gain); }
    [[nodiscard]] auto inputGain(const audio_device::ChannelCount_t channel) const -> T { return mixerChannelExists(channel, m_inputChannels)? m_inputChannels[channel]->gain() : T {}; }

    auto outputGain(const T gain, const audio_device::ChannelCount_t channel) -> void { if (not mixerChannelExists(channel, m_outputChannels)) { return; } m_outputChannels[channel]->gain(gain); }
    [[nodiscard]] auto outputGain(const audio_device::ChannelCount_t channel) const -> T { return mixerChannelExists(channel, m_outputChannels)? m_outputChannels[channel]->gain() : T {}; }

    // We assume routing has been validated by makeChannelRouting(). The output routing is stereo or none, never mono
    auto inputRouting(const std::pair<ChannelRouting, ChannelRouting>& routing, const audio_device::ChannelCount_t channel) -> void { if (not mixerChannelExists(channel, m_inputChannels) or routing.second.isMono()) { return; } m_inputChannels[channel]->routing(routing); }
    [[nodiscard]] auto inputRouting(const audio_device::ChannelCount_t channel) const -> std::pair<ChannelRouting, ChannelRouting> { return mixerChannelExists(channel, m_inputChannels)? m_inputChannels[channel]->routing() : std::make_pair(ChannelRouting {}, ChannelRouting {}); }

    // outputRouting is stereo or none, never mono
    auto outputRouting(const ChannelRouting& routing, const audio_device::ChannelCount_t channel) -> void { if (not mixerChannelExists(channel, m_outputChannels) or routing.isMono()) { return; } m_outputChannels[channel]->routing(std::make_pair(ChannelRouting {}, routing)); }
    [[nodiscard]] auto outputRouting(const audio_device::ChannelCount_t channel) const -> ChannelRouting { return mixerChannelExists(channel, m_outputChannels)? m_outputChannels[channel]->routing().second : ChannelRouting {}; }

    // See MixerChannel::insertEffect() and removeEffect()
    [[nodiscard]] auto insertInputEffect(std::unique_ptr<AudioEffect<T>>&& effect, const audio_device::ChannelCount_t channel) -> std::expected<std::size_t, std::string> { if (not mixerChannelExists(channel, m_inputChannels)) { return std::unexpected { std::format("There is no input channel {}", channel) }; } return m_inputChannels[channel]->insertEffect(std::move(effect)); }
    auto removeInputEffect(const std::size_t slot, const audio_device::ChannelCount_t channel) -> void { if (not mixerChannelExists(channel, m_inputChannels)) { return; } m_inputChannels[channel]->removeEffect(slot); }

    [[nodiscard]] auto insertOutputEffect(std::unique_ptr<AudioEffect<T>>&& effect, const audio_device::ChannelCount_t channel) -> std::expected<std::size_t, std::string> { if (not mixerChannelExists(channel, m_outputChannels)) { return std::unexpected { std::format("There is no output channel {}", channel) }; } return m_outputChannels[channel]->insertEffect(std::move(effect)); }
    auto removeOutputEffect(const std::size_t slot, const audio_device::ChannelCount_t channel) -> void { if (not mixerChannelExists(channel, m_outputChannels)) { return; } m_outputChannels[channel]->removeEffect(slot); }

    auto processInput(const audio_buffer::ReadOnlyAudioBufferView<T>& input, const audio_buffer::AudioBufferView<T>& processed, const audio_device::ChannelCount_t channel) {
        if (not mixerChannelExists(channel, m_inputChannels)) { return; } m_inputChannels[channel]->process(input, processed);
    }

    auto processOutput(const audio_buffer::ReadOnlyAudioBufferView<T>& input, const audio_buffer::AudioBufferView<T>& processed, const audio_device::ChannelCount_t channel) {
        if (not mixerChannelExists(channel, m_outputChannels)) { return; } m_outputChannels[channel]->process(input, processed);
    }

    static auto mix(const audio_buffer::ReadOnlyAudioBufferView<T>& input, const audio_buffer::AudioBufferView<T>& output) -> void {
        const bool inputIsStereo { not input.m_right.empty() };
        const bool outputIsStereo { not output.m_right.empty() };

        // Both stereo
        if (inputIsStereo and outputIsStereo) {
            std::ranges::transform(input.m_leftMono, output.m_leftMono, output.m_leftMono.begin(), std::plus {});
            std::ranges::transform(input.m_right, output.m_right, output.m_right.begin(), std::plus {});
        // Stereo input and mono output
        } else if (inputIsStereo and not outputIsStereo) {
            // The average of left and right, added to what the output already holds
            for (auto&& [left, right, mono] : std::views::zip(input.m_leftMono, input.m_right, output.m_leftMono)) {
                mono += (left + right) / T { 2 };
            }
        // Mono input and stereo output
        } else if (not inputIsStereo and outputIsStereo) {
            std::ranges::transform(input.m_leftMono, output.m_leftMono, output.m_leftMono.begin(), std::plus {});
            std::ranges::transform(input.m_leftMono, output.m_right, output.m_right.begin(), std::plus {});
        // Both mono
        } else {
            std::ranges::transform(input.m_leftMono, output.m_leftMono, output.m_leftMono.begin(), std::plus {});
        }
    }

protected:
    [[nodiscard]] auto mixerChannelExists(const audio_device::ChannelCount_t channel, const std::vector<std::unique_ptr<MixerChannel<T>>>& channelList) const -> bool {
        return channel < std::ranges::size(channelList)? true : false;
    }

    std::vector<std::unique_ptr<MixerChannel<T>>> m_inputChannels;
    std::vector<std::unique_ptr<MixerChannel<T>>> m_outputChannels;
};

export template <typename T>
[[nodiscard]] auto makeAudioMixer(const audio_device::ChannelCount_t inputChannelCount, const audio_device::ChannelCount_t outputChannelCount) -> std::expected<std::unique_ptr<AudioMixer<T>>, std::string> {
    if (inputChannelCount == 0 and outputChannelCount == 0) {
        return std::unexpected { std::string { "Mixer must have at least one input or output channel" } };
    }

    return std::make_unique<AudioMixer<T>>(inputChannelCount, outputChannelCount);
}

}