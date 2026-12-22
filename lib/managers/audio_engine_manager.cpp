module audio_engine_manager;

import logger;
import utils;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

namespace managers {

// Works around a GCC 16 bug: it crashes on the constructor below unless this member's type is complete before it
static_assert(sizeof(ae::audio_library_wrapper::BackendEvents) != 0);

AudioEngineManager::AudioEngineManager(ats::AsyncTaskScheduler& scheduler, const unsigned int threadId, LoggerManager& loggerManager,
                                       const ae::audio_driver::AudioDriver audioDriver)
  : TaskManager { scheduler, threadId },
    m_loggerManager { loggerManager },
    m_logCallback { [this] (const logger::LogLevel level, std::string_view entity, std::string_view message) { m_loggerManager.log(level, entity, message); } },
    m_backendEvents {},
    m_audioEngine { nullptr } {
    const auto engineMade { enqueue([this, audioDriver] () -> std::expected<void, std::string> {
        auto audioEngineResult { ae::makeAudioEngine(m_logCallback, m_backendEvents, audioDriver) };

        if (not audioEngineResult.has_value())
            return std::unexpected { std::move(audioEngineResult).error() };

        m_audioEngine.swap(audioEngineResult.value());
        return {};
    }).get() };

    if (not engineMade.has_value()) {
        throw std::runtime_error { std::string { std::format("Error creating audio engine: {}", engineMade.error()) } };
    }
}

AudioEngineManager::~AudioEngineManager() {
    // After the tasks still pending, which run first on the manager's thread
    std::ignore = enqueue([this] () { m_audioEngine.reset(); });
    waitForAllTasks();
}

auto AudioEngineManager::allowedSampleRates() -> decltype(ae::AudioEngine::allowedSampleRates())& {
    return ae::AudioEngine::allowedSampleRates();
}

auto AudioEngineManager::allowedBufferLengths() -> decltype(ae::AudioEngine::allowedBufferLengths())& {
    return ae::AudioEngine::allowedBufferLengths();
}

auto AudioEngineManager::audioDriver() -> ats::Result<std::expected<ae::audio_driver::AudioDriver, std::string>> {
    return enqueue([this] () { return m_audioEngine->audioDriver(); });
}

auto AudioEngineManager::audioDriver(const ae::audio_driver::AudioDriver newAudioDriver) -> ats::Result<std::expected<void, std::string>> {
    return enqueue([this, newAudioDriver] () { return m_audioEngine->audioDriver(newAudioDriver); });
}

auto AudioEngineManager::probeDevices() -> ats::Result<std::expected<void, std::string> > {
    return enqueue([this] () { return m_audioEngine->probeDevices(); });
}

auto AudioEngineManager::defaultInputAudioDeviceName() -> ats::Result<std::expected<std::string, std::string>> {
    return enqueue([this] () { return m_audioEngine->defaultInputAudioDeviceName(); });
}

auto AudioEngineManager::defaultOutputAudioDeviceName() -> ats::Result<std::expected<std::string, std::string>> {
    return enqueue([this] () { return m_audioEngine->defaultOutputAudioDeviceName(); });
}

auto AudioEngineManager::inputAudioDeviceSummaryList() -> ats::Result<std::expected<std::vector<ae::audio_device::AudioDeviceSummary>, std::string>> {
    return enqueue([this] () { return m_audioEngine->inputAudioDeviceSummaryList(); });
}

auto AudioEngineManager::outputAudioDeviceSummaryList() -> ats::Result<std::expected<std::vector<ae::audio_device::AudioDeviceSummary>, std::string>> {
    return enqueue([this] () { return m_audioEngine->outputAudioDeviceSummaryList(); });
}

auto AudioEngineManager::startStream(std::optional<std::string> inputDeviceName,
                                     std::optional<std::string> outputDeviceName,
                                     std::optional<std::string> loopbackDeviceName,
                                     const ae::audio_stream_params::BufferLength_t bufferLength,
                                     const ae::audio_device::SampleRate_t sampleRate) -> ats::Result<std::expected<void, std::string>> {
    return enqueue([this, inputName = std::move(inputDeviceName), outputName = std::move(outputDeviceName), loopbackName = std::move(loopbackDeviceName), bufferLength, sampleRate] () mutable {
        return m_audioEngine->startStream(std::move(inputName), std::move(outputName), std::move(loopbackName), bufferLength, sampleRate);
    });
}

auto AudioEngineManager::stopStream() -> ats::Result<void> {
    return enqueue([this] () { m_audioEngine->stopStream(); });
}

auto AudioEngineManager::readBackendEvents() -> event_flags::Events {
    return m_backendEvents.read();
}

auto AudioEngineManager::audioStreamParams() -> ats::Result<std::expected<std::shared_ptr<const ae::audio_stream_params::AudioStreamParams>, std::string>> {
    return enqueue([this] () { return m_audioEngine->audioStreamParams(); });
}

auto AudioEngineManager::connectOutput(ae::ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer,
                                       const ae::audio_device::ChannelCount_t firstChannel) -> ats::Result<std::expected<std::size_t, std::string>> {
    return enqueue([this, &ringAudioBuffer, firstChannel] () { return m_audioEngine->connectOutput(ringAudioBuffer, firstChannel); });
}

auto AudioEngineManager::disconnect(const std::size_t connection) -> ats::Result<void> {
    return enqueue([this, connection] () { m_audioEngine->disconnect(connection); });
}

auto AudioEngineManager::inputChannelName(std::string channelName, const ae::audio_device::ChannelCount_t channelCount) -> ats::Result<void> {
    return enqueue([this, name = std::move(channelName), channelCount] () {
        m_audioEngine->audioMixer()->inputName(utils::sanitizeFileName(name), channelCount);
    });
}

auto AudioEngineManager::inputChannelName(const ae::audio_device::ChannelCount_t channelCount) -> ats::Result<std::string> {
    return enqueue([this, channelCount] () { return m_audioEngine->audioMixer()->inputName(channelCount); });
}

auto AudioEngineManager::outputChannelName(std::string channelName, const ae::audio_device::ChannelCount_t channelCount) -> ats::Result<void> {
    return enqueue([this, name = std::move(channelName), channelCount] () {
        m_audioEngine->audioMixer()->outputName(utils::sanitizeFileName(name), channelCount);
    });
}

auto AudioEngineManager::outputChannelName(const ae::audio_device::ChannelCount_t channelCount) -> ats::Result<std::string> {
    return enqueue([this, channelCount] () { return m_audioEngine->audioMixer()->outputName(channelCount); });
}

auto AudioEngineManager::inputChannelGain(const float gain, const ae::audio_device::ChannelCount_t channelCount) const -> void {
    m_audioEngine->audioMixer()->inputGain(gain, channelCount);
}

auto AudioEngineManager::inputChannelGain(const ae::audio_device::ChannelCount_t channelCount) const -> float {
    return m_audioEngine->audioMixer()->inputGain(channelCount);
}

auto AudioEngineManager::outputChannelGain(const float gain, const ae::audio_device::ChannelCount_t channelCount) const -> void {
    m_audioEngine->audioMixer()->outputGain(gain, channelCount);
}

auto AudioEngineManager::outputChannelGain(const ae::audio_device::ChannelCount_t channelCount) const -> float {
    return m_audioEngine->audioMixer()->outputGain(channelCount);
}

auto AudioEngineManager::inputChannelRouting(const std::pair<ae::audio_mixer::ChannelRouting, ae::audio_mixer::ChannelRouting> routing,
    const ae::audio_device::ChannelCount_t channelCount) const -> void {
    m_audioEngine->audioMixer()->inputRouting(routing, channelCount);
}

auto AudioEngineManager::inputChannelRouting(const ae::audio_device::ChannelCount_t channelCount) const ->
    std::pair<ae::audio_mixer::ChannelRouting, ae::audio_mixer::ChannelRouting> {
    return m_audioEngine->audioMixer()->inputRouting(channelCount);
}

auto AudioEngineManager::outputChannelRouting(const ae::audio_mixer::ChannelRouting routing, const ae::audio_device::ChannelCount_t channelCount) const -> void {
    m_audioEngine->audioMixer()->outputRouting(routing, channelCount);
}

auto AudioEngineManager::outputChannelRouting(const ae::audio_device::ChannelCount_t channelCount) const -> ae::audio_mixer::ChannelRouting {
    return m_audioEngine->audioMixer()->outputRouting(channelCount);
}

auto AudioEngineManager::inputLevels(std::span<float> inputLevels) const -> void {
    m_audioEngine->inputLevels(inputLevels);
}

auto AudioEngineManager::outputLevels(std::span<float> outputLevels) const -> void {
    m_audioEngine->outputLevels(outputLevels);
}

auto makeAudioEngineManager(ats::AsyncTaskScheduler& scheduler,
                            const unsigned int threadId,
                            LoggerManager& loggerManager,
                            const ae::audio_driver::AudioDriver audioDriver) -> std::expected<std::unique_ptr<AudioEngineManager>, std::string> {
    try {
        return std::make_unique<AudioEngineManager>(scheduler, threadId, loggerManager, audioDriver);
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what() } };
    }
}

}
