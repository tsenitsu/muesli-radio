module audio_engine;

namespace audio_engine {

namespace {

// ASIO drivers are hosted through the ASIO SDK, every other driver comes from miniaudio
auto makeDriverLibraryWrapper(const audio_library_wrapper::LogCallback& logCallback, const audio_driver::AudioDriver audioDriver,
                              audio_library_wrapper::BackendEvents& backendEvents)
                -> std::expected<std::unique_ptr<audio_library_wrapper::AudioLibraryWrapper>, std::string> {
#ifdef _WIN32
    if (audioDriver == audio_driver::AudioDriver::Asio) {
        return audio_library_wrapper::makeAudioLibraryWrapper<audio_library_wrapper::AsioLibraryWrapper>(logCallback, audioDriver, backendEvents);
    }
#endif

    return audio_library_wrapper::makeAudioLibraryWrapper<audio_library_wrapper::MiniaudioLibraryWrapper>(logCallback, audioDriver, backendEvents);
}

// The most channels a stream takes from a device of deviceType. Loopback captures come from output devices
auto maxChannels(const audio_device::AudioDeviceType deviceType) -> audio_device::ChannelCount_t {
    // Not with ?: as GCC's -Wduplicated-branches rejects one between two equal constants, and both are 32
    if (deviceType == audio_device::AudioDeviceType::Input)
        return AudioEngine::MAX_INPUT_CHANNELS;

    return AudioEngine::MAX_OUTPUT_CHANNELS;
}

// The channels a stream takes from device: all of them. A device that takes any number of them gives as many as a stream
// takes of its type
auto deviceChannels(const audio_device::AudioDevice& device) -> audio_device::ChannelCount_t {
    const auto channels { device.m_nativeDataFormats[0].m_maxChannels };
    return channels == audio_device::ANY_CHANNEL_COUNT ? maxChannels(device.m_type) : channels;
}

// How far from zero the samples went, to either side
auto peak(const audio_buffer::AudioStats<float>& stats) -> float {
    return std::max(-stats.min(), stats.max());
}

}

AudioEngine::AudioEngine(const audio_library_wrapper::LogCallback& logCallback,
                         std::unique_ptr<audio_library_wrapper::AudioLibraryWrapper> audioLibraryWrapper,
                         audio_library_wrapper::BackendEvents& backendEvents,
                         std::unique_ptr<audio_mixer::AudioMixer<float>> audioMixer)
 :  m_audioMixer { std::move(audioMixer) },
    m_audioDevices { std::vector<std::unique_ptr<const audio_device::AudioDevice>> {} },
    m_audioStreamParams { nullptr },
    m_processedInputBuffer { nullptr },
    m_buffer { nullptr },
    m_firstOutputChannel { 0 },
    m_inputAudioStats { std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>> {} },
    m_outputAudioStats { std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>> {} },
    m_logCallback { logCallback },
    m_audioCallback { [this] (const audio_buffer::AudioBuffer<float>& inputBuffer, audio_buffer::AudioBuffer<float>& outputBuffer) {
        process(inputBuffer, outputBuffer);
    } },
    m_outputConnections { MAX_OUTPUT_CONNECTIONS },
    m_backendEvents { backendEvents },
    m_audioLibraryWrapper { std::move(audioLibraryWrapper) } {
    std::ranges::generate_n(std::back_inserter(m_inputAudioStats), MAX_INPUT_CHANNELS, [] () { return audio_buffer::makeAudioStats<float>(); });
    std::ranges::generate_n(std::back_inserter(m_outputAudioStats), MAX_OUTPUT_CHANNELS, [] () { return audio_buffer::makeAudioStats<float>(); });
}

auto AudioEngine::audioDriver(const audio_driver::AudioDriver newAudioDriver) -> std::expected<void, std::string> {
    auto audioLibraryWrapper { makeDriverLibraryWrapper(m_logCallback, newAudioDriver, m_backendEvents) };

    if (not audioLibraryWrapper.has_value()) {
        return std::unexpected { audioLibraryWrapper.error() };
    }

    // The previous driver goes, and its stream with it: from here on no callback runs. Its devices go too: a lookup finds none
    // until the new driver's are probed. A stream keeps the ids of its devices, not the devices
    m_audioLibraryWrapper = std::move(audioLibraryWrapper).value();
    m_audioDevices.clear();
    m_outputConnections.disconnectAll();

    return {};
}

auto AudioEngine::probeDevices() -> std::expected<void, std::string> {
    auto audioDevicesResult { m_audioLibraryWrapper->probeDevices() };

    if (not audioDevicesResult.has_value()) {
        return std::unexpected { std::format("Could not probe devices: {}\n", audioDevicesResult.error()) };
    }

    // A stream would take only some of their channels
    std::erase_if(audioDevicesResult.value(), [] (const auto& device) { return deviceChannels(*device) > maxChannels(device->m_type); });

    m_audioDevices.swap(audioDevicesResult.value());
    return {};
}

auto AudioEngine::defaultInputAudioDeviceName() const -> std::expected<std::string, std::string> {
    return getDefaultAudioDevice(audio_device::AudioDeviceType::Input).transform([] (const auto&& deviceItr) {return (*deviceItr)->m_deviceName; });
}

auto AudioEngine::defaultOutputAudioDeviceName() const -> std::expected<std::string, std::string> {
    return getDefaultAudioDevice(audio_device::AudioDeviceType::Output).transform([] (const auto&& deviceItr) {return (*deviceItr)->m_deviceName; });
}

auto AudioEngine::inputAudioDeviceSummaryList() -> std::expected<std::vector<audio_device::AudioDeviceSummary>, std::string> {
    return audioDeviceSummaryList(audio_device::AudioDeviceType::Input);
}

auto AudioEngine::outputAudioDeviceSummaryList() -> std::expected<std::vector<audio_device::AudioDeviceSummary>, std::string> {
    return audioDeviceSummaryList(audio_device::AudioDeviceType::Output);
}

auto AudioEngine::startStream(std::optional<std::string> inputDeviceName,
                              std::optional<std::string> outputDeviceName,
                              std::optional<std::string> loopbackDeviceName,
                              const audio_stream_params::BufferLength_t bufferLength,
                              const audio_device::SampleRate_t sampleRate) -> std::expected<void, std::string> {
    if (not isSampleRateAllowed(sampleRate)) {
        return std::unexpected { std::format("Sample rate {} is not allowed", sampleRate) };
    }

    if (not isBufferLengthAllowed(bufferLength)) {
        return std::unexpected { std::format("Buffer length {} is not allowed", bufferLength) };
    }

    const auto inputResult { getDeviceSelection(inputDeviceName, audio_device::AudioDeviceType::Input, "input") };

    if (not inputResult.has_value()) {
        return std::unexpected { inputResult.error() };
    }

    const auto outputResult { getDeviceSelection(outputDeviceName, audio_device::AudioDeviceType::Output, "output") };

    if (not outputResult.has_value()) {
        return std::unexpected { outputResult.error() };
    }

    const auto loopbackResult { getDeviceSelection(loopbackDeviceName, audio_device::AudioDeviceType::Output, "loopback") };

    if (not loopbackResult.has_value()) {
        return std::unexpected { loopbackResult.error() };
    }

    const auto& input { inputResult.value() };
    const auto& output { outputResult.value() };
    const auto& loopback { loopbackResult.value() };

    auto streamParamsResult { audio_stream_params::makeAudioStreamParams(sampleRate, m_format, bufferLength, m_periodSize, input, output, loopback) };

    if (not streamParamsResult.has_value()) {
        return std::unexpected { std::format("Error creating stream params: {}", streamParamsResult.error()) };
    }

    return replaceStream(std::move(streamParamsResult).value());
}

auto AudioEngine::stopStream() -> void {
    // Unlike closeStream(), which keeps a stream that refuses to stop for replaceStream() to go on with: the wrapper stops it
    // first, then cuts it off either way
    if (m_audioLibraryWrapper->isStreamOpen()) {
        m_audioLibraryWrapper->closeStream();
    }

    // From here on the audio callback isn't called, and disconnectAll() waits for one still writing to a ring: the rings are
    // free
    m_outputConnections.disconnectAll();
}

auto AudioEngine::audioStreamParams() const -> std::expected<std::shared_ptr<const audio_stream_params::AudioStreamParams>, std::string> {
    if (m_audioStreamParams == nullptr or not m_audioLibraryWrapper->isStreamRunning()) {
        return std::unexpected { std::string { "Audio stream is not running" } };
    }

    return m_audioStreamParams;
}

auto AudioEngine::connectOutput(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer, const audio_device::ChannelCount_t firstChannel)
                -> std::expected<std::size_t, std::string> {
    const auto channelCount { m_buffer != nullptr ? m_buffer->numberOfChannels() : audio_device::ChannelCount_t { 0 } };

    if (ringAudioBuffer.numberOfChannels() > channelCount or firstChannel > channelCount - ringAudioBuffer.numberOfChannels()) {
        return std::unexpected { std::string { "Ring channels are out of the stream's channels" } };
    }

    const auto connection { m_outputConnections.connect(Connection { ringAudioBuffer, firstChannel }) };

    if (not connection.has_value()) {
        return std::unexpected { std::string { "No free connection" } };
    }

    return connection.value();
}

auto AudioEngine::disconnect(const std::size_t connection) -> void {
    m_outputConnections.disconnect(connection);
}

auto AudioEngine::inputLevels(std::span<float> inputLevels) const -> void {
    // As many as the span holds: there are levels for every channel a stream can take
    for (auto&& [level, stats] : std::views::zip(inputLevels, m_inputAudioStats)) {
        level = peak(*stats);
    }
}

auto AudioEngine::outputLevels(std::span<float> outputLevels) const -> void {
    for (auto&& [level, stats] : std::views::zip(outputLevels, m_outputAudioStats)) {
        level = peak(*stats);
    }
}

auto AudioEngine::getAudioDevice(const std::string& deviceName, const audio_device::AudioDeviceType deviceType) const
                -> std::expected<std::ranges::borrowed_iterator_t<const std::vector<std::unique_ptr<const audio_device::AudioDevice>> &>, std::string> {
    auto deviceItr { std::ranges::find_if(m_audioDevices, [&deviceName, &deviceType] (const auto& currentDevice) { return currentDevice->m_deviceName == deviceName and currentDevice->m_type == deviceType; } ) };

    if (deviceItr == std::ranges::end(m_audioDevices)) {
        return std::unexpected { "Audio device not found" };
    }

    return deviceItr;
}

auto AudioEngine::isSampleRateAllowed(const audio_device::SampleRate_t sampleRate) -> bool {
    return std::ranges::find(m_allowedSampleRates, sampleRate) != std::ranges::end(m_allowedSampleRates);
}

auto AudioEngine::isBufferLengthAllowed(const audio_stream_params::BufferLength_t bufferLength) -> bool {
    return std::ranges::find(m_allowedBufferLengths, bufferLength) != std::ranges::end(m_allowedBufferLengths);
}

auto AudioEngine::openStream() const -> bool {
    if (m_audioStreamParams == nullptr)
        return false;

    if (not m_audioLibraryWrapper->openStream(*m_audioStreamParams, m_audioCallback))
        return false;

    // Closed rather than held until the next stream: an ASIO driver would stay unavailable to other applications meanwhile
    if (not m_audioLibraryWrapper->startStream()) {
        m_audioLibraryWrapper->closeStream();
        return false;
    }

    // What was raised before the stream started is about earlier streams, or comes from drivers that ask for a reset while
    // their stream opens: a reader that closes the stream on SettingsChanged would close this one at once
    std::ignore = m_backendEvents.read();
    return true;
}

auto AudioEngine::closeStream() const -> bool {
    if (not m_audioLibraryWrapper->isStreamOpen()) {
        return true;
    }

    if (not m_audioLibraryWrapper->isStreamRunning()) {
        m_audioLibraryWrapper->closeStream();
        return true;
    }

    if (not m_audioLibraryWrapper->stopStream()) {
        return false;
    }

    m_audioLibraryWrapper->closeStream();
    return true;
}

auto AudioEngine::getDefaultAudioDevice(const audio_device::AudioDeviceType deviceType) const
                -> std::expected<std::ranges::borrowed_iterator_t<const std::vector<std::unique_ptr<const audio_device::AudioDevice>> &>, std::string> {
    auto deviceItr { std::ranges::find_if(m_audioDevices, [&deviceType] (const auto& currentDevice) { return currentDevice->m_type == deviceType && currentDevice->m_isDefault; }) };

    if (deviceItr == std::ranges::end(m_audioDevices)) {
        return std::unexpected { "Audio device not found" };
    }

    return deviceItr;
}

auto AudioEngine::audioDeviceSummaryList(const audio_device::AudioDeviceType deviceType) -> std::expected<std::vector<audio_device::AudioDeviceSummary>, std::string> {
    if (auto probeResult { probeDevices() }; not probeResult.has_value()) {
        return std::unexpected { std::move(probeResult).error() };
    }

    std::vector<audio_device::AudioDeviceSummary> audioDeviceSummaryList {};
    for (auto& device : m_audioDevices
                        | std::views::filter([&deviceType] (const auto& audioDevice) { return audioDevice->m_type == deviceType; })) {
        audioDeviceSummaryList.emplace_back(device->m_deviceName, deviceChannels(*device));
    }

    return audioDeviceSummaryList;
}

auto AudioEngine::processInput(const audio_buffer::AudioBuffer<float>& buffer) const -> void {
    // Every input strip, as any of them can take any input channel: one with no routing costs a check. Each strip overwrites
    // its part of the processed buffer before mixing it, so that buffer needs no clearing
    for (auto channel { audio_device::ChannelCount_t { 0 } };  channel < MAX_INPUT_CHANNELS; ++channel) {
        const auto [inputRouting, outputRouting] { m_audioMixer->inputRouting(channel) };

        if (not inputRouting.isMono() and not inputRouting.isStereo())
            continue;

        // An input routing must stay among the input channels: the output channels follow them in buffer
        if (audio_device::ChannelCount_t { inputRouting.m_leftMono.value() } >= m_firstOutputChannel
            or audio_device::ChannelCount_t { inputRouting.m_right.value_or(0) } >= m_firstOutputChannel)
            continue;

        auto inputBufferView { buffer.view(inputRouting.m_leftMono.value(), inputRouting.m_right) };
        auto processedInputBufferView { m_processedInputBuffer->view(channel * 2,
            inputRouting.isStereo() ? std::optional { channel * 2 + 1 } : std::nullopt) };

        m_audioMixer->processInput(inputBufferView, processedInputBufferView, channel);

        if (not outputRouting.isMono() and not outputRouting.isStereo())
            continue;

        auto outputBufferView { buffer.view(outputRouting.m_leftMono.value(), outputRouting.m_right, m_firstOutputChannel) };
        m_audioMixer->mix(processedInputBufferView, outputBufferView);
    }
}

auto AudioEngine::processOutput(audio_buffer::AudioBuffer<float>& buffer) const -> void {
    const auto outputChannels { buffer.numberOfChannels() - m_firstOutputChannel };
    std::bitset<MAX_OUTPUT_CHANNELS> routedChannels {};

    // Output mixer is always stereo
    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < outputChannels / 2; ++channel) {
        const auto outputRouting { m_audioMixer->outputRouting(channel) };

        if (not outputRouting.isStereo() or outputRouting.m_right.value() >= outputChannels)
            continue;

        routedChannels.set(outputRouting.m_leftMono.value()).set(outputRouting.m_right.value());

        // Input routing is same as output for output channels, checking output.
        auto outputBufferView { buffer.view(outputRouting.m_leftMono.value(), outputRouting.m_right, m_firstOutputChannel) };

        // In place processing
        m_audioMixer->processOutput(outputBufferView,
            outputBufferView,
            channel);
    }

