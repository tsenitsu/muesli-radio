export module audio_recorder_manager;

import std;

import event_flags;
import task_manager;
import async_task_scheduler;
import audio_engine;
import audio_recorder;
import audio_engine_manager;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

namespace managers {

// What goes wrong while a recording runs: no call returns it
export enum class RecordingEvent {
    // The recording's audio could not be written, e.g. because the disk is full. It writes nothing more until it stops, and
    // then once more what its ring holds: raised again if that write fails too
    WriteFailed,
    // The recording's ring was full and dropped audio the engine sent: the recording misses it. The writes fell behind by more
    // than the ring holds, e.g. because the disk is slow, or stopped after WriteFailed. Raised with the next write that
    // succeeds, or as the recording stops
    FramesDropped,
    Count
};

export using RecordingEvents = event_flags::EventFlags<RecordingEvent>;

// Records what the engine processes: connects a ring to the engine, and writes what it receives to files. All of it runs on
// the manager's thread, so its state has no lock: only the recording events are read from other threads, and they need
// none. Wait for the result of startRecording() and stopRecording() before changing the stream: starting reads the mixer
// from the manager's thread, and makes a ring for the stream as it is then
export class AudioRecorderManager final: public ats::TaskManager {
public:
    AudioRecorderManager(ats::AsyncTaskScheduler& scheduler, unsigned int threadId, AudioEngineManager& audioEngineManager);
    ~AudioRecorderManager() override;

    // Stops the recording in progress, if any, then records into path. Each file is named after its strip and the time the
    // recording started: Input 0_2026-12-09T09-49-48Z.wav
    [[nodiscard]] auto startRecording(ae::audio_format::AudioFormat format, const std::filesystem::path& path) -> ats::Result<std::expected<void, std::string>>;
    [[nodiscard]] auto stopRecording() -> ats::Result<void>;

    // The recording events raised since the last call, e.g. a write that failed: see RecordingEvents::contains(). Those
    // raised before a recording started are discarded once it starts. From any thread, without a task. For a single
    // reader, since reading clears them
    [[nodiscard]] auto readRecordingEvents() -> event_flags::Events;

private:
    // What startRecording() and stopRecording() run on the manager's thread
    [[nodiscard]] auto beginRecording(ae::audio_format::AudioFormat format, const std::filesystem::path& path) -> std::expected<void, std::string>;
                  auto endRecording() -> void;

    // A file for each input strip routed among the channelCount input channels, a spare strip past them too, as any strip
    // can take any input channel. Returns a null recorder when no strip is
    [[nodiscard]] auto makeInputRecorder(ae::audio_device::ChannelCount_t channelCount,
                                         ae::audio_device::SampleRate_t sampleRate,
                                         ae::audio_format::AudioFormat format,
                                         const std::filesystem::path& path,
                                         std::string_view timestamp) const
                    -> std::expected<std::unique_ptr<ae::audio_recorder::AudioRecorder>, std::string>;

    // Used for both output and loopback streams; channelCount is the number of device channels.
    // Returns a null recorder when no output channel is routed
    [[nodiscard]] auto makeOutputRecorder(ae::audio_device::ChannelCount_t channelCount,
                                          ae::audio_device::SampleRate_t sampleRate,
                                          ae::audio_format::AudioFormat format,
                                          const std::filesystem::path& path,
                                          std::string_view timestamp) const
                    -> std::expected<std::unique_ptr<ae::audio_recorder::AudioRecorder>, std::string>;

    static constexpr std::chrono::milliseconds WRITE_INTERVAL { 500 };
    // Room for the audio of several intervals, so that a late write loses nothing
    static constexpr unsigned int RING_AUDIO_BUFFER_SECONDS { 4 };

    AudioEngineManager& m_audioEngineManager;
    std::unique_ptr<ae::ring_audio_buffer::RingAudioBuffer<float>> m_ringAudioBuffer;
    // The ring's connection to the engine, while there is a ring
    std::size_t m_connection;
    std::unique_ptr<ae::audio_recorder::AudioRecorder> m_inputRecorder;
    std::unique_ptr<ae::audio_recorder::AudioRecorder> m_outputRecorder;
    // Where the output channels start among the ring's channels
    ae::audio_device::ChannelCount_t m_firstOutputChannel;
    // Changes whenever a recording starts or stops: the write task of a recording runs while this holds its id
    std::uint64_t m_recordingId;
    RecordingEvents m_recordingEvents;
    // The frames the recording's ring dropped that FramesDropped already told: only new drops raise it again
    std::size_t m_reportedDroppedFrames;
};

export [[nodiscard]] auto makeAudioRecorderManager(ats::AsyncTaskScheduler& scheduler, unsigned int threadId,
    AudioEngineManager& audioEngineManager) -> std::expected<std::unique_ptr<AudioRecorderManager>, std::string>;

}
