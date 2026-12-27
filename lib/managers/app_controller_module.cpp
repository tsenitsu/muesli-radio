export module app_controller;

import std;

import event_flags;
import async_task_scheduler;
import audio_engine;
import logger_manager;
import audio_engine_manager;
import audio_recorder_manager;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

namespace managers {

// The scheduler threads the managers need, one each: make the scheduler with as many
export constexpr unsigned int NUMBER_OF_THREADS { 3 };

// What a stream is opened with: the names and values the UI resolved from its selections
export struct AudioStreamSettings final {
    std::optional<std::string> m_inputDeviceName { std::nullopt };
    std::optional<std::string> m_outputDeviceName { std::nullopt };
    std::optional<std::string> m_loopbackDeviceName { std::nullopt };
    ae::audio_stream_params::BufferLength_t m_bufferLength { 0 };
    ae::audio_device::SampleRate_t m_sampleRate { 0 };
};

// What the controller knows of the session that the events don't tell: set by its commands, and by the events it reads
export struct SessionState final {
    // The open stream's settings, none when no devices are open
    std::optional<AudioStreamSettings> m_streamSettings;
    bool m_isRecording { false };
    // Warnings already told, so that events raised again don't flood the UI: a dropout's until a stream opens, a failed write's
    // and dropped frames' until a recording starts, and a logging failure's for the whole run
    bool m_hasReportedDropout { false };
    bool m_hasReportedWriteFailure { false };
    bool m_hasReportedDroppedFrames { false };
    bool m_hasReportedLoggingFailure { false };
};

// What to do about events, in the order of the members, and what to tell. poll() returns what it did
export struct Reaction final {
    bool m_stopRecording { false };
    // No devices are open anymore: their stream stopped by itself, or the controller stops it
    bool m_closeDevices { false };
    // For the user
    std::vector<std::string> m_messages {};
    // For the log only
    std::vector<std::string> m_logEntries {};
};

// What to do about the events of one poll, given the session's state: its next state, and the reaction. Pure, so that it can
// be tested without managers or devices. The backend's events need nothing once its devices are no longer open
export [[nodiscard]] auto react(SessionState state, event_flags::Events backendEvents, event_flags::Events recordingEvents,
                                event_flags::Events loggingEvents) -> std::pair<SessionState, Reaction>;

// Coordinates the managers for the UI: owns them, runs what spans several of them, and reacts to their events. On the UI
// thread, which waits for the managers' results as before, except on the hot path, down to outputLevels()
export class AppController final {
public:
    AppController(std::unique_ptr<LoggerManager> loggerManager, std::unique_ptr<AudioEngineManager> audioEngineManager,
                  std::unique_ptr<AudioRecorderManager> audioRecorderManager);

    [[nodiscard]] static auto allowedSampleRates() -> decltype(AudioEngineManager::allowedSampleRates());
    [[nodiscard]] static auto allowedBufferLengths() -> decltype(AudioEngineManager::allowedBufferLengths());

    [[nodiscard]] auto audioDriver() -> std::expected<ae::audio_driver::AudioDriver, std::string>;
    // Stops the recording first. On failure the engine keeps its previous driver, otherwise no devices are open
    [[nodiscard]] auto audioDriver(ae::audio_driver::AudioDriver newAudioDriver) -> std::expected<void, std::string>;

    [[nodiscard]] auto inputAudioDeviceSummaryList() -> std::expected<std::vector<ae::audio_device::AudioDeviceSummary>, std::string>;
    [[nodiscard]] auto outputAudioDeviceSummaryList() -> std::expected<std::vector<ae::audio_device::AudioDeviceSummary>, std::string>;

    // Stops the recording first. On success the devices are open with streamSettings, and the mixer's strips start over. On
    // failure the session keeps the devices it had, unless the engine closed them on the way: see areDevicesOpen()
    [[nodiscard]] auto openDevices(AudioStreamSettings streamSettings) -> std::expected<void, std::string>;
    // Whether the devices last opened still run, as far as the events read so far tell
    [[nodiscard]] auto areDevicesOpen() const -> bool;

    [[nodiscard]] auto startRecording(ae::audio_format::AudioFormat format, const std::filesystem::path& folder) -> std::expected<void, std::string>;
                  auto stopRecording() -> void;

    // Reads the managers' events, reacts to them, and returns what it did, for the UI to show. From a timer of the UI
    [[nodiscard]] auto poll() -> Reaction;

    // A strip records to a file named after it, so its name must be unique among those of the open devices: when another strip
    // has channelName, the strip keeps its own, and the call returns false
    [[nodiscard]] auto inputChannelName(ae::audio_device::ChannelCount_t channel) -> std::string;
    [[nodiscard]] auto inputChannelName(std::string channelName, ae::audio_device::ChannelCount_t channel) -> bool;
    [[nodiscard]] auto outputChannelName(ae::audio_device::ChannelCount_t channel) -> std::string;
    [[nodiscard]] auto outputChannelName(std::string channelName, ae::audio_device::ChannelCount_t channel) -> bool;

    // The hot path, down to outputLevels(): the mixer's atomics and the levels, on the caller's thread
    auto inputChannelRouting(std::pair<ae::audio_mixer::ChannelRouting, ae::audio_mixer::ChannelRouting> routing,
                             ae::audio_device::ChannelCount_t channel) const -> void;
    auto outputChannelRouting(ae::audio_mixer::ChannelRouting routing, ae::audio_device::ChannelCount_t channel) const -> void;
    auto inputLevels(std::span<float> inputLevels) const -> void;
    auto outputLevels(std::span<float> outputLevels) const -> void;

private:
    // Runs the actions of reaction
    auto apply(const Reaction& reaction) -> void;

    // Whether a strip of the open devices has channelName
    [[nodiscard]] auto isChannelNameTaken(std::string_view channelName) -> bool;

    // Declared in this order, so that the recorder goes first, then the engine it records from, then the logger they log to
    std::unique_ptr<LoggerManager> m_loggerManager;
    std::unique_ptr<AudioEngineManager> m_audioEngineManager;
    std::unique_ptr<AudioRecorderManager> m_audioRecorderManager;
    SessionState m_sessionState;
};

// Makes the managers on scheduler, which needs NUMBER_OF_THREADS threads, and fails with the first that can't be made. The
// engine starts with audioDriver: tests take the Null driver, which needs no audio device or server
export [[nodiscard]] auto makeAppController(ats::AsyncTaskScheduler& scheduler,
    ae::audio_driver::AudioDriver audioDriver = ae::audio_driver::availableAudioDrivers[0])
    -> std::expected<std::unique_ptr<AppController>, std::string>;

}