    // What no strip is routed to stays silent
    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < outputChannels; ++channel) {
        if (not routedChannels.test(channel))
            buffer.clear(m_firstOutputChannel + channel);
    }
}

auto AudioEngine::process(const audio_buffer::AudioBuffer<float>& inputBuffer, audio_buffer::AudioBuffer<float>& outputBuffer) -> void {
    updateAudioStats(inputBuffer, m_inputAudioStats);

    auto& buffer { *m_buffer };
    const auto inputChannels { std::min(inputBuffer.numberOfChannels(), m_firstOutputChannel) };
    const auto outputChannels { std::min(outputBuffer.numberOfChannels(), buffer.numberOfChannels() - m_firstOutputChannel) };

    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < inputChannels; ++channel) {
        buffer.copyFrom(inputBuffer, channel, channel);
    }

    // The device hands over silence, or for a loopback stream what it captured: the output channels start from it
    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < outputChannels; ++channel) {
        buffer.copyFrom(outputBuffer, channel, m_firstOutputChannel + channel);
    }

    processInput(buffer);
    processOutput(buffer);
    m_outputConnections.forEach([&buffer] (const Connection& connection) {
        // A reader that falls behind loses whole blocks, never part of one, which the ring counts in droppedFrames()
        std::ignore = connection.m_ringAudioBuffer.enqueue(buffer, connection.m_firstChannel);
    });

    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < outputChannels; ++channel) {
        outputBuffer.copyFrom(buffer, m_firstOutputChannel + channel, channel);
    }

    updateAudioStats(outputBuffer, m_outputAudioStats);
}

