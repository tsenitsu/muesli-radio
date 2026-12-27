#include <gtest/gtest.h>

import std;
import async_task_scheduler;
import audio_engine;
import logger_manager;
import audio_engine_manager;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

using namespace managers;

namespace {

// The scheduler threads makeAppController() gives these managers
constexpr unsigned int ENGINE_THREAD { 0 };
constexpr unsigned int LOGGER_THREAD { 2 };

}

// A stopped stream has closed its devices: it has no parameters anymore, stopping again does nothing, and a stream starts again
TEST(AudioEngineManager, stopStream) {
    const auto scheduler { ats::makeAsyncTaskScheduler(3).value() };
    const auto loggerManager { makeLoggerManager(*scheduler, LOGGER_THREAD).value() };
    const auto audioEngineManagerResult { makeAudioEngineManager(*scheduler, ENGINE_THREAD, *loggerManager, ae::audio_driver::AudioDriver::Null) };
    ASSERT_TRUE(audioEngineManagerResult.has_value()) << audioEngineManagerResult.error();
    auto& audioEngineManager { *audioEngineManagerResult.value() };

    // miniaudio's null input device, which needs no audio device or server
    const auto probed { audioEngineManager.probeDevices().get() };
    ASSERT_TRUE(probed.has_value()) << probed.error();
    const auto inputDevice { audioEngineManager.defaultInputAudioDeviceName().get() };
    ASSERT_TRUE(inputDevice.has_value()) << inputDevice.error();

    const auto started { audioEngineManager.startStream(inputDevice.value(), std::nullopt, std::nullopt, 1024, 48000).get() };
    ASSERT_TRUE(started.has_value()) << started.error();
    EXPECT_TRUE(audioEngineManager.audioStreamParams().get().has_value());

    audioEngineManager.stopStream().get();
    EXPECT_FALSE(audioEngineManager.audioStreamParams().get().has_value());

    // Nothing left to stop
    audioEngineManager.stopStream().get();

    const auto restarted { audioEngineManager.startStream(inputDevice.value(), std::nullopt, std::nullopt, 1024, 48000).get() };
    EXPECT_TRUE(restarted.has_value()) << restarted.error();
    EXPECT_TRUE(audioEngineManager.audioStreamParams().get().has_value());
}