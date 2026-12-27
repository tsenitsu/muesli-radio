#include <gtest/gtest.h>

import std;
import async_task_scheduler;
import audio_engine;
import event_flags;
import logger_manager;
import audio_engine_manager;
import audio_recorder_manager;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

using namespace managers;

namespace {

// One scheduler thread per manager, as in makeAppController()
constexpr unsigned int kEngineThread { 0 };
constexpr unsigned int kRecorderThread { 1 };
constexpr unsigned int kLoggerThread { 2 };

constexpr ae::audio_device::SampleRate_t kSampleRate { 48000 };
// The ring of a recording holds that much audio
constexpr double kRingSeconds { 4.0 };

class TemporaryDirectory final {
public:
    TemporaryDirectory()
     :  m_path { std::filesystem::temp_directory_path() / std::format("managers-tests-{}-{}",
                    testing::UnitTest::GetInstance()->current_test_info()->test_suite_name(),
                    testing::UnitTest::GetInstance()->current_test_info()->name()) } {
        std::filesystem::remove_all(m_path);
        std::filesystem::create_directories(m_path);
    }

    ~TemporaryDirectory() {
        std::error_code ec {};
        std::filesystem::remove_all(m_path, ec);
    }

    TemporaryDirectory(const TemporaryDirectory&) = delete;
    auto operator=(const TemporaryDirectory&) -> TemporaryDirectory& = delete;

    [[nodiscard]] auto path() const -> const std::filesystem::path& { return m_path; }

private:
    std::filesystem::path m_path;
};

auto hasEvent(const event_flags::Events events, const RecordingEvent event) -> bool {
    return RecordingEvents::contains(events, event);
}

// The files that the recordings into folder made, sorted by name
auto recordedFiles(const std::filesystem::path& folder) -> std::vector<std::filesystem::path> {
    std::vector<std::filesystem::path> files {};

    for (const auto& entry : std::filesystem::directory_iterator { folder })
        files.push_back(entry.path());

    std::ranges::sort(files);

    return files;
}

// The managers on a running stream from miniaudio's null input device, which needs no audio device or server. It runs in
// real time, with the most channels a stream takes: the stream takes no output, so that the engine and the recordings have
// half as many
class AudioRecorderManagerTest : public testing::Test {
protected:
    auto SetUp() -> void override {
        m_scheduler = ats::makeAsyncTaskScheduler(3).value();
        m_loggerManager = makeLoggerManager(*m_scheduler, kLoggerThread).value();

        auto audioEngineManager { makeAudioEngineManager(*m_scheduler, kEngineThread, *m_loggerManager, ae::audio_driver::AudioDriver::Null) };
        ASSERT_TRUE(audioEngineManager.has_value()) << audioEngineManager.error();
        m_audioEngineManager = std::move(audioEngineManager).value();

        const auto probed { m_audioEngineManager->probeDevices().get() };
        ASSERT_TRUE(probed.has_value()) << probed.error();

        const auto inputDevice { m_audioEngineManager->defaultInputAudioDeviceName().get() };
        ASSERT_TRUE(inputDevice.has_value()) << inputDevice.error();

        const auto started { m_audioEngineManager->startStream(inputDevice.value(), std::nullopt, std::nullopt, 1024, kSampleRate).get() };
        ASSERT_TRUE(started.has_value()) << started.error();

        m_audioRecorderManager = makeAudioRecorderManager(*m_scheduler, kRecorderThread, *m_audioEngineManager).value();
    }

    // Input channel 0 recorded alone, to a mono file
    auto routeInputChannel() const -> void {
        m_audioEngineManager->inputChannelRouting({ ae::audio_mixer::ChannelRouting { ae::audio_mixer::Routing_t { 0 } }, ae::audio_mixer::ChannelRouting {} }, 0);
    }

    // A stream with an output too, for the tests that need output strips: strip 0 is recorded, to a stereo file
    auto startDuplexStream() const -> void {
        const auto started { m_audioEngineManager->startStream(m_audioEngineManager->defaultInputAudioDeviceName().get().value(),
            m_audioEngineManager->defaultOutputAudioDeviceName().get().value(), std::nullopt, 1024, kSampleRate).get() };
        ASSERT_TRUE(started.has_value()) << started.error();

        m_audioEngineManager->outputChannelRouting(ae::audio_mixer::ChannelRouting { ae::audio_mixer::Routing_t { 0 }, ae::audio_mixer::Routing_t { 1 } }, 0);
    }

    [[nodiscard]] auto startRecording(const std::filesystem::path& folder) const -> std::expected<void, std::string> {
        return m_audioRecorderManager->startRecording(ae::audio_format::AudioFormat::Float32, folder).get();
    }

    // The recorder's thread runs nothing else meanwhile, its write task included
    auto blockRecorderThread(const std::chrono::milliseconds duration) const -> void {
        m_scheduler->enqueueTask(ats::makeAtomicTask([duration] () { std::this_thread::sleep_for(duration); }), kRecorderThread);
    }

