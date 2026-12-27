module audio_recorder_manager;

import utils;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

namespace managers {

namespace {

// Raises FramesDropped in recordingEvents when the ring dropped frames since reportedDroppedFrames last caught up with it
auto reportDroppedFrames(const ae::ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer, std::size_t& reportedDroppedFrames,
                         RecordingEvents& recordingEvents) -> void {
    if (const auto droppedFrames { ringAudioBuffer.droppedFrames() }; droppedFrames != reportedDroppedFrames) {
        reportedDroppedFrames = droppedFrames;
        recordingEvents.raise(RecordingEvent::FramesDropped);
    }
}

// Writes what the ring receives every interval, as long as recordingInProgress is recordingId: the task that ends the
// recording writes what is left, and the ring and the recorders go with it. firstOutputChannel is where the output channels
// start among the ring's channels. A write that fails raises WriteFailed in recordingEvents, and ends the task. After one
// that succeeds, what the ring dropped meanwhile raises FramesDropped: see reportDroppedFrames()
ats::ResumableTask<void> writeRecording(const std::chrono::milliseconds interval,
                                        ae::ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer,
                                        const ae::audio_recorder::AudioRecorder* inputRecorder,
                                        const ae::audio_recorder::AudioRecorder* outputRecorder,
                                        const ae::audio_device::ChannelCount_t firstOutputChannel,
                                        const std::uint64_t& recordingInProgress,
                                        const std::uint64_t recordingId,
                                        RecordingEvents& recordingEvents,
                                        std::size_t& reportedDroppedFrames) {
    const auto audioBuffer { ae::audio_buffer::makeAudioBuffer<float>(0, 0) };
    auto triggerTime { std::chrono::steady_clock::now() + interval };

    while (recordingInProgress == recordingId) {
        if (std::chrono::steady_clock::now() >= triggerTime) {
            if (not ae::audio_recorder::writeAudio(ringAudioBuffer, inputRecorder, outputRecorder, firstOutputChannel, *audioBuffer)) {
                recordingEvents.raise(RecordingEvent::WriteFailed);
                co_return;
            }

            reportDroppedFrames(ringAudioBuffer, reportedDroppedFrames, recordingEvents);
            triggerTime = std::chrono::steady_clock::now() + interval;
        }

        co_await std::suspend_always {};
    }
}

}

AudioRecorderManager::AudioRecorderManager(ats::AsyncTaskScheduler& scheduler, const unsigned int threadId, AudioEngineManager& audioEngineManager)
  : TaskManager { scheduler, threadId },
    m_audioEngineManager { audioEngineManager },
    m_ringAudioBuffer { nullptr },
    m_connection { 0 },
    m_inputRecorder { nullptr },
    m_outputRecorder { nullptr },
    m_firstOutputChannel { 0 },
    m_recordingId { 0 },
    m_recordingEvents {},
    m_reportedDroppedFrames { 0 } {}

AudioRecorderManager::~AudioRecorderManager() {
    // Waits for the stop, and for the write task of the last recording, which ends on its next round
    std::ignore = stopRecording();
    waitForAllTasks();
}

auto AudioRecorderManager::startRecording(const ae::audio_format::AudioFormat format, const std::filesystem::path& path) -> ats::Result<std::expected<void, std::string>> {
    return enqueue([this, format, path] () { return beginRecording(format, path); });
}

auto AudioRecorderManager::stopRecording() -> ats::Result<void> {
    return enqueue([this] () { endRecording(); });
}

auto AudioRecorderManager::beginRecording(const ae::audio_format::AudioFormat format, const std::filesystem::path& path) -> std::expected<void, std::string> {
    endRecording();

    const auto audioStreamParamsResult { m_audioEngineManager.audioStreamParams().get() };

    if (not audioStreamParamsResult.has_value()) {
        return std::unexpected { audioStreamParamsResult.error() };
    }

    const auto& audioStreamParams { *audioStreamParamsResult.value() };
    const auto sampleRate { audioStreamParams.m_sampleRate };
    const auto inputChannelCount { audioStreamParams.inputChannelCount() };
    const auto outputChannelCount { audioStreamParams.outputChannelCount() };

    // One for all the files of the recording
    const auto timestamp { utils::fileNameTimestamp(std::chrono::system_clock::now()) };

    auto inputRecorderResult { makeInputRecorder(inputChannelCount, sampleRate, format, path, timestamp) };

    if (not inputRecorderResult.has_value()) {
        return std::unexpected { std::move(inputRecorderResult).error() };
    }

    auto outputRecorderResult { makeOutputRecorder(outputChannelCount, sampleRate, format, path, timestamp) };

    if (not outputRecorderResult.has_value()) {
        return std::unexpected { std::move(outputRecorderResult).error() };
    }

    auto inputRecorder { std::move(inputRecorderResult).value() };
    auto outputRecorder { std::move(outputRecorderResult).value() };

    if (not inputRecorder and not outputRecorder) {
        return std::unexpected { "No routing selected" };
    }

    // The ring takes every channel, as the engine's buffer lays them out: the input channels, then the output channels
    auto ringAudioBufferResult { ae::ring_audio_buffer::makeRingAudioBuffer<float>(inputChannelCount + outputChannelCount, sampleRate * RING_AUDIO_BUFFER_SECONDS) };

    if (not ringAudioBufferResult.has_value()) {
        return std::unexpected { std::format("Could not create the recording ring audio buffer: {}", ringAudioBufferResult.error()) };
    }

    auto ringAudioBuffer { std::move(ringAudioBufferResult).value() };

    auto connection { m_audioEngineManager.connectOutput(*ringAudioBuffer, 0).get() };

    if (not connection.has_value()) {
        return std::unexpected { std::move(connection).error() };
    }

    m_connection = connection.value();
    m_ringAudioBuffer = std::move(ringAudioBuffer);
    m_inputRecorder = std::move(inputRecorder);
    m_outputRecorder = std::move(outputRecorder);
    m_firstOutputChannel = inputChannelCount;
    // The new ring has dropped nothing yet
    m_reportedDroppedFrames = 0;
    const auto recordingId { ++m_recordingId };

    // Resumed on the manager's thread from its next round on, between the other tasks
    std::unique_ptr<ats::AsyncTask> writeTask { ats::makeResumableTask<void>(writeRecording(WRITE_INTERVAL, *m_ringAudioBuffer,
        m_inputRecorder.get(), m_outputRecorder.get(), m_firstOutputChannel, m_recordingId, recordingId, m_recordingEvents, m_reportedDroppedFrames)) };

    enqueueTasks(std::move(writeTask));

    // What was raised before is about earlier recordings, e.g. the last write of the one endRecording() stopped above. None
    // of this one's is lost: its write task runs from the manager's next round on
    std::ignore = m_recordingEvents.read();

    return {};
}

auto AudioRecorderManager::endRecording() -> void {
    if (not m_ringAudioBuffer) {
        return;
    }

    // Once the engine no longer writes to the ring, what it holds is written a last time, here: the write task runs on this
    // thread too, so it can't be waited for. It ends on its next round, without touching the recording again
    m_audioEngineManager.disconnect(m_connection).get();
    ++m_recordingId;

    const auto audioBuffer { ae::audio_buffer::makeAudioBuffer<float>(0, 0) };

    if (not ae::audio_recorder::writeAudio(*m_ringAudioBuffer, m_inputRecorder.get(), m_outputRecorder.get(), m_firstOutputChannel, *audioBuffer)) {
        m_recordingEvents.raise(RecordingEvent::WriteFailed);
    }

    // What the ring dropped since the write task last told it, now that the engine no longer writes to it
    reportDroppedFrames(*m_ringAudioBuffer, m_reportedDroppedFrames, m_recordingEvents);

    // Closes the files
    m_inputRecorder.reset();
    m_outputRecorder.reset();
    m_ringAudioBuffer.reset();
}

auto AudioRecorderManager::readRecordingEvents() -> event_flags::Events {
    return m_recordingEvents.read();
}

auto AudioRecorderManager::makeInputRecorder(const ae::audio_device::ChannelCount_t channelCount,
                                             const ae::audio_device::SampleRate_t sampleRate,
                                             const ae::audio_format::AudioFormat format,
                                             const std::filesystem::path& path,
                                             const std::string_view timestamp) const
                -> std::expected<std::unique_ptr<ae::audio_recorder::AudioRecorder>, std::string> {
    std::vector<ae::audio_mixer::ChannelRouting> routingList {};
    // Every name task is enqueued before the first one is waited for: the engine's thread runs them back to back
    std::vector<ats::Result<std::string>> fileNameResults {};

    // Every strip, as any of them can take any input channel. Only a routed one gets a file, so only those names must differ
    for (ae::audio_device::ChannelCount_t channel { 0 }; channel < ae::AudioEngine::MAX_INPUT_CHANNELS; ++channel) {
        const auto routing { m_audioEngineManager.inputChannelRouting(channel).first };

        if (not routing.isMono() and not routing.isStereo()) {
            continue;
        }

        routingList.push_back(routing);
        fileNameResults.push_back(m_audioEngineManager.inputChannelName(channel));
    }

    std::vector<std::string> fileNames {};

    for (const auto& fileNameResult : fileNameResults) {
        fileNames.push_back(std::format("{}_{}", fileNameResult.get(), timestamp));
    }

    auto inputAudioRecorder { ae::audio_recorder::makeRoutedAudioRecorder(sampleRate, format, path, fileNames, routingList, channelCount) };

    if (not inputAudioRecorder.has_value()) {
        return std::unexpected { std::format("Could not create input audio recorder: {}", inputAudioRecorder.error()) };
    }

    return std::move(inputAudioRecorder).value();
}

auto AudioRecorderManager::makeOutputRecorder(const ae::audio_device::ChannelCount_t channelCount,
                                              const ae::audio_device::SampleRate_t sampleRate,
                                              const ae::audio_format::AudioFormat format,
                                              const std::filesystem::path& path,
                                              const std::string_view timestamp) const
                -> std::expected<std::unique_ptr<ae::audio_recorder::AudioRecorder>, std::string> {
    std::vector<ae::audio_mixer::ChannelRouting> routingList {};
    // Every name task is enqueued before the first one is waited for: the engine's thread runs them back to back
    std::vector<ats::Result<std::string>> fileNameResults {};

    // Output audio is always stereo, so for each couple of channels we get 1 mixer channel. Only a routed one gets a file, so
    // only those names must differ
    for (ae::audio_device::ChannelCount_t channel { 0 }; channel < channelCount / 2; ++channel) {
        const auto routing { m_audioEngineManager.outputChannelRouting(channel) };

        if (not routing.isMono() and not routing.isStereo()) {
            continue;
        }

        routingList.push_back(routing);
        fileNameResults.push_back(m_audioEngineManager.outputChannelName(channel));
    }

    std::vector<std::string> fileNames {};

    for (const auto& fileNameResult : fileNameResults) {
        fileNames.push_back(std::format("{}_{}", fileNameResult.get(), timestamp));
    }

    auto outputAudioRecorder { ae::audio_recorder::makeRoutedAudioRecorder(sampleRate, format, path, fileNames, routingList, channelCount) };

    if (not outputAudioRecorder.has_value()) {
        return std::unexpected { std::format("Could not create output audio recorder: {}", outputAudioRecorder.error()) };
    }

    return std::move(outputAudioRecorder).value();
}

auto makeAudioRecorderManager(ats::AsyncTaskScheduler& scheduler,
                              const unsigned int threadId,
                              AudioEngineManager& audioEngineManager) -> std::expected<std::unique_ptr<AudioRecorderManager>, std::string> {
    try {
        return std::make_unique<AudioRecorderManager>(scheduler, threadId, audioEngineManager);
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what() } };
    }
}

}
