module audio_recorder_manager;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

namespace managers {

namespace {

// Writes what the ring receives every interval until isRecording turns false, then one last time.
// firstOutputChannel is where the output channels start among the ring's channels
ats::ResumableTask<void> writeRecording(const std::chrono::milliseconds interval,
                                        ae::ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer,
                                        const ae::audio_recorder::AudioRecorder* inputRecorder,
                                        const ae::audio_recorder::AudioRecorder* outputRecorder,
                                        const ae::audio_device::ChannelCount_t firstOutputChannel,
                                        const std::atomic_bool& isRecording) {
    const auto audioBuffer { ae::audio_buffer::makeAudioBuffer<float>(0, 0) };
    auto triggerTime { std::chrono::steady_clock::now() + interval };

    while (isRecording.load(std::memory_order_acquire)) {
        if (std::chrono::steady_clock::now() >= triggerTime) {
            if (not ae::audio_recorder::writeAudio(ringAudioBuffer, inputRecorder, outputRecorder, firstOutputChannel, *audioBuffer)) {
                co_return;
            }

            triggerTime = std::chrono::steady_clock::now() + interval;
        }

        co_await std::suspend_always {};
    }

    // What arrived since the last write, up to the moment recording stopped
    std::ignore = ae::audio_recorder::writeAudio(ringAudioBuffer, inputRecorder, outputRecorder, firstOutputChannel, *audioBuffer);
}

}

AudioRecorderManager::AudioRecorderManager(ats::AsyncTaskScheduler& scheduler, AudioEngineManager& audioEngineManager)
  : TaskManager { scheduler },
    m_audioEngineManager { audioEngineManager },
    m_ringAudioBuffer { nullptr },
    m_inputRecorder { nullptr },
    m_outputRecorder { nullptr },
    m_isRecording { false },
    m_writeTaskDependency { std::nullopt } {}

AudioRecorderManager::~AudioRecorderManager() {
    stopRecording();
    waitForAllTasks();
}

auto AudioRecorderManager::startRecording(const ae::audio_format::AudioFormat format, const std::filesystem::path& path) -> std::expected<void, std::string> {
    stopRecording();

    const auto audioStreamParamsResult { m_audioEngineManager.audioStreamParams().get() };

    if (not audioStreamParamsResult.has_value()) {
        return std::unexpected { audioStreamParamsResult.error() };
    }

    const auto& audioStreamParams { *audioStreamParamsResult.value() };
    const auto sampleRate { audioStreamParams.m_sampleRate };
    const auto inputChannelCount { ae::audio_stream_params::inputChannelCount(audioStreamParams) };
    const auto outputChannelCount { ae::audio_stream_params::outputChannelCount(audioStreamParams) };

    auto inputRecorderResult { makeInputRecorder(inputChannelCount, sampleRate, format, path) };

    if (not inputRecorderResult.has_value()) {
        return std::unexpected { std::move(inputRecorderResult).error() };
    }

    auto outputRecorderResult { makeOutputRecorder(outputChannelCount, sampleRate, format, path) };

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

    if (auto connectResult { m_audioEngineManager.connectOutput(*ringAudioBuffer, 0) }; not connectResult.has_value()) {
        return std::unexpected { std::move(connectResult).error() };
    }

    m_ringAudioBuffer = std::move(ringAudioBuffer);
    m_inputRecorder = std::move(inputRecorder);
    m_outputRecorder = std::move(outputRecorder);
    m_isRecording.store(true, std::memory_order_release);

    // The write task never touches the audio library, so it can run on any thread
    std::unique_ptr<ats::AsyncTask> writeTask { ats::makeResumableTask<void>(writeRecording(WRITE_INTERVAL, *m_ringAudioBuffer,
        m_inputRecorder.get(), m_outputRecorder.get(), inputChannelCount, m_isRecording)) };
    m_writeTaskDependency = writeTask->dependency();

    enqueueTasks(std::move(writeTask));

    return {};
}

auto AudioRecorderManager::stopRecording() -> void {
    if (not m_ringAudioBuffer) {
        return;
    }

    // Once the engine no longer writes to the ring, the write task writes what it holds a last time
    m_audioEngineManager.disconnect(*m_ringAudioBuffer);
    m_isRecording.store(false, std::memory_order_release);

    if (m_writeTaskDependency.has_value()) {
        m_writeTaskDependency->wait();
    }

    m_writeTaskDependency.reset();

    // Closes the files
    m_inputRecorder.reset();
    m_outputRecorder.reset();
    m_ringAudioBuffer.reset();
}

auto AudioRecorderManager::makeInputRecorder(const ae::audio_device::ChannelCount_t channelCount,
                                             const ae::audio_device::SampleRate_t sampleRate,
                                             const ae::audio_format::AudioFormat format,
                                             const std::filesystem::path& path) const
                -> std::expected<std::unique_ptr<ae::audio_recorder::AudioRecorder>, std::string> {
    std::vector<ae::audio_mixer::ChannelRouting> routingList {};
    // Every name task is enqueued before the first one is waited for, so they all run in the same scheduler round
    std::vector<ats::Result<std::string>> fileNameResults {};

    for (ae::audio_device::ChannelCount_t channel { 0 }; channel < channelCount; ++channel) {
        routingList.push_back(m_audioEngineManager.inputChannelRouting(channel).first);
        fileNameResults.push_back(m_audioEngineManager.inputChannelName(channel));
    }

    std::vector<std::string> fileNames {};

    for (const auto& fileNameResult : fileNameResults) {
        fileNames.push_back(fileNameResult.get());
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
                                              const std::filesystem::path& path) const
                -> std::expected<std::unique_ptr<ae::audio_recorder::AudioRecorder>, std::string> {
    std::vector<ae::audio_mixer::ChannelRouting> routingList {};
    // Every name task is enqueued before the first one is waited for, so they all run in the same scheduler round
    std::vector<ats::Result<std::string>> fileNameResults {};

    // Output audio is always stereo, so for each couple of channels we get 1 mixer channel
    for (ae::audio_device::ChannelCount_t channel { 0 }; channel < channelCount / 2; ++channel) {
        routingList.push_back(m_audioEngineManager.outputChannelRouting(channel));
        fileNameResults.push_back(m_audioEngineManager.outputChannelName(channel));
    }

    std::vector<std::string> fileNames {};

    for (const auto& fileNameResult : fileNameResults) {
        fileNames.push_back(fileNameResult.get());
    }

    auto outputAudioRecorder { ae::audio_recorder::makeRoutedAudioRecorder(sampleRate, format, path, fileNames, routingList, channelCount) };

    if (not outputAudioRecorder.has_value()) {
        return std::unexpected { std::format("Could not create output audio recorder: {}", outputAudioRecorder.error()) };
    }

    return std::move(outputAudioRecorder).value();
}

auto makeAudioRecorderManager(ats::AsyncTaskScheduler& scheduler,
                              AudioEngineManager& audioEngineManager) -> std::expected<std::unique_ptr<AudioRecorderManager>, std::string> {
    try {
        return std::make_unique<AudioRecorderManager>(scheduler, audioEngineManager);
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what() } };
    }
}

}