    // The recording events read until event is among them, or until timeout
    [[nodiscard]] auto waitForEvent(const RecordingEvent event, const std::chrono::milliseconds timeout) const -> event_flags::Events {
        event_flags::Events events { 0 };
        const auto deadline { std::chrono::steady_clock::now() + timeout };

        while (not hasEvent(events, event) and std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds { 50 });
            events |= m_audioRecorderManager->readRecordingEvents();
        }

        return events;
    }

    // Declared first, so that it goes last, once the recorder closed its files
    TemporaryDirectory m_directory {};
    // In the order they are made: each manager goes before what it uses, and the scheduler, whose threads run them, last
    std::unique_ptr<ats::AsyncTaskScheduler> m_scheduler;
    std::unique_ptr<LoggerManager> m_loggerManager;
    std::unique_ptr<AudioEngineManager> m_audioEngineManager;
    std::unique_ptr<AudioRecorderManager> m_audioRecorderManager;
};

}

TEST_F(AudioRecorderManagerTest, refusesToRecordWhenNothingIsRouted) {
    EXPECT_FALSE(startRecording(m_directory.path()).has_value());
    EXPECT_TRUE(recordedFiles(m_directory.path()).empty());
}

// The start of the recording is the same in the names of all its files, inputs and outputs
TEST_F(AudioRecorderManagerTest, filesAreNamedAfterTheirStripAndTheStartOfTheRecording) {
    startDuplexStream();
    routeInputChannel();

    ASSERT_TRUE(startRecording(m_directory.path()).has_value());
    m_audioRecorderManager->stopRecording().get();

    const auto files { recordedFiles(m_directory.path()) };
    ASSERT_EQ(files.size(), 2u);

    const auto inputFile { files[0].filename().string() };
    ASSERT_TRUE(std::regex_match(inputFile, std::regex { R"(Input 0_\d{4}-\d{2}-\d{2}T\d{2}-\d{2}-\d{2}Z\.wav)" })) << inputFile;
    EXPECT_EQ(files[1].filename().string(), "Output 0" + inputFile.substr(inputFile.find('_')));
}

TEST_F(AudioRecorderManagerTest, recordingAgainKeepsTheEarlierFiles) {
    routeInputChannel();

    ASSERT_TRUE(startRecording(m_directory.path()).has_value());
    m_audioRecorderManager->stopRecording().get();

    // The names tell the time to the second
    std::this_thread::sleep_for(std::chrono::seconds { 1 });
    ASSERT_TRUE(startRecording(m_directory.path()).has_value());
    m_audioRecorderManager->stopRecording().get();

    EXPECT_EQ(recordedFiles(m_directory.path()).size(), 2u);
}

// Only a routed strip gets a file: one with no routing may share its name
TEST_F(AudioRecorderManagerTest, unroutedStripsMayShareAName) {
    routeInputChannel();
    m_audioEngineManager->inputChannelName("Input 0", 1).get();

    ASSERT_TRUE(startRecording(m_directory.path()).has_value());
    m_audioRecorderManager->stopRecording().get();

    EXPECT_EQ(recordedFiles(m_directory.path()).size(), 1u);
}

TEST_F(AudioRecorderManagerTest, unroutedOutputStripsMayShareAName) {
    startDuplexStream();
    m_audioEngineManager->outputChannelName("Output 0", 1).get();

    const auto started { startRecording(m_directory.path()) };
    ASSERT_TRUE(started.has_value()) << started.error();
    m_audioRecorderManager->stopRecording().get();

    EXPECT_EQ(recordedFiles(m_directory.path()).size(), 1u);
}

TEST_F(AudioRecorderManagerTest, stoppingClosesTheFiles) {
    routeInputChannel();
    ASSERT_TRUE(startRecording(m_directory.path()).has_value());

    std::this_thread::sleep_for(std::chrono::milliseconds { 1500 });
    m_audioRecorderManager->stopRecording().get();

    const auto files { recordedFiles(m_directory.path()) };
    ASSERT_EQ(files.size(), 1u);
    const auto& file { files[0] };
    const auto size { std::filesystem::file_size(file) };
    // More than a header
    EXPECT_GT(size, 4096u);

    // Nothing goes to it anymore
    std::this_thread::sleep_for(std::chrono::milliseconds { 700 });
    EXPECT_EQ(std::filesystem::file_size(file), size);
    EXPECT_EQ(m_audioRecorderManager->readRecordingEvents(), 0u);
}

