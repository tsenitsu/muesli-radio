export module audio_recorder_manager;

import std;

import task_manager;
import async_task_scheduler;
import audio_engine;
import audio_recorder;
import audio_engine_manager;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

namespace managers {

// Records what the engine processes: connects a ring to the engine, and writes what it receives to files. All of it runs on
// the manager's thread, so its state has no lock. Wait for the result of startRecording() and stopRecording() before
// changing the stream: starting reads the mixer from the manager's thread, and makes a ring for the stream as it is then
export class AudioRecorderManager final: public ats::TaskManager {
public:
    AudioRecorderManager(ats::AsyncTaskScheduler& scheduler, unsigned int threadId, AudioEngineManager& audioEngineManager);
    ~AudioRecorderManager() override;

    // Stops the recording in progress, if any, then records into path
    [[nodiscard]] auto startRecording(ae::audio_format::AudioFormat format, const std::filesystem::path& path) -> ats::Result<std::expected<void, std::string>>;
    [[nodiscard]] auto stopRecording() -> ats::Result<void>;

private:
    // What startRecording() and stopRecording() run on the manager's thread
    [[nodiscard]] auto beginRecording(ae::audio_format::AudioFormat format, const std::filesystem::path& path) -> std::expected<void, std::string>;
                  auto endRecording() -> void;

    // Returns a null recorder when no input channel is routed
    [[nodiscard]] auto makeInputRecorder(ae::audio_device::ChannelCount_t channelCount,
                                         ae::audio_device::SampleRate_t sampleRate,
                                         ae::audio_format::AudioFormat format,
                                         const std::filesystem::path& path) const
                    -> std::expected<std::unique_ptr<ae::audio_recorder::AudioRecorder>, std::string>;

    // Used for both output and loopback streams; channelCount is the number of device channels.
    // Returns a null recorder when no output channel is routed
    [[nodiscard]] auto makeOutputRecorder(ae::audio_device::ChannelCount_t channelCount,
                                          ae::audio_device::SampleRate_t sampleRate,
                                          ae::audio_format::AudioFormat format,
                                          const std::filesystem::path& path) const
                    -> std::expected<std::unique_ptr<ae::audio_recorder::AudioRecorder>, std::string>;

    static constexpr std::chrono::milliseconds WRITE_INTERVAL { 500 };
    // Room for the audio of several intervals, so that a late write loses nothing
    static constexpr unsigned int RING_AUDIO_BUFFER_SECONDS { 4 };

    AudioEngineManager& m_audioEngineManager;
    std::unique_ptr<ae::ring_audio_buffer::RingAudioBuffer<float>> m_ringAudioBuffer;
    std::unique_ptr<ae::audio_recorder::AudioRecorder> m_inputRecorder;
    std::unique_ptr<ae::audio_recorder::AudioRecorder> m_outputRecorder;
    // Where the output channels start among the ring's channels
    ae::audio_device::ChannelCount_t m_firstOutputChannel;
    // Changes whenever a recording starts or stops: the write task of a recording runs while this holds its id
    std::uint64_t m_recordingId;
};

export [[nodiscard]] auto makeAudioRecorderManager(ats::AsyncTaskScheduler& scheduler, unsigned int threadId,
    AudioEngineManager& audioEngineManager) -> std::expected<std::unique_ptr<AudioRecorderManager>, std::string>;

}
