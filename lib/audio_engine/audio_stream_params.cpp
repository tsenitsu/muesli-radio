module audio_stream_params;

namespace audio_engine::audio_stream_params {

DeviceSelection::DeviceSelection(audio_device::DeviceId deviceId,
                                 const audio_device::ChannelCount_t channelCount)
 :  m_deviceId { std::move(deviceId) },
    m_channelCount { channelCount }
{}

AudioStreamParams::AudioStreamParams(const audio_device::SampleRate_t sampleRate,
                        const audio_format::AudioFormat format,
                        const BufferLength_t bufferLength,
                        const PeriodSize_t periodSize,
                        std::optional<DeviceSelection> input,
                        std::optional<DeviceSelection> output,
                        std::optional<DeviceSelection> loopback)
 :  m_sampleRate { sampleRate },
    m_format { format },
    m_bufferLength { bufferLength },
    m_periodSize { periodSize },
    m_input { std::move(input) },
    m_output { std::move(output) },
    m_loopback { std::move(loopback) }
{}

auto AudioStreamParams::type() const noexcept -> AudioStreamType {
    if (m_loopback.has_value())
        return AudioStreamType::Loopback;

    if (m_input.has_value())
        return m_output.has_value() ? AudioStreamType::Duplex : AudioStreamType::Input;

    return AudioStreamType::Output;
}

auto AudioStreamParams::inputChannelCount() const noexcept -> audio_device::ChannelCount_t {
    if (m_input.has_value())
        return m_input->m_channelCount;

    return 0;
}

auto AudioStreamParams::outputChannelCount() const noexcept -> audio_device::ChannelCount_t {
    if (m_output.has_value())
        return m_output->m_channelCount;

    if (m_loopback.has_value())
        return m_loopback->m_channelCount;

    return 0;
}

auto makeAudioStreamParams(const audio_device::SampleRate_t sampleRate,
                    const audio_format::AudioFormat format,
                    const BufferLength_t bufferLength,
                    const PeriodSize_t periodSize,
                    const std::optional<DeviceSelection>& input,
                    const std::optional<DeviceSelection>& output,
                    const std::optional<DeviceSelection>& loopback) -> std::expected<std::unique_ptr<AudioStreamParams>, std::string> {

    if (sampleRate < 44100)
        return std::unexpected { std::string { "Invalid sample rate" } };

    if (format != audio_format::AudioFormat::Float32)
        return std::unexpected { std::string { "Invalid format" } };

    if (bufferLength < 32)
        return std::unexpected { std::string { "Invalid buffer length" } };

    if (periodSize < 3)
        return std::unexpected { std::string { "Invalid period size" } };

    // Loopback captures a playback device and needs its own ma_device,
    // so it can't be combined with input or output.
    if (loopback.has_value()) {
        if (input.has_value() or output.has_value())
            return std::unexpected { std::string { "Loopback cannot be combined with input or output" } };

        if (loopback->m_channelCount == 0)
            return std::unexpected { std::string { "Invalid number of loopback channels" } };

        return std::make_unique<AudioStreamParams>(sampleRate, format, bufferLength, periodSize,
                                                   std::nullopt, std::nullopt, loopback);
    }

    if (input.has_value() and input->m_channelCount == 0)
        return std::unexpected { std::string { "Invalid number of input channels" } };

    if (output.has_value() and output->m_channelCount == 0)
        return std::unexpected { std::string { "Invalid number of output channels" } };

    if (not input.has_value() and not output.has_value())
        return std::unexpected { std::string { "No devices provided" } };

    // An input, an output, or both for a duplex stream
    return std::make_unique<AudioStreamParams>(sampleRate, format, bufferLength, periodSize,
                                               input, output, std::nullopt);
}

auto toString(const AudioStreamParams& audioStreamParams) -> std::string {
    auto params { std::format("Sample rate: {}\n", audioStreamParams.m_sampleRate) };

    params.append(std::format("Format: {}", audio_format::toString(audioStreamParams.m_format).value()));
    params.append(std::format("\nBuffer length: {}\n", audioStreamParams.m_bufferLength));
    params.append(std::format("\nPeriod size: {}\n", audioStreamParams.m_periodSize));

    if (audioStreamParams.m_input.has_value())
        params.append(std::format("Number of input channels: {}\n", audioStreamParams.m_input->m_channelCount));

    if (audioStreamParams.m_output.has_value())
        params.append(std::format("Number of output channels: {}\n", audioStreamParams.m_output->m_channelCount));

    if (audioStreamParams.m_loopback.has_value())
        params.append(std::format("Number of loopback channels: {}\n", audioStreamParams.m_loopback->m_channelCount));

    return params;
}

}