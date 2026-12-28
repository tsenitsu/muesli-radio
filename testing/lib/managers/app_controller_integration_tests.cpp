#include <gtest/gtest.h>

import std;
import async_task_scheduler;
import audio_engine;
import app_controller;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

using namespace managers;

constexpr auto UNKNOWN_DRIVER { static_cast<ae::audio_driver::AudioDriver>(55) };

// The UI gets the innermost error, with nothing added on its way through the engine and the managers
TEST(AppController, forwardsTheErrorOfTheDriver) {
    const auto scheduler { ats::makeAsyncTaskScheduler(NUMBER_OF_THREADS).value() };
    const auto controller { makeAppController(*scheduler, std::array { UNKNOWN_DRIVER }) };

    ASSERT_FALSE(controller.has_value());
    EXPECT_EQ(controller.error(), "Audio driver unknown");
}

// As on a Linux system that has ALSA but not PulseAudio
TEST(AppController, startsWithTheFirstDriverThatWorks) {
    const auto scheduler { ats::makeAsyncTaskScheduler(NUMBER_OF_THREADS).value() };
    const auto controller { makeAppController(*scheduler, std::array { UNKNOWN_DRIVER, ae::audio_driver::AudioDriver::Null, UNKNOWN_DRIVER }) };

    ASSERT_TRUE(controller.has_value()) << controller.error();
    EXPECT_EQ(controller.value()->audioDriver(), ae::audio_driver::AudioDriver::Null);
}

// As when PulseAudio is selected in the settings of a system without it
TEST(AppController, keepsItsDriverWhenAnotherCannotStart) {
    const auto scheduler { ats::makeAsyncTaskScheduler(NUMBER_OF_THREADS).value() };
    const auto controller { makeAppController(*scheduler, std::array { ae::audio_driver::AudioDriver::Null }) };
    ASSERT_TRUE(controller.has_value()) << controller.error();

    EXPECT_FALSE(controller.value()->audioDriver(UNKNOWN_DRIVER).has_value());
    EXPECT_EQ(controller.value()->audioDriver(), ae::audio_driver::AudioDriver::Null);
}

// A device that can't be found fails the open before the running stream is touched: the devices stay open
TEST(AppController, failedOpenKeepsRunningDevices) {
    const auto scheduler { ats::makeAsyncTaskScheduler(NUMBER_OF_THREADS).value() };
    const auto controller { makeAppController(*scheduler, std::array { ae::audio_driver::AudioDriver::Null }) };
    ASSERT_TRUE(controller.has_value()) << controller.error();
    auto& appController { *controller.value() };

    // miniaudio's null input device, which needs no audio device or server
    const auto inputDevices { appController.inputAudioDeviceSummaryList() };
    ASSERT_TRUE(inputDevices.has_value()) << inputDevices.error();
    ASSERT_FALSE(inputDevices->empty());

    AudioStreamSettings streamSettings {};
    streamSettings.m_inputDeviceName = inputDevices->front().m_deviceName;
    streamSettings.m_bufferLength = 1024;
    streamSettings.m_sampleRate = 48000;

    EXPECT_FALSE(appController.areDevicesOpen());

    const auto opened { appController.openDevices(streamSettings) };
    ASSERT_TRUE(opened.has_value()) << opened.error();
    EXPECT_TRUE(appController.areDevicesOpen());

    streamSettings.m_inputDeviceName = "No such device";
    EXPECT_FALSE(appController.openDevices(streamSettings).has_value());
    EXPECT_TRUE(appController.areDevicesOpen());
}

TEST(AppController, refusesTheNameOfAnotherStrip) {
    const auto scheduler { ats::makeAsyncTaskScheduler(NUMBER_OF_THREADS).value() };
    const auto controller { makeAppController(*scheduler, std::array { ae::audio_driver::AudioDriver::Null }) };
    ASSERT_TRUE(controller.has_value()) << controller.error();
    auto& appController { *controller.value() };

    // miniaudio's null devices, which need no audio device or server
    AudioStreamSettings streamSettings {};
    streamSettings.m_inputDeviceName = appController.inputAudioDeviceSummaryList().value().at(0).m_deviceName;
    streamSettings.m_bufferLength = 1024;
    streamSettings.m_sampleRate = 48000;
    ASSERT_TRUE(appController.openDevices(streamSettings).has_value());

    // Free while no output is open
    EXPECT_TRUE(appController.inputChannelName("Output 0", 0));

    streamSettings.m_outputDeviceName = appController.outputAudioDeviceSummaryList().value().at(0).m_deviceName;
    ASSERT_TRUE(appController.openDevices(streamSettings).has_value());

    EXPECT_TRUE(appController.inputChannelName("Mic", 0));
    EXPECT_FALSE(appController.inputChannelName("Mic", 1));
    EXPECT_FALSE(appController.inputChannelName("mic", 1));
    EXPECT_FALSE(appController.inputChannelName("Output 1", 1));
    EXPECT_FALSE(appController.outputChannelName("Mic", 0));
    EXPECT_FALSE(appController.outputChannelName("Output 1", 0));

    // Refused, so they keep theirs
    EXPECT_EQ(appController.inputChannelName(1), "Input 1");
    EXPECT_EQ(appController.outputChannelName(0), "Output 0");

    // A strip's own name isn't another's, whatever its case
    EXPECT_TRUE(appController.inputChannelName("Mic", 0));
    EXPECT_TRUE(appController.inputChannelName("MIC", 0));
    EXPECT_EQ(appController.inputChannelName(0), "MIC");
}