TEST_F(AudioRecorderManagerTest, startingAgainStopsTheRecordingInProgress) {
    const auto first { m_directory.path() / "first" };
    const auto second { m_directory.path() / "second" };
    std::filesystem::create_directories(first);
    std::filesystem::create_directories(second);
    routeInputChannel();

    ASSERT_TRUE(startRecording(first).has_value());
    std::this_thread::sleep_for(std::chrono::milliseconds { 1500 });
    ASSERT_TRUE(startRecording(second).has_value());

    const auto firstFile { recordedFiles(first).at(0) };
    const auto firstSize { std::filesystem::file_size(firstFile) };
    EXPECT_GT(firstSize, 4096u);

    // The first recording is closed, while the second one records
    std::this_thread::sleep_for(std::chrono::milliseconds { 1500 });
    EXPECT_EQ(std::filesystem::file_size(firstFile), firstSize);
    EXPECT_GT(std::filesystem::file_size(recordedFiles(second).at(0)), 4096u);

    m_audioRecorderManager->stopRecording().get();
}

// When the writes fall behind by more than the ring holds, it drops audio: the write after tells it
TEST_F(AudioRecorderManagerTest, framesDroppedTellsThatTheRingDroppedAudio) {
    routeInputChannel();

    // How fast the null stream runs here: in slow builds, e.g. with sanitizers, filling the ring may take too long
    const auto probe { m_directory.path() / "probe" };
    std::filesystem::create_directories(probe);
    ASSERT_TRUE(startRecording(probe).has_value());
    const auto probeStart { std::chrono::steady_clock::now() };
    std::this_thread::sleep_for(std::chrono::milliseconds { 2000 });
    m_audioRecorderManager->stopRecording().get();
    const std::chrono::duration<double> probeDuration { std::chrono::steady_clock::now() - probeStart };
    // Mono float frames: the header is negligible
    const auto framesPerSecond { static_cast<double>(std::filesystem::file_size(recordedFiles(probe).at(0))) / 4.0 / probeDuration.count() };

    if (framesPerSecond < 0.5 * kSampleRate) {
        GTEST_SKIP() << std::format("The null stream runs at {:.0f}% of real time here", 100.0 * framesPerSecond / kSampleRate);
    }

    // Long enough to fill the ring, with room to spare
    const auto block { std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::duration<double> { 1.5 * kRingSeconds * kSampleRate / framesPerSecond }) };

    ASSERT_TRUE(startRecording(m_directory.path()).has_value());
    blockRecorderThread(block);

    // The write after the block goes through the whole ring, which takes a while
    const auto events { waitForEvent(RecordingEvent::FramesDropped, block + std::chrono::seconds { 30 }) };
    EXPECT_TRUE(hasEvent(events, RecordingEvent::FramesDropped));
    EXPECT_FALSE(hasEvent(events, RecordingEvent::WriteFailed));

    m_audioRecorderManager->stopRecording().get();
}

// /dev/full stands for a full disk: a file can be opened on it, but no write to it succeeds
#ifdef __linux__
namespace {

auto fillUp(const std::filesystem::path& folder) -> void {
    std::filesystem::create_directories(folder);

    // Under the names a recording that starts over the next seconds would give the file of input channel 0
    const auto now { std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()) };

    for (auto second { 0 }; second < 10; ++second)
        std::filesystem::create_symlink("/dev/full", folder / std::format("Input 0_{:%Y-%m-%dT%H-%M-%SZ}.wav", now + std::chrono::seconds { second }));
}

}

TEST_F(AudioRecorderManagerTest, writeFailedTellsThatTheAudioCouldNotBeWritten) {
    const auto full { m_directory.path() / "full" };
    fillUp(full);
    routeInputChannel();

    ASSERT_TRUE(startRecording(full).has_value());
    EXPECT_TRUE(hasEvent(waitForEvent(RecordingEvent::WriteFailed, std::chrono::seconds { 10 }), RecordingEvent::WriteFailed));

    // The write task ended, and the ring kept what came since: the last write, as the recording stops, fails too
    std::this_thread::sleep_for(std::chrono::milliseconds { 300 });
    m_audioRecorderManager->stopRecording().get();
    EXPECT_TRUE(hasEvent(m_audioRecorderManager->readRecordingEvents(), RecordingEvent::WriteFailed));
}

TEST_F(AudioRecorderManagerTest, startingDiscardsTheEventsOfEarlierRecordings) {
    const auto full { m_directory.path() / "full" };
    fillUp(full);
    routeInputChannel();

    ASSERT_TRUE(startRecording(full).has_value());
    ASSERT_TRUE(hasEvent(waitForEvent(RecordingEvent::WriteFailed, std::chrono::seconds { 10 }), RecordingEvent::WriteFailed));

    // Starting again stops the first recording, whose last write raises WriteFailed once more: the new recording discards it
    std::this_thread::sleep_for(std::chrono::milliseconds { 300 });
    ASSERT_TRUE(startRecording(m_directory.path()).has_value());
    EXPECT_EQ(m_audioRecorderManager->readRecordingEvents(), 0u);

    m_audioRecorderManager->stopRecording().get();
}
#endif
