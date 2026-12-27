module audio_recorder_manager;

import utils;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

namespace managers {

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

    auto inputRecorderResult { makeRecorder(ae::audio_device::AudioDeviceType::Input, inputChannelCount, sampleRate, format, path, timestamp) };

    if (not inputRecorderResult.has_value()) {
        return std::unexpected { std::format("Could not create input audio recorder: {}", inputRecorderResult.error()) };
    }

    auto outputRecorderResult { makeRecorder(ae::audio_device::AudioDeviceType::Output, outputChannelCount, sampleRate, format, path, timestamp) };

    if (not outputRecorderResult.has_value()) {
        return std::unexpected { std::format("Could not create output audio recorder: {}", outputRecorderResult.error()) };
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
    ++m_recordingId;

    // Resumed on the manager's thread from its next round on, between the other tasks
    std::unique_ptr<ats::AsyncTask> writeTask { ats::makeResumableTask<void>(writeRecording(m_recordingId)) };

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
    reportDroppedFrames();

    // Closes the files
    m_inputRecorder.reset();
    m_outputRecorder.reset();
    m_ringAudioBuffer.reset();
}

auto AudioRecorderManager::writeRecording(const std::uint64_t recordingId) -> ats::ResumableTask<void> {
    const auto audioBuffer { ae::audio_buffer::makeAudioBuffer<float>(0, 0) };
    auto triggerTime { std::chrono::steady_clock::now() + WRITE_INTERVAL };

    while (m_recordingId == recordingId) {
        if (std::chrono::steady_clock::now() >= triggerTime) {
            if (not ae::audio_recorder::writeAudio(*m_ringAudioBuffer, m_inputRecorder.get(), m_outputRecorder.get(), m_firstOutputChannel, *audioBuffer)) {
                m_recordingEvents.raise(RecordingEvent::WriteFailed);
                co_return;
            }

            reportDroppedFrames();
            triggerTime = std::chrono::steady_clock::now() + WRITE_INTERVAL;
        }

        co_await std::suspend_always {};
    }
}

auto AudioRecorderManager::reportDroppedFrames() -> void {
    if (const auto droppedFrames { m_ringAudioBuffer->droppedFrames() }; droppedFrames != m_reportedDroppedFrames) {
        m_reportedDroppedFrames = droppedFrames;
        m_recordingEvents.raise(RecordingEvent::FramesDropped);
    }
}

auto AudioRecorderManager::readRecordingEvents() -> event_flags::Events {
    return m_recordingEvents.read();
}

auto AudioRecorderManager::makeRecorder(const ae::audio_device::AudioDeviceType deviceType,
                                        const ae::audio_device::ChannelCount_t channelCount,
                                        const ae::audio_device::SampleRate_t sampleRate,
                                        const ae::audio_format::AudioFormat format,
                                        const std::filesystem::path& path,
                                        const std::string_view timestamp) const
                -> std::expected<std::unique_ptr<ae::audio_recorder::AudioRecorder>, std::string> {
    const auto isInput { deviceType == ae::audio_device::AudioDeviceType::Input };
    // Every input strip, as any of them can take any input channel. An output strip is a couple of channels
    const auto stripCount { isInput ? ae::AudioEngine::MAX_INPUT_CHANNELS : channelCount / 2 };

    std::vector<ae::audio_mixer::ChannelRouting> routingList {};
    // Every name task is enqueued before the first one is waited for: the engine's thread runs them back to back
    std::vector<ats::Result<std::string>> fileNameResults {};

    for (ae::audio_device::ChannelCount_t strip { 0 }; strip < stripCount; ++strip) {
        const auto routing { isInput ? m_audioEngineManager.inputChannelRouting(strip).first : m_audioEngineManager.outputChannelRouting(strip) };

        // Only a routed strip gets a file, so only those names must differ
        if (not routing.isMono() and not routing.isStereo()) {
            continue;
        }

        routingList.push_back(routing);
        fileNameResults.push_back(isInput ? m_audioEngineManager.inputChannelName(strip) : m_audioEngineManager.outputChannelName(strip));
    }

    std::vector<std::string> fileNames {};

    for (const auto& fileNameResult : fileNameResults) {
        fileNames.push_back(std::format("{}_{}", fileNameResult.get(), timestamp));
    }

    return ae::audio_recorder::makeRoutedAudioRecorder(sampleRate, format, path, fileNames, routingList, channelCount);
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
