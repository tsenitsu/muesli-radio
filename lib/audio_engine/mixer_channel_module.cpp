export module audio_channel;

import std;

import channel_routing;
import audio_buffer;
import audio_slots;

namespace audio_engine::audio_mixer {

// The effect slots of every mixer channel, made with it
export constexpr std::size_t MAX_EFFECTS { 8 };

// An effect in a slot of a mixer channel. It runs on the audio thread, so process() must not block, allocate or throw
export template <typename T>
class AudioEffect {
public:
    virtual ~AudioEffect() = default;

    // The channel's audio in place, after its gain: mono, or stereo when audio.m_right isn't empty
    virtual auto process(const audio_buffer::AudioBufferView<T>& audio) -> void = 0;
};

export template <typename T> requires std::atomic<T>::is_always_lock_free and std::atomic<SerializedInputOutputRouting_t>::is_always_lock_free
class MixerChannel final {
public:
    MixerChannel(std::string_view channelName, const T gain, const std::pair<ChannelRouting, ChannelRouting>& routing)
      : m_name { channelName },
        m_gain { gain },
        m_routing { ChannelRoutingSerializer::serializeInputOutput(routing.first, routing.second) } {}

    auto name(std::string_view channelName) -> void {
        m_name = channelName;
    }
    [[nodiscard]] auto name() -> std::string {
        return m_name;
    }

    auto gain(const T gain) -> void { m_gain.store(gain, std::memory_order_relaxed); }
    [[nodiscard]] auto gain() const -> T { return m_gain.load(std::memory_order_relaxed); }

    auto routing(const std::pair<ChannelRouting, ChannelRouting>& routing) -> void {
        // We assume ChannelRouting has been validated by makeChannelRouting()
        m_routing.store(ChannelRoutingSerializer::serializeInputOutput(routing.first, routing.second), std::memory_order_relaxed);
    }
    [[nodiscard]] auto routing() const -> std::pair<ChannelRouting, ChannelRouting> {
        return ChannelRoutingSerializer::deserializeInputOutput(m_routing.load(std::memory_order_relaxed));
    }

    // We assume input and processed have the same buffer length
    auto process(const audio_buffer::ReadOnlyAudioBufferView<T>& input, const audio_buffer::AudioBufferView<T>& processed) -> void {
        auto gain { m_gain.load(std::memory_order_relaxed) };

        if (not input.m_leftMono.empty()) {
            std::ranges::transform(input.m_leftMono, processed.m_leftMono.begin(), [&gain] (T sample) { return gain * sample; });
        }

        if (not input.m_right.empty()) {
            std::ranges::transform(input.m_right, processed.m_right.begin(), [&gain] (T sample) { return gain * sample; });
        }

        // Then the effects, in slot order, on what the gain gave
        m_effects.forEach([&processed] (const std::unique_ptr<AudioEffect<T>>& effect) { effect->process(processed); });
    }

    // From the next block on, effect processes the channel's audio after its gain. Returns its slot, the first free one,
    // which removeEffect() takes: the effects run in slot order. Fails, leaving effect to the caller, when every slot is
    // taken
    [[nodiscard]] auto insertEffect(std::unique_ptr<AudioEffect<T>>&& effect) -> std::expected<std::size_t, std::string> {
        // The audio thread calls what a slot holds
        if (effect == nullptr) {
            return std::unexpected { std::string { "No effect to insert" } };
        }

        const auto slot { m_effects.connect(std::move(effect)) };

        if (not slot.has_value()) {
            return std::unexpected { std::string { "Every effect slot is taken" } };
        }

        return slot.value();
    }

    // Destroys the effect in slot, a number insertEffect() returned, once the audio thread no longer runs it
    auto removeEffect(const std::size_t slot) -> void {
        m_effects.disconnect(slot);
    }

    // Back to how makeMixerChannel() makes a channel, named channelName: unity gain, no routing and no effect. Removing an
    // effect waits for the audio thread to be done with it
    auto reset(std::string_view channelName) -> void {
        name(channelName);
        gain(T { 1 });
        routing(std::make_pair(ChannelRouting {}, ChannelRouting {}));
        m_effects.disconnectAll();
    }

private:
    std::string m_name;
    std::atomic<T> m_gain;
    std::atomic<SerializedInputOutputRouting_t> m_routing;
    // Made with the channel: the audio thread goes through them on every block
    audio_slots::AudioSlots<std::unique_ptr<AudioEffect<T>>> m_effects { MAX_EFFECTS };
};

export template<typename T>
[[nodiscard]] auto makeMixerChannel(std::string_view channelName = "", const T gain = T { 1 }, const std::pair<ChannelRouting, ChannelRouting>& routing = std::make_pair(*makeChannelRouting().value(), *makeChannelRouting().value())) -> std::unique_ptr<MixerChannel<T>> {
    return std::make_unique<MixerChannel<T>>(channelName, gain, routing);
}

}