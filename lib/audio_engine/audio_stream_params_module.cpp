export module audio_stream_params;

import std;
import audio_device;
import audio_format;

namespace audio_engine::audio_stream_params {

export using BufferLength_t = unsigned int;
export using PeriodSize_t = unsigned int;

export constexpr std::array<audio_device::SampleRate_t, 2> ALLOWED_SAMPLE_RATES { 44100, 48000 };
export constexpr std::array<BufferLength_t, 5> ALLOWED_BUFFER_LENGTHS { 1024, 2048, 4096, 8192, 16384 };

export enum class AudioStreamType {
    Input,
    Output,
    Duplex,
    Loopback
};

export struct DeviceSelection {
    DeviceSelection(audio_device::DeviceId deviceId, audio_device::ChannelCount_t channelCount);
    audio_device::DeviceId m_deviceId;
    audio_device::ChannelCount_t m_channelCount;
};

// makeAudioStreamParams() sets a valid combination of devices: an input, an output, both, or a loopback alone
export class AudioStreamParams final {
public:
    AudioStreamParams(audio_device::SampleRate_t sampleRate,
              audio_format::AudioFormat format,
              BufferLength_t bufferLength,
              PeriodSize_t periodSize,
              std::optional<DeviceSelection> input,
              std::optional<DeviceSelection> output,
              std::optional<DeviceSelection> loopback);

    // Follows from the devices that are set: a duplex stream has an input and an output
    [[nodiscard]] auto type() const noexcept -> AudioStreamType;

    // The channels the audio callback gets as its input: none for an output or a loopback stream
    [[nodiscard]] auto inputChannelCount() const noexcept -> audio_device::ChannelCount_t;

    // The channels of the audio callback's output. A loopback stream's captured channels arrive there
    [[nodiscard]] auto outputChannelCount() const noexcept -> audio_device::ChannelCount_t;

    audio_device::SampleRate_t m_sampleRate;
    audio_format::AudioFormat m_format;
    BufferLength_t m_bufferLength;
    PeriodSize_t m_periodSize;
    std::optional<DeviceSelection> m_input;
    std::optional<DeviceSelection> m_output;
    std::optional<DeviceSelection> m_loopback;
};

export [[nodiscard]] auto makeAudioStreamParams(audio_device::SampleRate_t sampleRate,
                audio_format::AudioFormat format,
                BufferLength_t bufferLength,
                PeriodSize_t periodSize,
                const std::optional<DeviceSelection>& input = std::nullopt,
                const std::optional<DeviceSelection>& output = std::nullopt,
                const std::optional<DeviceSelection>& loopback = std::nullopt) -> std::expected<std::unique_ptr<AudioStreamParams>, std::string>;

export [[nodiscard]] auto toString(const AudioStreamParams& audioStreamParams) -> std::string;

}