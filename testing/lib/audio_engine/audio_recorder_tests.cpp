#include <gtest/gtest.h>

import std;

import audio_recorder;
import channel_routing;
import audio_format;
import test_helpers;

using namespace audio_engine;

TEST(AudioRecorder, makeAudioRecorder) {
    const auto directory { test_helpers::makeTemporaryDirectory("audio-recorder-test") };
    ASSERT_TRUE(directory.has_value()) << directory.error();

    auto audioRecorderResult { audio_recorder::makeAudioRecorder(44100, audio_format::AudioFormat::SignedInt16,
        directory.value(), {}, { audio_mixer::ChannelRouting {audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } } }) };

    ASSERT_FALSE(audioRecorderResult.has_value());
    EXPECT_EQ(audioRecorderResult.error(), "No files provided");

    audioRecorderResult = audio_recorder::makeAudioRecorder(44100, audio_format::AudioFormat::SignedInt16, directory.value(),
                                                            { "test", "test" }, { audio_mixer::ChannelRouting {audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } },
                                                            audio_mixer::ChannelRouting {audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } }});

    ASSERT_FALSE(audioRecorderResult.has_value());
    EXPECT_EQ(audioRecorderResult.error(), "Duplicate file names provided");

    audioRecorderResult = audio_recorder::makeAudioRecorder(44100, audio_format::AudioFormat::SignedInt16,
                                                            directory.value(), { "test" }, {});

    ASSERT_FALSE(audioRecorderResult.has_value());
    EXPECT_EQ(audioRecorderResult.error(), "No routing list provided");

    audioRecorderResult = audio_recorder::makeAudioRecorder(44100, audio_format::AudioFormat::SignedInt16,
                                                            directory.value(), { "test1", "test2" }, { audio_mixer::ChannelRouting {audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } } });

    ASSERT_FALSE(audioRecorderResult.has_value());
    EXPECT_EQ(audioRecorderResult.error(), "Mismatch between number of files and number of channel routing");

    audioRecorderResult = audio_recorder::makeAudioRecorder(44100, audio_format::AudioFormat::SignedInt32, directory.value(),
                                                        { "test" }, { audio_mixer::ChannelRouting {audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } } });

    ASSERT_FALSE(audioRecorderResult.has_value());
    EXPECT_EQ(audioRecorderResult.error(), "Unsupported audio format");

    audioRecorderResult =  audio_recorder::makeAudioRecorder(44100, audio_format::AudioFormat::SignedInt16,
                                                             directory.value(), { "test" }, { audio_mixer::ChannelRouting {} });

    ASSERT_FALSE(audioRecorderResult.has_value());
    EXPECT_EQ(audioRecorderResult.error(), "No audio writers provided");

    audioRecorderResult =  audio_recorder::makeAudioRecorder(44100, audio_format::AudioFormat::SignedInt16,
                                                             directory.value(), { "test1", "test2" }, { audio_mixer::ChannelRouting {audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } }, audio_mixer::ChannelRouting {} });

    ASSERT_TRUE(audioRecorderResult.has_value());

    // Closes the file first: Windows doesn't remove an open file
    audioRecorderResult.value().reset();
    std::ignore = std::filesystem::remove_all(directory.value());
}

TEST(AudioRecorder, makeRoutedAudioRecorder) {
    const auto directory { test_helpers::makeTemporaryDirectory("routed-audio-recorder-test") };
    ASSERT_TRUE(directory.has_value()) << directory.error();

    // Nothing routed: nothing to record on that side, which isn't an error
    auto audioRecorderResult { audio_recorder::makeRoutedAudioRecorder(44100, audio_format::AudioFormat::SignedInt16,
                                                                       directory.value(), { "test1", "test2" },
                                                                       { audio_mixer::ChannelRouting {}, audio_mixer::ChannelRouting {} }, 2) };

    ASSERT_TRUE(audioRecorderResult.has_value()) << audioRecorderResult.error();
    EXPECT_EQ(audioRecorderResult.value(), nullptr);

    // Something routed: a recorder, as from makeAudioRecorder
    audioRecorderResult = audio_recorder::makeRoutedAudioRecorder(44100, audio_format::AudioFormat::SignedInt16,
                                                                  directory.value(), { "test1", "test2" },
                                                                  { audio_mixer::ChannelRouting { audio_mixer::Routing_t { 0 } }, audio_mixer::ChannelRouting {} }, 2);

    ASSERT_TRUE(audioRecorderResult.has_value()) << audioRecorderResult.error();
    EXPECT_NE(audioRecorderResult.value(), nullptr);

    // And makeAudioRecorder's errors
    audioRecorderResult = audio_recorder::makeRoutedAudioRecorder(44100, audio_format::AudioFormat::SignedInt16,
                                                                  directory.value(), { "test1", "test1" },
                                                                  { audio_mixer::ChannelRouting { audio_mixer::Routing_t { 0 } }, audio_mixer::ChannelRouting {} }, 2);

    ASSERT_FALSE(audioRecorderResult.has_value());
    EXPECT_EQ(audioRecorderResult.error(), "Duplicate file names provided");

    std::ignore = std::filesystem::remove_all(directory.value());
}

// The ring holds every channel of the engine's buffer: past a side's channels, a routing would record the other side's
TEST(AudioRecorder, routingPastTheChannels) {
    const auto directory { test_helpers::makeTemporaryDirectory("routing-past-channels-test") };
    ASSERT_TRUE(directory.has_value()) << directory.error();

    // A side with 2 channels: channel 2, and a pair that reaches it, are past them
    auto audioRecorderResult { audio_recorder::makeRoutedAudioRecorder(44100, audio_format::AudioFormat::SignedInt16, directory.value(),
        { "mono", "stereo" }, { audio_mixer::ChannelRouting { audio_mixer::Routing_t { 2 } },
                                audio_mixer::ChannelRouting { audio_mixer::Routing_t { 1 }, audio_mixer::Routing_t { 2 } } }, 2) };

    ASSERT_TRUE(audioRecorderResult.has_value()) << audioRecorderResult.error();
    EXPECT_EQ(audioRecorderResult.value(), nullptr);

    // Next to a routing among them, only that one gets a file
    audioRecorderResult = audio_recorder::makeRoutedAudioRecorder(44100, audio_format::AudioFormat::SignedInt16, directory.value(),
        { "inside", "outside" }, { audio_mixer::ChannelRouting { audio_mixer::Routing_t { 1 } },
                                   audio_mixer::ChannelRouting { audio_mixer::Routing_t { 2 } } }, 2);

    ASSERT_TRUE(audioRecorderResult.has_value()) << audioRecorderResult.error();
    EXPECT_NE(audioRecorderResult.value(), nullptr);
    EXPECT_TRUE(std::filesystem::exists(directory.value() / "inside.wav"));
    EXPECT_FALSE(std::filesystem::exists(directory.value() / "outside.wav"));

    // Closes the file first: Windows doesn't remove an open file
    audioRecorderResult.value().reset();
    std::ignore = std::filesystem::remove_all(directory.value());
}