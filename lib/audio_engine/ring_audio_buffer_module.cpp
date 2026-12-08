module;
#include <miniaudio.h>
export module ring_audio_buffer;

import std;

import audio_device;
import audio_stream_params;
import audio_buffer;

namespace audio_engine::ring_audio_buffer {

// RingAudioBuffer is always interleaved
export template <typename T> requires std::is_arithmetic_v<T> and (not std::same_as<T, bool>)
class RingAudioBuffer final {
public:
    RingAudioBuffer(const audio_device::ChannelCount_t channelCount, const audio_stream_params::BufferLength_t bufferLength)
      : m_rb {},
        m_channels { channelCount },
        m_droppedFrames { 0 }
    {
        constexpr auto format = getAudioFormat();
        const auto maFormat = audio_format::toMaFormat(format).value();

        ma_audio_ring_buffer_config bufferConfig { ma_audio_ring_buffer_config_init(maFormat, channelCount, 0, bufferLength) };
        bufferConfig.pBuffer = nullptr;
        bufferConfig.pAllocationCallbacks = nullptr;

        if (ma_audio_ring_buffer_init(&bufferConfig, &m_rb) != MA_SUCCESS) {
            throw std::runtime_error("Unable to initialize ring buffer");
        }
    }

    ~RingAudioBuffer() {
        ma_audio_ring_buffer_uninit(&m_rb);
    }

    RingAudioBuffer(const RingAudioBuffer&) = delete;
    RingAudioBuffer& operator=(const RingAudioBuffer&) = delete;
    RingAudioBuffer(RingAudioBuffer&&) = delete;
    RingAudioBuffer& operator=(RingAudioBuffer&&) = delete;

    // All or nothing: writes the whole buffer when it fits, otherwise writes nothing, adds its frames to droppedFrames()
    // and returns false
    template <typename G> requires std::same_as<T, G>
    [[nodiscard]] auto enqueue(const audio_buffer::AudioBuffer<G>& buffer) -> bool {
        return isAudioBufferCompatible(buffer.numberOfChannels()) and enqueue(buffer, 0);
    }

    // For the audio callback: writes channels [firstChannel, firstChannel + numberOfChannels()) of buffer, all or nothing
    // as enqueue() above. Writes nothing and returns false when buffer doesn't have those channels
    template <typename G> requires std::same_as<T, G>
    [[nodiscard]] auto enqueue(const audio_buffer::AudioBuffer<G>& buffer, const audio_device::ChannelCount_t firstChannel) -> bool {
        if (m_channels > buffer.numberOfChannels() or firstChannel > buffer.numberOfChannels() - m_channels) {
            return false;
        }

        const auto totalFrames { buffer.bufferLength() };

        if (totalFrames == 0) {
            return true;
        }

        void* writePtr { nullptr };

        // miniaudio maps one contiguous block, clamped to the free space, and on unmap copies whatever
        // runs past the end of the ring to its start: when the buffer fits, one map covers all of it
        const auto framesMapped { ma_audio_ring_buffer_map_produce(&m_rb, totalFrames, &writePtr) };

        if (framesMapped != totalFrames) {
            // Not enough free space: commit nothing, as ma_audio_ring_buffer_write_pcm_frames does
            ma_audio_ring_buffer_unmap_produce(&m_rb, 0);
            m_droppedFrames.fetch_add(totalFrames, std::memory_order_relaxed);
            return false;
        }

        // Interleaved, as the ring holds its frames
        const std::span samples { static_cast<G*>(writePtr), std::size_t { totalFrames } * m_channels };

        for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < m_channels; ++channel) {
            const auto source { buffer.view(firstChannel + channel).m_leftMono };

            for (auto frame { std::size_t { 0 } }; frame < source.size(); ++frame) {
                samples[frame * m_channels + channel] = source[frame];
            }
        }

        ma_audio_ring_buffer_unmap_produce(&m_rb, totalFrames);

        return true;
    }

    // Reads everything in the ring and resizes buffer to fit: not for the audio callback
    template <typename G> requires std::same_as<T, G>
    [[nodiscard]] auto dequeue(audio_buffer::AudioBuffer<G>& buffer) -> bool {
        auto availableFrames { audio_stream_params::BufferLength_t { 0 } };

        if (ma_audio_ring_buffer_get_length_in_pcm_frames(&m_rb, &availableFrames) != MA_SUCCESS) {
            return false;
        }

        if (availableFrames == 0) {
            buffer.resize(m_channels, audio_stream_params::BufferLength_t { 0 });
            return true;
        }

        // Pre‑size the output buffer
        buffer.resize(m_channels, availableFrames);

        auto remaining { availableFrames };
        auto offset { audio_stream_params::BufferLength_t { 0 } };

        while (remaining > 0) {
            void* readPtr { nullptr };
            const auto framesToRead { remaining };

            auto framesMapped { ma_audio_ring_buffer_map_consume(&m_rb, framesToRead, &readPtr) };
            if (framesMapped == 0) {
                return false;  // unexpected – we already know there is data
            }

            buffer.copyFromRawBuffer(static_cast<const G*>(readPtr), buffer.numberOfChannels(),
                                     framesMapped, true, offset);

            ma_audio_ring_buffer_unmap_consume(&m_rb, framesMapped);

            remaining -= framesMapped;
            offset    += framesMapped;
        }

        return true;
    }

