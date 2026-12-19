#include <gtest/gtest.h>

import std;
import async_task_scheduler;
import audio_engine;
import app_controller;

namespace ae = audio_engine;
namespace ats = async_task_scheduler;

using namespace managers;

// A device that can't be found fails the open before the running stream is touched: the devices stay open
TEST(AppController, failedOpenKeepsRunningDevices) {
    const auto scheduler { ats::makeAsyncTaskScheduler(NUMBER_OF_THREADS).value() };
    const auto controller { makeAppController(*scheduler, ae::audio_driver::AudioDriver::Null) };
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