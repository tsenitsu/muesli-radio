module app_controller;

import logger;
import utils;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

namespace managers {

namespace {

// One scheduler thread per manager
constexpr unsigned int AUDIO_ENGINE_THREAD_ID { 0 };
constexpr unsigned int AUDIO_RECORDER_THREAD_ID { 1 };
constexpr unsigned int LOGGER_THREAD_ID { 2 };

constexpr std::string_view LOG_ENTITY { "Controller" };

}

auto react(SessionState state, const event_flags::Events backendEvents, const event_flags::Events recordingEvents,
           const event_flags::Events loggingEvents) -> std::pair<SessionState, Reaction> {
    using ae::audio_library_wrapper::BackendEvent;
    using ae::audio_library_wrapper::BackendEvents;
    using logger::LoggingEvent;
    using logger::LoggingEvents;

    Reaction reaction {};

    // The backend's first, as they can stop the recording. A driver that asks for a reset gets its devices closed rather than
    // reopened: some drivers ask again once their stream restarts, which would reopen it on every poll
    if (state.m_streamSettings.has_value()) {
        const auto isDeviceLost { BackendEvents::contains(backendEvents, BackendEvent::DeviceLost) };
        const auto settingsChanged { BackendEvents::contains(backendEvents, BackendEvent::SettingsChanged) };

        if (isDeviceLost or settingsChanged) {
            reaction.m_stopRecording = state.m_isRecording;
            reaction.m_closeDevices = true;
            reaction.m_messages.emplace_back(isDeviceLost ? "The audio device stopped working: the devices are closed"
                                                          : "The driver's settings changed: the devices are closed");
            reaction.m_logEntries.emplace_back(isDeviceLost ? "The audio device was lost: the devices are closed"
                                                            : "The driver asked for a reset: the devices are closed");
            state.m_streamSettings.reset();
            state.m_isRecording = false;
        }
    }

    // What a stream that keeps running reports: nothing to do but tell
    if (state.m_streamSettings.has_value()) {
        if (BackendEvents::contains(backendEvents, BackendEvent::Dropout)) {
            reaction.m_logEntries.emplace_back("Audio dropped out");

            if (not state.m_hasReportedDropout) {
                reaction.m_messages.emplace_back("Audio dropped out: a longer buffer may help");
                state.m_hasReportedDropout = true;
            }
        }

        if (BackendEvents::contains(backendEvents, BackendEvent::Rerouted)) {
            reaction.m_logEntries.emplace_back("The audio backend rerouted the stream");
        }

        if (BackendEvents::contains(backendEvents, BackendEvent::LatenciesChanged)) {
            reaction.m_logEntries.emplace_back("The driver's latencies changed");
        }
    }

    // A recording's, also once it stopped: its last write can fail, or find that frames were dropped. A failed write is told
    // once: the recording stops, and its last write then fails too
    if (RecordingEvents::contains(recordingEvents, RecordingEvent::WriteFailed) and not state.m_hasReportedWriteFailure) {
        reaction.m_stopRecording = reaction.m_stopRecording or state.m_isRecording;
        reaction.m_messages.emplace_back("The recording could not be written, e.g. because the disk is full: it is stopped");
        reaction.m_logEntries.emplace_back("A recording could not be written: it is stopped");
        state.m_isRecording = false;
        state.m_hasReportedWriteFailure = true;
    }

    if (RecordingEvents::contains(recordingEvents, RecordingEvent::FramesDropped)) {
        reaction.m_logEntries.emplace_back("A recording missed audio: its writes fell behind");

        if (not state.m_hasReportedDroppedFrames) {
            reaction.m_messages.emplace_back("The recording missed some audio: the disk may be too slow");
            state.m_hasReportedDroppedFrames = true;
        }
    }

    // Once per run, as they last, and only to the user: the log can't be told
    if (not state.m_hasReportedLoggingFailure) {
        std::optional<std::string_view> message { std::nullopt };

        if (LoggingEvents::contains(loggingEvents, LoggingEvent::ConsoleFallback)) {
            message = "The log file could not be set up: logs go to the console";
        } else if (LoggingEvents::contains(loggingEvents, LoggingEvent::WriteFailed)) {
            message = "Log entries could not be written to the log file";
        } else if (LoggingEvents::contains(loggingEvents, LoggingEvent::RotationFailed)) {
            message = "The log file could not be rotated: it grows past its maximum size";
        }

        if (message.has_value()) {
            reaction.m_messages.emplace_back(message.value());
            state.m_hasReportedLoggingFailure = true;
        }
    }

    return std::make_pair<SessionState, Reaction>(std::move(state), std::move(reaction));
}

AppController::AppController(std::unique_ptr<LoggerManager> loggerManager, std::unique_ptr<AudioEngineManager> audioEngineManager,
                             std::unique_ptr<AudioRecorderManager> audioRecorderManager)
  : m_loggerManager { std::move(loggerManager) },
    m_audioEngineManager { std::move(audioEngineManager) },
    m_audioRecorderManager { std::move(audioRecorderManager) },
    m_sessionState {} {}

auto AppController::allowedSampleRates() -> decltype(AudioEngineManager::allowedSampleRates()) {
    return AudioEngineManager::allowedSampleRates();
}

auto AppController::allowedBufferLengths() -> decltype(AudioEngineManager::allowedBufferLengths()) {
    return AudioEngineManager::allowedBufferLengths();
}

auto AppController::audioDriver() -> std::expected<ae::audio_driver::AudioDriver, std::string> {
    return m_audioEngineManager->audioDriver().get();
}

auto AppController::audioDriver(const ae::audio_driver::AudioDriver newAudioDriver) -> std::expected<void, std::string> {
    stopRecording();

    if (auto changed { m_audioEngineManager->audioDriver(newAudioDriver).get() }; not changed.has_value()) {
        return std::unexpected { std::move(changed).error() };
    }

    // The previous driver's stream went with it
    m_sessionState.m_streamSettings.reset();

    return {};
}

auto AppController::inputAudioDeviceSummaryList() -> std::expected<std::vector<ae::audio_device::AudioDeviceSummary>, std::string> {
    return m_audioEngineManager->inputAudioDeviceSummaryList().get();
}

auto AppController::outputAudioDeviceSummaryList() -> std::expected<std::vector<ae::audio_device::AudioDeviceSummary>, std::string> {
    return m_audioEngineManager->outputAudioDeviceSummaryList().get();
}

auto AppController::openDevices(AudioStreamSettings streamSettings) -> std::expected<void, std::string> {
    stopRecording();

    if (auto started { m_audioEngineManager->startStream(streamSettings.m_inputDeviceName, streamSettings.m_outputDeviceName,
                                                         streamSettings.m_loopbackDeviceName, streamSettings.m_bufferLength,
                                                         streamSettings.m_sampleRate).get() };
        not started.has_value()) {
        // The engine closes the running stream once the new one is validated and built, then may fail to open it. Only a
        // running stream has parameters
        if (not m_audioEngineManager->audioStreamParams().get().has_value()) {
            m_sessionState.m_streamSettings.reset();
        }

        return std::unexpected { std::move(started).error() };
    }

    // A stream of its own: its dropouts are told again
    m_sessionState.m_streamSettings = std::move(streamSettings);
    m_sessionState.m_hasReportedDropout = false;

    return {};
}

auto AppController::areDevicesOpen() const -> bool {
    return m_sessionState.m_streamSettings.has_value();
}

auto AppController::startRecording(const ae::audio_format::AudioFormat format, const std::filesystem::path& folder)
                -> std::expected<void, std::string> {
    // The recorder stops the recording in progress first, whether this one starts or not
    auto started { m_audioRecorderManager->startRecording(format, folder).get() };
    m_sessionState.m_isRecording = started.has_value();

    if (not started.has_value()) {
        return std::unexpected { std::move(started).error() };
    }

    m_sessionState.m_hasReportedWriteFailure = false;
    m_sessionState.m_hasReportedDroppedFrames = false;

    return {};
}

auto AppController::stopRecording() -> void {
    m_audioRecorderManager->stopRecording().get();
    m_sessionState.m_isRecording = false;
}

auto AppController::poll() -> Reaction {
    // The controller is the only reader of each set, as reading clears it
    const auto backendEvents { m_audioEngineManager->readBackendEvents() };
    const auto recordingEvents { m_audioRecorderManager->readRecordingEvents() };
    const auto loggingEvents { m_loggerManager->readLoggingEvents() };

    // Moved in and back: the device names aren't copied on every poll
    auto reacted { react(std::move(m_sessionState), backendEvents, recordingEvents, loggingEvents) };
    m_sessionState = std::move(reacted.first);
    apply(reacted.second);

    return std::move(reacted.second);
}

auto AppController::inputChannelName(const ae::audio_device::ChannelCount_t channel) -> std::string {
    return m_audioEngineManager->inputChannelName(channel).get();
}

auto AppController::inputChannelName(std::string channelName, const ae::audio_device::ChannelCount_t channel) -> bool {
    const auto isOwnName { utils::isSameFileName(channelName, inputChannelName(channel)) };

    if (not isOwnName and isChannelNameTaken(channelName)) {
        return false;
    }

    m_audioEngineManager->inputChannelName(std::move(channelName), channel).get();

    return true;
}

auto AppController::outputChannelName(const ae::audio_device::ChannelCount_t channel) -> std::string {
    return m_audioEngineManager->outputChannelName(channel).get();
}

auto AppController::outputChannelName(std::string channelName, const ae::audio_device::ChannelCount_t channel) -> bool {
    const auto isOwnName { utils::isSameFileName(channelName, outputChannelName(channel)) };

    if (not isOwnName and isChannelNameTaken(channelName)) {
        return false;
    }

    m_audioEngineManager->outputChannelName(std::move(channelName), channel).get();

    return true;
}

auto AppController::inputChannelRouting(std::pair<ae::audio_mixer::ChannelRouting, ae::audio_mixer::ChannelRouting> routing,
                                        const ae::audio_device::ChannelCount_t channel) const -> void {
    m_audioEngineManager->inputChannelRouting(std::move(routing), channel);
}

auto AppController::outputChannelRouting(ae::audio_mixer::ChannelRouting routing, const ae::audio_device::ChannelCount_t channel) const -> void {
    m_audioEngineManager->outputChannelRouting(std::move(routing), channel);
}

auto AppController::inputLevels(const std::span<float> inputLevels) const -> void {
    m_audioEngineManager->inputLevels(inputLevels);
}

auto AppController::outputLevels(const std::span<float> outputLevels) const -> void {
    m_audioEngineManager->outputLevels(outputLevels);
}

auto AppController::apply(const Reaction& reaction) -> void {
    for (const auto& logEntry : reaction.m_logEntries) {
        m_loggerManager->log(logger::LogLevel::Warning, LOG_ENTITY, logEntry);
    }

    if (reaction.m_stopRecording) {
        m_audioRecorderManager->stopRecording().get();
    }

    // Stopped already when its device was lost, but still running when its driver asked for a reset
    if (reaction.m_closeDevices) {
        m_audioEngineManager->stopStream().get();
    }
}

auto AppController::isChannelNameTaken(const std::string_view channelName) -> bool {
    const auto audioStreamParams { m_audioEngineManager->audioStreamParams().get() };

    if (not audioStreamParams.has_value()) {
        return false;
    }

    for (ae::audio_device::ChannelCount_t channel { 0 }; channel < audioStreamParams.value()->inputChannelCount(); ++channel) {
        if (utils::isSameFileName(channelName, inputChannelName(channel))) {
            return true;
        }
    }

    // An output strip is a couple of channels
    for (ae::audio_device::ChannelCount_t channel { 0 }; channel < audioStreamParams.value()->outputChannelCount() / 2; ++channel) {
        if (utils::isSameFileName(channelName, outputChannelName(channel))) {
            return true;
        }
    }

    return false;
}

auto makeAppController(ats::AsyncTaskScheduler& scheduler, const ae::audio_driver::AudioDriver audioDriver)
                -> std::expected<std::unique_ptr<AppController>, std::string> {
    auto loggerManager { makeLoggerManager(scheduler, LOGGER_THREAD_ID) };

    if (not loggerManager.has_value()) {
        return std::unexpected { std::move(loggerManager).error() };
    }

    auto audioEngineManager { makeAudioEngineManager(scheduler, AUDIO_ENGINE_THREAD_ID, *loggerManager.value(), audioDriver) };

    if (not audioEngineManager.has_value()) {
        return std::unexpected { std::move(audioEngineManager).error() };
    }

    auto audioRecorderManager { makeAudioRecorderManager(scheduler, AUDIO_RECORDER_THREAD_ID, *audioEngineManager.value()) };

    if (not audioRecorderManager.has_value()) {
        return std::unexpected { std::move(audioRecorderManager).error() };
    }

    try {
        return std::make_unique<AppController>(std::move(loggerManager).value(), std::move(audioEngineManager).value(),
                                               std::move(audioRecorderManager).value());
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what() } };
    }
}

}