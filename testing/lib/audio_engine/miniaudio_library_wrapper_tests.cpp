#include <gtest/gtest.h>

import std;
import audio_engine;

using namespace audio_engine;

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
