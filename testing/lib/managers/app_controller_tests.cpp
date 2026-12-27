#include <gtest/gtest.h>

import std;
import audio_engine;
import event_flags;
import logger;
import audio_recorder_manager;
import app_controller;

namespace ae = audio_engine;

using namespace managers;

namespace {

using ae::audio_library_wrapper::BackendEvent;
using ae::audio_library_wrapper::BackendEvents;
using logger::LoggingEvent;
using logger::LoggingEvents;

// A session with its devices open, as openDevices() leaves it
auto openSession() -> SessionState {
    SessionState state {};
    state.m_streamSettings = AudioStreamSettings {};
    state.m_streamSettings->m_outputDeviceName = "Output";
    return state;
}

// A session that records, as startRecording() leaves it
auto recordingSession() -> SessionState {
    auto state { openSession() };
    state.m_isRecording = true;
    return state;
}

auto isEmpty(const Reaction& reaction) -> bool {
    return not reaction.m_stopRecording and not reaction.m_closeDevices and reaction.m_messages.empty()
           and reaction.m_logEntries.empty();
}

}

TEST(AppController, reactsToNothing) {
    const auto [state, reaction] { react(recordingSession(), 0, 0, 0) };

    EXPECT_TRUE(isEmpty(reaction));
    EXPECT_TRUE(state.m_streamSettings.has_value());
    EXPECT_TRUE(state.m_isRecording);
}

// The device went away while recording: the recording stops, and the devices close
TEST(AppController, deviceLost) {
    const auto [state, reaction] { react(recordingSession(), BackendEvents::bit(BackendEvent::DeviceLost), 0, 0) };

    EXPECT_TRUE(reaction.m_stopRecording);
    EXPECT_TRUE(reaction.m_closeDevices);
    EXPECT_EQ(reaction.m_messages.size(), std::size_t { 1 });
    EXPECT_FALSE(state.m_streamSettings.has_value());
    EXPECT_FALSE(state.m_isRecording);
}

// Without devices open, the backend's events come from a stream that is gone already
TEST(AppController, backendEventsWithoutDevices) {
    const auto backendEvents { BackendEvents::bit(BackendEvent::DeviceLost) | BackendEvents::bit(BackendEvent::SettingsChanged)
                               | BackendEvents::bit(BackendEvent::Dropout) };

    const auto [state, reaction] { react(SessionState {}, backendEvents, 0, 0) };

    EXPECT_TRUE(isEmpty(reaction));
    EXPECT_FALSE(state.m_streamSettings.has_value());
}

// The driver asks for a reset: the recording stops, and the devices close
TEST(AppController, settingsChanged) {
    const auto backendEvents { BackendEvents::bit(BackendEvent::SettingsChanged) | BackendEvents::bit(BackendEvent::Dropout) };

    const auto [state, reaction] { react(recordingSession(), backendEvents, 0, 0) };

    EXPECT_TRUE(reaction.m_stopRecording);
    EXPECT_TRUE(reaction.m_closeDevices);
    // Only the close is told: the dropout came from the stream that goes
    EXPECT_EQ(reaction.m_messages.size(), std::size_t { 1 });
    EXPECT_FALSE(state.m_streamSettings.has_value());
    EXPECT_FALSE(state.m_isRecording);
}

// A dropout is told once per stream, and logged every time
TEST(AppController, dropoutToldOnce) {
    const auto dropout { BackendEvents::bit(BackendEvent::Dropout) };

    const auto [firstState, firstReaction] { react(openSession(), dropout, 0, 0) };
    EXPECT_EQ(firstReaction.m_messages.size(), std::size_t { 1 });
    EXPECT_EQ(firstReaction.m_logEntries.size(), std::size_t { 1 });
    EXPECT_TRUE(firstState.m_hasReportedDropout);

    const auto [secondState, secondReaction] { react(firstState, dropout, 0, 0) };
    EXPECT_TRUE(secondReaction.m_messages.empty());
    EXPECT_EQ(secondReaction.m_logEntries.size(), std::size_t { 1 });
    EXPECT_TRUE(secondState.m_hasReportedDropout);
}