auto AudioEngine::getDeviceSelection(const std::optional<std::string>& deviceName,
                                     const audio_device::AudioDeviceType deviceType,
                                     const std::string_view label) const
                -> std::expected<std::optional<audio_stream_params::DeviceSelection>, std::string> {
    if (not deviceName.has_value()) {
        return std::nullopt;
    }

    const auto deviceItrResult { getAudioDevice(deviceName.value(), deviceType) };

    if (not deviceItrResult.has_value()) {
        return std::unexpected { std::format("Could not find {} device {}: {}", label, deviceName.value(), deviceItrResult.error()) };
    }

    const auto& device { *deviceItrResult.value()->get() };

    return std::optional<audio_stream_params::DeviceSelection> { std::in_place, device.m_deviceId, deviceChannels(device) };
}

auto AudioEngine::replaceStream(std::shared_ptr<const audio_stream_params::AudioStreamParams> streamParams) -> std::expected<void, std::string> {
    const auto inputChannelCount { streamParams->inputChannelCount() };
    const auto outputChannelCount { streamParams->outputChannelCount() };
    const auto bufferLength { streamParams->m_bufferLength };

    // Everything that can fail is built before the running stream is touched: the buffers, sized for this stream. The mixer
    // and the levels were made once
    std::unique_ptr<audio_buffer::AudioBuffer<float>> processedInputBuffer { nullptr };

    // Two channels for each input strip, as any of them can be stereo
    if (inputChannelCount > 0) {
        processedInputBuffer = audio_buffer::makeAudioBuffer<float>(MAX_INPUT_CHANNELS * 2, bufferLength);
    }

    // The input channels first, then the output channels
    auto buffer { audio_buffer::makeAudioBuffer<float>(inputChannelCount + outputChannelCount, bufferLength) };

    if (not closeStream()) {
        return std::unexpected { "Could not close running stream" };
    }

    // Audio thread stops here
    m_audioStreamParams.swap(streamParams);
    m_processedInputBuffer.swap(processedInputBuffer);
    m_buffer.swap(buffer);
    m_firstOutputChannel = inputChannelCount;
    // The rings were connected to the channels of the previous stream
    m_outputConnections.disconnectAll();

    // The mixer's channels start over with each stream, and so do the levels
    m_audioMixer->reset();
    resetAudioStats(m_inputAudioStats);
    resetAudioStats(m_outputAudioStats);

    if (not openStream()) {
        return std::unexpected { "Could not open stream" };
    }

    return {};
}

