export module audio_engine_manager;

import std;

import event_flags;
import task_manager;
import async_task_scheduler;
import audio_engine;
import logger_manager;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

namespace managers {

// Everything the engine does runs on the manager's thread, which also makes and releases the engine: ASIO drivers must stay
// on the thread that loaded them. Only the hot path, the mixer's gains and routings and the levels, and reading the backend
// events run on the caller's thread
export class AudioEngineManager final: public ats::TaskManager {
public:
    AudioEngineManager(ats::AsyncTaskScheduler& scheduler, unsigned int threadId, LoggerManager& loggerManager,
                       ae::audio_driver::AudioDriver audioDriver);
    ~AudioEngineManager() override;

    [[nodiscard]] static auto allowedSampleRates() -> decltype(ae::AudioEngine::allowedSampleRates())&;
    [[nodiscard]] static auto allowedBufferLengths() -> decltype(ae::AudioEngine::allowedBufferLengths())&;

    [[nodiscard]] auto audioDriver(ae::audio_driver::AudioDriver newAudioDriver) -> ats::Result<std::expected<void, std::string>>;
    [[nodiscard]] auto audioDriver() -> ats::Result<std::expected<ae::audio_driver::AudioDriver, std::string>>;

    [[nodiscard]] auto probeDevices() -> ats::Result<std::expected<void, std::string>>;

    [[nodiscard]] auto defaultInputAudioDeviceName() -> ats::Result<std::expected<std::string, std::string>>;
    [[nodiscard]] auto defaultOutputAudioDeviceName() -> ats::Result<std::expected<std::string, std::string>>;

    [[nodiscard]] auto inputAudioDeviceSummaryList() -> ats::Result<std::expected<std::vector<ae::audio_device::AudioDeviceSummary>, std::string>>;
    [[nodiscard]] auto outputAudioDeviceSummaryList() -> ats::Result<std::expected<std::vector<ae::audio_device::AudioDeviceSummary>, std::string>>;

    [[nodiscard]] auto startStream(std::optional<std::string> inputDeviceName,
                                   std::optional<std::string> outputDeviceName,
                                   std::optional<std::string> loopbackDeviceName,
                                   ae::audio_stream_params::BufferLength_t bufferLength,
                                   ae::audio_device::SampleRate_t sampleRate) -> ats::Result<std::expected<void, std::string>>;

    // See AudioEngine::stopStream()
    [[nodiscard]] auto stopStream() -> ats::Result<void>;

    // The backend events raised since the last call, e.g. a device that went away: see BackendEvents::contains(). Those
    // raised before a stream started are discarded once it starts. From any thread, without a task. For a single reader,
    // since reading clears them
    [[nodiscard]] auto readBackendEvents() -> event_flags::Events;

    // For managers that need the engine's audio: the parameters of the stream a ring connected with connectOutput() follows
    [[nodiscard]] auto audioStreamParams() -> ats::Result<std::expected<std::shared_ptr<const ae::audio_stream_params::AudioStreamParams>, std::string>>;

    // See AudioEngine::connectOutput() and AudioEngine::disconnect(). Keep ringAudioBuffer alive until the call's result is
    // ready and, once the ring is connected, until that of disconnect() is: the audio callback may write to it until then
    [[nodiscard]] auto connectOutput(ae::ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer,
                                     ae::audio_device::ChannelCount_t firstChannel) -> ats::Result<std::expected<std::size_t, std::string>>;
    [[nodiscard]] auto disconnect(std::size_t connection) -> ats::Result<void>;

    [[nodiscard]] auto inputChannelName(std::string channelName, ae::audio_device::ChannelCount_t channelCount) -> ats::Result<void>;
    [[nodiscard]] auto inputChannelName(ae::audio_device::ChannelCount_t channelCount) -> ats::Result<std::string>;

    [[nodiscard]] auto outputChannelName(std::string channelName, ae::audio_device::ChannelCount_t channelCount) -> ats::Result<void>;
    [[nodiscard]] auto outputChannelName(ae::audio_device::ChannelCount_t channelCount) -> ats::Result<std::string>;

    // The hot path, down to outputLevels(): atomics, read and written on the caller's thread, while a stream changes too:
    // the mixer and the stats the levels come from are made once, and a stream change only starts them over
                  auto inputChannelGain(float gain, ae::audio_device::ChannelCount_t channelCount) const -> void;
    [[nodiscard]] auto inputChannelGain(ae::audio_device::ChannelCount_t channelCount) const -> float;

                  auto outputChannelGain(float gain, ae::audio_device::ChannelCount_t channelCount) const -> void;
    [[nodiscard]] auto outputChannelGain(ae::audio_device::ChannelCount_t channelCount) const -> float;

                  auto inputChannelRouting(std::pair<ae::audio_mixer::ChannelRouting, ae::audio_mixer::ChannelRouting> routing,
                      ae::audio_device::ChannelCount_t channelCount) const -> void;
    [[nodiscard]] auto inputChannelRouting(ae::audio_device::ChannelCount_t channelCount) const ->
        std::pair<ae::audio_mixer::ChannelRouting,ae::audio_mixer::ChannelRouting>;

                  auto outputChannelRouting(ae::audio_mixer::ChannelRouting routing, ae::audio_device::ChannelCount_t channelCount) const -> void;
    [[nodiscard]] auto outputChannelRouting(ae::audio_device::ChannelCount_t channelCount) const -> ae::audio_mixer::ChannelRouting;

                  auto inputLevels(std::span<float> inputLevels) const -> void;
                  auto outputLevels(std::span<float> outputLevels) const -> void;

private:
    LoggerManager& m_loggerManager;
    ae::audio_library_wrapper::LogCallback m_logCallback;
    // Declared before the engine, whose wrappers raise their events here: so that it outlives the engine
    ae::audio_library_wrapper::BackendEvents m_backendEvents;
    std::unique_ptr<ae::AudioEngine> m_audioEngine;
};

// The engine starts with audioDriver. Tests take the Null driver, which needs no audio device or server
export [[nodiscard]] auto makeAudioEngineManager(ats::AsyncTaskScheduler& scheduler, unsigned int threadId,
    LoggerManager& loggerManager, ae::audio_driver::AudioDriver audioDriver = ae::audio_driver::availableAudioDrivers[0])
    -> std::expected<std::unique_ptr<AudioEngineManager>, std::string>;

}