// The stream keeps running through these: they are only logged
TEST(AppController, loggedOnlyBackendEvents) {
    const auto backendEvents { BackendEvents::bit(BackendEvent::Rerouted) | BackendEvents::bit(BackendEvent::LatenciesChanged) };

    const auto [state, reaction] { react(openSession(), backendEvents, 0, 0) };

    EXPECT_FALSE(reaction.m_stopRecording or reaction.m_closeDevices);
    EXPECT_TRUE(reaction.m_messages.empty());
    EXPECT_EQ(reaction.m_logEntries.size(), std::size_t { 2 });
    EXPECT_TRUE(state.m_streamSettings.has_value());
}

// A write that failed stops the recording, and is told also when it is the last one, once the recording stopped
TEST(AppController, writeFailed) {
    const auto writeFailed { RecordingEvents::bit(RecordingEvent::WriteFailed) };

    const auto [recordingState, recordingReaction] { react(recordingSession(), 0, writeFailed, 0) };
    EXPECT_TRUE(recordingReaction.m_stopRecording);
    EXPECT_EQ(recordingReaction.m_messages.size(), std::size_t { 1 });
    EXPECT_FALSE(recordingState.m_isRecording);

    const auto [stoppedState, stoppedReaction] { react(openSession(), 0, writeFailed, 0) };
    EXPECT_FALSE(stoppedReaction.m_stopRecording);
    EXPECT_EQ(stoppedReaction.m_messages.size(), std::size_t { 1 });
    EXPECT_FALSE(stoppedState.m_isRecording);
}

// Stopping the recording writes what is left, which fails too: that isn't told again
TEST(AppController, writeFailedToldOnce) {
    const auto writeFailed { RecordingEvents::bit(RecordingEvent::WriteFailed) };

    const auto [firstState, firstReaction] { react(recordingSession(), 0, writeFailed, 0) };
    EXPECT_EQ(firstReaction.m_messages.size(), std::size_t { 1 });
    EXPECT_TRUE(firstState.m_hasReportedWriteFailure);

    const auto [secondState, secondReaction] { react(firstState, 0, writeFailed, 0) };
    EXPECT_TRUE(isEmpty(secondReaction));
    EXPECT_TRUE(secondState.m_hasReportedWriteFailure);
}

// Dropped frames are told once per recording, which goes on, and logged every time
TEST(AppController, framesDroppedToldOnce) {
    const auto framesDropped { RecordingEvents::bit(RecordingEvent::FramesDropped) };

    const auto [firstState, firstReaction] { react(recordingSession(), 0, framesDropped, 0) };
    EXPECT_FALSE(firstReaction.m_stopRecording);
    EXPECT_EQ(firstReaction.m_messages.size(), std::size_t { 1 });
    EXPECT_TRUE(firstState.m_isRecording);

    const auto [secondState, secondReaction] { react(firstState, 0, framesDropped, 0) };
    EXPECT_TRUE(secondReaction.m_messages.empty());
    EXPECT_EQ(secondReaction.m_logEntries.size(), std::size_t { 1 });
    EXPECT_TRUE(secondState.m_hasReportedDroppedFrames);
}

// Logging failures are told once per run, and never logged
TEST(AppController, loggingFailureToldOnce) {
    const auto [firstState, firstReaction] { react(SessionState {}, 0, 0, LoggingEvents::bit(LoggingEvent::ConsoleFallback)) };
    EXPECT_EQ(firstReaction.m_messages.size(), std::size_t { 1 });
    EXPECT_TRUE(firstReaction.m_logEntries.empty());
    EXPECT_TRUE(firstState.m_hasReportedLoggingFailure);

    const auto [secondState, secondReaction] { react(firstState, 0, 0, LoggingEvents::bit(LoggingEvent::WriteFailed)) };
    EXPECT_TRUE(isEmpty(secondReaction));
    EXPECT_TRUE(secondState.m_hasReportedLoggingFailure);
}