    // For the audio callback: reads up to frames frames (samples per channel) into the start of buffer without
    // resizing it. When the ring holds fewer, the rest of the requested frames are set to silence.
    // Returns the number of frames read from the ring
    template <typename G> requires std::same_as<T, G>
    [[nodiscard]] auto dequeue(audio_buffer::AudioBuffer<G>& buffer, const audio_stream_params::BufferLength_t frames) -> audio_stream_params::BufferLength_t {
        if (not isAudioBufferCompatible(buffer.numberOfChannels())) {
            return 0;
        }

        // Never more than the buffer can hold
        const auto framesToRead { std::min(frames, buffer.bufferLength()) };

        void* readPtr { nullptr };

        // miniaudio maps one contiguous block, clamped to what the ring holds, even across the end of the ring
        const auto framesRead { ma_audio_ring_buffer_map_consume(&m_rb, framesToRead, &readPtr) };

        if (framesRead > 0) {
            buffer.copyFromRawBuffer(static_cast<const G*>(readPtr), buffer.numberOfChannels(), framesRead, true);
        }

        ma_audio_ring_buffer_unmap_consume(&m_rb, framesRead);

        // Silence for the frames the ring could not provide
        for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < m_channels; ++channel) {
            std::ranges::fill(buffer.view(channel).m_leftMono.subspan(framesRead, framesToRead - framesRead), static_cast<G>(0));
        }

        return framesRead;
    }

    auto reset() -> void {
        ma_uint32 available {};

        while (ma_audio_ring_buffer_get_length_in_pcm_frames(&m_rb, &available) == MA_SUCCESS && available > 0) {
            void* discardPtr { nullptr };

            const ma_uint32 framesToDiscard { available };
            const ma_uint32 framesMapped { ma_audio_ring_buffer_map_consume(&m_rb, framesToDiscard, &discardPtr) };

            if (framesMapped == 0) {
                break; // should not happen if available > 0
            }

            ma_audio_ring_buffer_unmap_consume(&m_rb, framesMapped);
        }
    }

    [[nodiscard]] auto numberOfChannels() const -> audio_device::ChannelCount_t {
        return m_channels;
    }

    // The frames enqueue() dropped since the ring was made, because the reader fell behind and left no room.
    // Any thread may read it
    [[nodiscard]] auto droppedFrames() const -> std::size_t {
        return m_droppedFrames.load(std::memory_order_relaxed);
    }

protected:
    [[nodiscard]] static constexpr auto getAudioFormat() -> audio_format::AudioFormat {
        if constexpr (std::is_integral_v<T>) {
            if constexpr (std::is_unsigned_v<T>) {
                if constexpr (sizeof(T) == 1) {
                    return audio_format::AudioFormat::UnsignedInt8;
                } else {
                    static_assert(sizeof(T) == 1, "Only 8-bit unsigned integers supported");
                }
            } else {
                if constexpr (sizeof(T) == 2) {
                    return audio_format::AudioFormat::SignedInt16;
                } else if constexpr (sizeof(T) == 3) {
                    return audio_format::AudioFormat::SignedInt24;
                } else if constexpr (sizeof(T) == 4) {
                    return audio_format::AudioFormat::SignedInt32;
                } else {
                    static_assert(sizeof(T) == 2 or sizeof(T) == 3 or sizeof(T) == 4, "8-bit signed integers are not supported");
                }
            }
        } else {
            if constexpr (sizeof(T) == 4) {
                return audio_format::AudioFormat::Float32;
            } else {
                static_assert(sizeof(T) == 4, "Only 32-bit floats supported");
            }
        }

        std::unreachable();
    }

    [[nodiscard]] auto isAudioBufferCompatible(const audio_device::ChannelCount_t numberOfChannels) const -> bool {
        return m_channels == numberOfChannels;
    }

private:
    ma_audio_ring_buffer m_rb;
    audio_device::ChannelCount_t m_channels;
    // Only a count, which publishes no other data: relaxed
    std::atomic<std::size_t> m_droppedFrames;
};

export template <typename T>
[[nodiscard]] auto makeRingAudioBuffer(const audio_device::ChannelCount_t channelCount, const audio_stream_params::BufferLength_t bufferLength) -> std::expected<std::unique_ptr<RingAudioBuffer<T>>, std::string> {
    try {
        return std::make_unique<RingAudioBuffer<T>>(channelCount, bufferLength);
    } catch (const std::exception& ex) {
        return std::unexpected { std::string { ex.what() } };
    }
}

}