auto AudioEngine::resetAudioStats(const std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>>& audioStats) -> void {
    for (const auto& stats : audioStats) {
        stats->min(0.0f);
        stats->max(0.0f);
        stats->rms(0.0f);
    }
}

auto AudioEngine::updateAudioStats(const audio_buffer::AudioBuffer<float>& buffer,
                                   const std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>>& audioStats) -> void {
    // There are levels for the channels a stream can take: a buffer with more goes no further
    const auto channels { std::min(buffer.numberOfChannels(), static_cast<audio_device::ChannelCount_t>(audioStats.size())) };

    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < channels; ++channel) {
        const auto [min, max, rms] { buffer.computeStats(channel) };

        auto& stats { *audioStats[channel] };

        stats.min(min);
        stats.max(max);
        stats.rms(rms);
    }
}

auto makeAudioEngine(const audio_library_wrapper::LogCallback& logCallback, audio_library_wrapper::BackendEvents& backendEvents,
                     const audio_driver::AudioDriver audioDriver) -> std::expected<std::unique_ptr<AudioEngine>, std::string> {
    try {
        auto audioLibraryWrapper { makeDriverLibraryWrapper(logCallback, audioDriver, backendEvents) };

        if (not audioLibraryWrapper.has_value()) {
            return std::unexpected { std::format("Error setting audio driver: {}", audioLibraryWrapper.error()) };
        }

        // Output audio is always stereo: a mixer channel for each pair of output channels
        auto audioMixer { audio_mixer::makeAudioMixer<float>(AudioEngine::MAX_INPUT_CHANNELS, AudioEngine::MAX_OUTPUT_CHANNELS / 2) };

        if (not audioMixer.has_value()) {
            return std::unexpected { std::format("Error creating audio mixer: {}", audioMixer.error()) };
        }

        return std::make_unique<AudioEngine>(logCallback, std::move(audioLibraryWrapper).value(), backendEvents, std::move(audioMixer).value());
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what() } };
    }
}

}
