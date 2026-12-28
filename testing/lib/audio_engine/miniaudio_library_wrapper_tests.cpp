#include <gtest/gtest.h>
#include <miniaudio.h>

import std;
import audio_engine;

using namespace audio_engine;

TEST(MiniaudioLibraryWrapperTests, makeAudioLibraryWrapper) {
    audio_library_wrapper::BackendEvents backendEvents {};

    const auto wrapperResult { audio_library_wrapper::makeAudioLibraryWrapper<audio_library_wrapper::MiniaudioLibraryWrapper>(
                                   [] (auto, auto, auto) {}, static_cast<audio_driver::AudioDriver>(55), backendEvents) };

    ASSERT_FALSE(wrapperResult.has_value());
    EXPECT_EQ(wrapperResult.error(), "Error initializing the audio engine: Audio driver unknown");
}

// miniaudio's null backend has one device of each type
TEST(MiniaudioLibraryWrapperTests, probeDevices) {
    audio_library_wrapper::BackendEvents backendEvents {};

    const auto wrapperResult { audio_library_wrapper::makeAudioLibraryWrapper<audio_library_wrapper::MiniaudioLibraryWrapper>(
                                   [] (auto, auto, auto) {}, audio_driver::AudioDriver::Null, backendEvents) };
    ASSERT_TRUE(wrapperResult.has_value());

    const auto devices { wrapperResult.value()->probeDevices() };
    ASSERT_TRUE(devices.has_value());
    ASSERT_EQ(devices->size(), std::size_t { 2 });

    EXPECT_EQ(devices->at(0)->m_type, audio_device::AudioDeviceType::Output);
    EXPECT_EQ(devices->at(0)->m_deviceName, "NULL Playback Device");
    EXPECT_EQ(devices->at(1)->m_type, audio_device::AudioDeviceType::Input);
    EXPECT_EQ(devices->at(1)->m_deviceName, "NULL Capture Device");
}

// The null backend lists a device without formats too, as miniaudio lists an ALSA device that can't be opened
TEST(MiniaudioLibraryWrapperTests, probeDevicesSkipsABrokenDevice) {
    static const auto listNullDevices { ma_device_backend_null->onContextEnumerateDevices };
    ma_device_backend_null->onContextEnumerateDevices = [] (ma_context* context, const ma_enum_devices_callback_proc callback, void* userData) {
        ma_device_info brokenDevice {};
        brokenDevice.id.nullbackend = 1;
        callback(ma_device_type_playback, &brokenDevice, userData);
        return listNullDevices(context, callback, userData);
    };

    audio_library_wrapper::BackendEvents backendEvents {};
    const auto wrapperResult { audio_library_wrapper::makeAudioLibraryWrapper<audio_library_wrapper::MiniaudioLibraryWrapper>(
                                   [] (auto, auto, auto) {}, audio_driver::AudioDriver::Null, backendEvents) };
    const auto devices { wrapperResult.value()->probeDevices() };

    ma_device_backend_null->onContextEnumerateDevices = listNullDevices;

    ASSERT_TRUE(devices.has_value()) << devices.error();
    ASSERT_EQ(devices->size(), 2u);
    EXPECT_EQ(devices->at(0)->m_deviceName, "NULL Playback Device");
    EXPECT_EQ(devices->at(1)->m_deviceName, "NULL Capture Device");
}

// miniaudio also reports the stops the wrapper asks for, which are no backend events. With miniaudio's null backend
TEST(MiniaudioLibraryWrapperTests, requestedStopsRaiseNoBackendEvents) {
    audio_library_wrapper::BackendEvents backendEvents {};

    auto wrapperResult { audio_library_wrapper::makeAudioLibraryWrapper<audio_library_wrapper::MiniaudioLibraryWrapper>(
                             [] (auto, auto, auto) {}, audio_driver::AudioDriver::Null, backendEvents) };
    ASSERT_TRUE(wrapperResult.has_value());
    auto& wrapper { *wrapperResult.value() };

    const auto devices { wrapper.probeDevices() };
    ASSERT_TRUE(devices.has_value());

    const auto output { std::ranges::find(devices.value(), audio_device::AudioDeviceType::Output, [] (const auto& device) { return device->m_type; }) };
    ASSERT_NE(output, std::ranges::end(devices.value()));

    const auto params { audio_stream_params::makeAudioStreamParams(48000, audio_format::AudioFormat::Float32, 1024, 3, std::nullopt,
                                                                   audio_stream_params::DeviceSelection { (*output)->m_deviceId, 2 }) };
    ASSERT_TRUE(params.has_value());

    ASSERT_TRUE(wrapper.openStream(*params.value(), [] (auto&, auto&) {}));
    EXPECT_TRUE(wrapper.startStream());
    EXPECT_TRUE(wrapper.stopStream());
    EXPECT_TRUE(wrapper.startStream());

    // Closing a running stream stops it first
    wrapper.closeStream();

    EXPECT_EQ(backendEvents.read(), 0u);
}
