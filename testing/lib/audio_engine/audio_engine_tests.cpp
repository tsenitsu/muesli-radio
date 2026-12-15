#include <gtest/gtest.h>
#include <gmock/gmock.h>

import std;
import audio_engine;
import audio_recorder;
import test_helpers;

using namespace audio_engine;

class AudioLibraryWrapperMock final: public audio_library_wrapper::AudioLibraryWrapper {
public:
    AudioLibraryWrapperMock([[maybe_unused]] const audio_library_wrapper::LogCallback& callback, [[maybe_unused]] const audio_driver::AudioDriver audioDriver,
                            audio_library_wrapper::BackendEvents& backendEvents) : AudioLibraryWrapper(nullptr, backendEvents) {}

    MOCK_METHOD((std::expected<std::vector<std::unique_ptr<const audio_device::AudioDevice>>, std::string>), probeDevices, (), (override));
    MOCK_METHOD((std::expected<audio_driver::AudioDriver, std::string>), audioDriver, (), (const, override));
    MOCK_METHOD(bool, openStream, (const audio_stream_params::AudioStreamParams& audioStreamParams, const audio_library_wrapper::AudioCallback& audioCallback), (override));
    MOCK_METHOD(void, closeStream, (), (override));
    MOCK_METHOD(bool, startStream, (), (override));
    MOCK_METHOD(bool, stopStream, (), (override));
    MOCK_METHOD(bool, isStreamOpen, (),  (const, override));
    MOCK_METHOD(bool, isStreamRunning, (), (const, override));

    using AudioLibraryWrapper::m_backendEvents;
};

class AudioEngineMock final: public AudioEngine {
public:
    // As makeAudioEngine() does, with a wrapper that raises its events in backendEvents too
    explicit AudioEngineMock(audio_library_wrapper::BackendEvents& backendEvents)
     :  AudioEngine { nullptr, std::make_unique<AudioLibraryWrapperMock>(nullptr, audio_driver::availableAudioDrivers[0], backendEvents), backendEvents } {}

    using AudioEngine::getAudioDevice;
    using AudioEngine::isSampleRateAllowed;
    using AudioEngine::isBufferLengthAllowed;
    using AudioEngine::openStream;
    using AudioEngine::closeStream;
    using AudioEngine::processInput;
    using AudioEngine::process;
    using AudioEngine::audioDeviceSummaryList;

    using AudioEngine::m_allowedSampleRates;
    using AudioEngine::m_allowedBufferLengths;
    using AudioEngine::m_audioDevices;
    using AudioEngine::m_audioLibraryWrapper;
    using AudioEngine::m_audioStreamParams;
    using AudioEngine::m_processedInputBuffer;
    using AudioEngine::m_audioMixer;
    using AudioEngine::m_buffer;
    using AudioEngine::m_firstOutputChannel;
    using AudioEngine::m_inputAudioStats;
    using AudioEngine::m_outputAudioStats;
};

class AudioEngineTest: public testing::Test {
protected:
    // Declared before the engine, as AudioEngineManager declares them, so that they outlive it
    audio_library_wrapper::BackendEvents m_backendEvents {};
    AudioEngineMock m_audioEngineMock { m_backendEvents };
};

auto makeInputDevice() -> auto { return audio_device::makeAudioDevice(test_helpers::makeDeviceId(1), "input", false,
                    audio_device::AudioDeviceType::Input, std::vector { audio_device::NativeDataFormat { 0, audio_format::AudioFormat::Float32, 2, 2, 44100, 44100 } }).value(); }

auto makeOutputDevice() -> auto { return audio_device::makeAudioDevice(test_helpers::makeDeviceId(2), "output", false,
                    audio_device::AudioDeviceType::Output, std::vector { audio_device::NativeDataFormat { 0, audio_format::AudioFormat::Float32, 2, 2, 44100, 44100 } }).value(); }

auto makeDefaultInputDevice() -> auto { return audio_device::makeAudioDevice(test_helpers::makeDeviceId(1), "defaultInput", true,
                    audio_device::AudioDeviceType::Input, std::vector { audio_device::NativeDataFormat { 0, audio_format::AudioFormat::Float32, 2, 2, 44100, 44100 } }).value(); }

auto makeDefaultOutputDevice() -> auto { return audio_device::makeAudioDevice(test_helpers::makeDeviceId(2), "defaultOutput", true,
                    audio_device::AudioDeviceType::Output, std::vector { audio_device::NativeDataFormat { 0, audio_format::AudioFormat::Float32, 2, 2, 44100, 44100 } }).value(); }

// Every call to the device succeeds, as many times as the test makes it
auto allowDeviceCalls(AudioEngineMock& audioEngineMock) -> void {
    auto& wrapper { static_cast<AudioLibraryWrapperMock&>(*audioEngineMock.m_audioLibraryWrapper) };

    EXPECT_CALL(wrapper, isStreamOpen).WillRepeatedly(testing::Return(true));
    EXPECT_CALL(wrapper, isStreamRunning).WillRepeatedly(testing::Return(true));
    EXPECT_CALL(wrapper, startStream).WillRepeatedly(testing::Return(true));
    EXPECT_CALL(wrapper, stopStream).WillRepeatedly(testing::Return(true));
    EXPECT_CALL(wrapper, openStream(testing::_, testing::_)).WillRepeatedly(testing::Return(true));
    EXPECT_CALL(wrapper, closeStream).Times(testing::AnyNumber());
}

// Empties the ring, which must hold frames frames, every channel at its constant level
auto expectRing(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer, const std::vector<float>& levels,
                const audio_stream_params::BufferLength_t frames) -> void {
    const auto buffer { audio_buffer::makeAudioBuffer<float>(0, 0) };

    ASSERT_TRUE(ringAudioBuffer.dequeue(*buffer));
    ASSERT_EQ(buffer->bufferLength(), frames);
    ASSERT_EQ(buffer->numberOfChannels(), levels.size());

    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < buffer->numberOfChannels(); ++channel) {
        EXPECT_TRUE(std::ranges::all_of(buffer->view(channel).m_leftMono, [&levels, channel] (const float sample) { return sample == levels[channel]; }))
            << "Channel " << channel;
    }
}

TEST_F(AudioEngineTest, getDefaultAudioDevice) {
    EXPECT_EQ(m_audioEngineMock.defaultInputAudioDeviceName(), std::unexpected { "Audio device not found" });
    EXPECT_EQ(m_audioEngineMock.defaultOutputAudioDeviceName(), std::unexpected { "Audio device not found" });

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    EXPECT_EQ(m_audioEngineMock.defaultInputAudioDeviceName(), std::unexpected { "Audio device not found" });
    EXPECT_EQ(m_audioEngineMock.defaultOutputAudioDeviceName(), std::unexpected { "Audio device not found" });

    m_audioEngineMock.m_audioDevices.push_back(makeDefaultInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeDefaultOutputDevice());

    EXPECT_EQ(m_audioEngineMock.defaultInputAudioDeviceName(), (std::expected<std::string, std::string> { "defaultInput" }));
    EXPECT_EQ(m_audioEngineMock.defaultOutputAudioDeviceName(), (std::expected<std::string, std::string> { "defaultOutput" }));
}

TEST_F(AudioEngineTest, getAudioDevice) {

    EXPECT_EQ(m_audioEngineMock.getAudioDevice("input", audio_device::AudioDeviceType::Input), std::unexpected { "Audio device not found" });

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());

    EXPECT_EQ(***m_audioEngineMock.getAudioDevice("input", audio_device::AudioDeviceType::Input), *makeInputDevice());
    EXPECT_EQ(m_audioEngineMock.getAudioDevice("input", audio_device::AudioDeviceType::Output), std::unexpected { "Audio device not found" });
    EXPECT_EQ(m_audioEngineMock.getAudioDevice("output", audio_device::AudioDeviceType::Output), std::unexpected { "Audio device not found" });

    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    EXPECT_EQ(***m_audioEngineMock.getAudioDevice("output", audio_device::AudioDeviceType::Output), *makeOutputDevice());
    EXPECT_EQ(m_audioEngineMock.getAudioDevice("output", audio_device::AudioDeviceType::Input), std::unexpected { "Audio device not found" });
    EXPECT_EQ(m_audioEngineMock.getAudioDevice("non existing device", audio_device::AudioDeviceType::Input), std::unexpected { "Audio device not found" });
}

TEST_F(AudioEngineTest, audioDeviceSummaryList) {
    int callCount = 0;

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), probeDevices)
        .Times(6)
        .WillRepeatedly([&callCount]() -> std::expected<std::vector<std::unique_ptr<const audio_device::AudioDevice>>, std::string> {
            std::vector<std::unique_ptr<const audio_device::AudioDevice>> devices;

            if (callCount == 2 || callCount == 3) {
                devices.push_back(makeInputDevice());
            }

            else if (callCount == 4 || callCount == 5) {
                devices.push_back(makeInputDevice());
                devices.push_back(makeOutputDevice());
            }

            callCount++;
            return devices;
        });

    EXPECT_EQ(m_audioEngineMock.audioDeviceSummaryList(audio_device::AudioDeviceType::Input), (std::vector<audio_device::AudioDeviceSummary> {}));
    EXPECT_EQ(m_audioEngineMock.audioDeviceSummaryList(audio_device::AudioDeviceType::Output), (std::vector<audio_device::AudioDeviceSummary> {}));

    EXPECT_EQ(m_audioEngineMock.audioDeviceSummaryList(audio_device::AudioDeviceType::Input), (std::vector { { audio_device::AudioDeviceSummary { "input", 2 } } }));
    EXPECT_EQ(m_audioEngineMock.audioDeviceSummaryList(audio_device::AudioDeviceType::Output), (std::vector<audio_device::AudioDeviceSummary> {}));

    EXPECT_EQ(m_audioEngineMock.audioDeviceSummaryList(audio_device::AudioDeviceType::Input), (std::vector { { audio_device::AudioDeviceSummary { "input", 2 } } }));
    EXPECT_EQ(m_audioEngineMock.audioDeviceSummaryList(audio_device::AudioDeviceType::Output), (std::vector { { audio_device::AudioDeviceSummary { "output", 2 } } }));
}

TEST_F(AudioEngineTest, isSampleRateAllowed) {
    for (const auto sampleRate: m_audioEngineMock.m_allowedSampleRates) {
        EXPECT_TRUE(m_audioEngineMock.isSampleRateAllowed(sampleRate));
    }

    EXPECT_FALSE(m_audioEngineMock.isSampleRateAllowed(96000));
    EXPECT_FALSE(m_audioEngineMock.isSampleRateAllowed(32000));
}

TEST_F(AudioEngineTest, isBufferLengthAllowed) {
    for (const auto bufferLength: m_audioEngineMock.m_allowedBufferLengths) {
        EXPECT_TRUE(m_audioEngineMock.isBufferLengthAllowed(bufferLength));
    }

    EXPECT_FALSE(m_audioEngineMock.isBufferLengthAllowed(512));
    EXPECT_FALSE(m_audioEngineMock.isBufferLengthAllowed(8193));
}

TEST_F(AudioEngineTest, startStream) {
    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), isStreamOpen)
        .Times(6)
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), isStreamRunning)
        .Times(6)
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), startStream)
        .Times(3)
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), stopStream)
        .Times(6)
        .WillOnce(testing::Return(false))
        .WillOnce(testing::Return(true))
        .WillOnce(testing::Return(false))
        .WillOnce(testing::Return(true))
        .WillOnce(testing::Return(false))
        .WillOnce(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), openStream(testing::_, testing::_))
        .Times(3)
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), closeStream)
        .Times(3);

    EXPECT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, 2048, 96000), std::unexpected { std::string { "Sample rate 96000 is not allowed" } });
    EXPECT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, 1234, 44100), std::unexpected { std::string { "Buffer length 1234 is not allowed" } });
    EXPECT_EQ(m_audioEngineMock.startStream(std::nullopt, std::nullopt, std::nullopt, 2048, 44100), std::unexpected { std::string { "Error creating stream params: No devices provided" } });
    EXPECT_EQ(m_audioEngineMock.startStream("input", std::nullopt, std::nullopt, 2048, 44100), std::unexpected { std::string { "Could not find input device input: Audio device not found" } });
    EXPECT_EQ(m_audioEngineMock.startStream(std::nullopt, "output", std::nullopt, 2048, 44100), std::unexpected { std::string { "Could not find output device output: Audio device not found" } });

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    const auto inputChannels { m_audioEngineMock.m_audioDevices[0]->m_nativeDataFormats[0].m_maxChannels };

    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());
    const auto outputChannels { m_audioEngineMock.m_audioDevices[1]->m_nativeDataFormats[0].m_maxChannels };

    EXPECT_EQ(m_audioEngineMock.startStream("input", std::nullopt, std::nullopt, 2048, 44100), std::unexpected { std::string { "Could not close running stream" } });
    EXPECT_EQ(m_audioEngineMock.startStream("input", std::nullopt, std::nullopt, 2048, 44100), (std::expected<void, std::string> {}));
    EXPECT_EQ(m_audioEngineMock.startStream(std::nullopt, "output", std::nullopt, 2048, 44100), std::unexpected { std::string { "Could not close running stream" } });
    EXPECT_EQ(m_audioEngineMock.startStream(std::nullopt, "output", std::nullopt, 2048, 44100), (std::expected<void, std::string> {}));
    EXPECT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, 2048, 44100), std::unexpected { std::string { "Could not close running stream" } });
    EXPECT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, 2048, 44100), (std::expected<void, std::string> {}));

    for (audio_device::ChannelCount_t channel { 0 }; channel < inputChannels; ++channel) {
        const std::string& inputChannelName { std::format ("Input channel {}", channel) };
        EXPECT_EQ(m_audioEngineMock.m_audioMixer->inputName(channel), inputChannelName);
    }

    // Output channels are stereo, so we have to divide by 2
    for (audio_device::ChannelCount_t channel { 0 }; channel < outputChannels / 2; ++channel) {
        const std::string& outputChannelName { std::format ("Output channel {}", channel) };
        EXPECT_EQ(m_audioEngineMock.m_audioMixer->outputName(channel), outputChannelName);
    }

    EXPECT_EQ(m_audioEngineMock.m_inputAudioStats.size(), inputChannels);
    EXPECT_EQ(m_audioEngineMock.m_outputAudioStats.size(), outputChannels);

    // The engine's buffer: the input channels, then the output channels
    EXPECT_EQ(m_audioEngineMock.m_firstOutputChannel, inputChannels);
    EXPECT_EQ(m_audioEngineMock.m_buffer->numberOfChannels(), inputChannels + outputChannels);
}

TEST_F(AudioEngineTest, openStream) {
    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), startStream)
        .Times(2)
        .WillOnce(testing::Return(true))
        .WillOnce(testing::Return(false));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), openStream(testing::_, testing::_))
        .Times(3)
        .WillOnce(testing::Return(true))
        .WillOnce(testing::Return(false))
        .WillOnce(testing::Return(true));

    // Only the stream that opened but didn't start is closed again
    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), closeStream)
        .Times(1);

    m_audioEngineMock.m_audioStreamParams = audio_stream_params::makeAudioStreamParams(44100, audio_format::AudioFormat::Float32,
        2048, 3, audio_stream_params::DeviceSelection { test_helpers::makeDeviceId(1), 2 }).value();

    EXPECT_EQ(m_audioEngineMock.openStream(), true);
    EXPECT_EQ(m_audioEngineMock.openStream(), false);
    EXPECT_EQ(m_audioEngineMock.openStream(), false);
}

// What was raised before a stream started is about earlier streams, or comes from drivers that ask for a reset while their
// stream opens
TEST_F(AudioEngineTest, openStreamDiscardsEarlierBackendEvents) {
    auto& wrapper { static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper) };

    EXPECT_CALL(wrapper, openStream(testing::_, testing::_))
        .WillOnce([&wrapper] (auto&, auto&) {
            wrapper.m_backendEvents.raise(audio_library_wrapper::BackendEvent::SettingsChanged);
            return true;
        });

    EXPECT_CALL(wrapper, startStream).WillOnce(testing::Return(true));

    m_audioEngineMock.m_audioStreamParams = audio_stream_params::makeAudioStreamParams(44100, audio_format::AudioFormat::Float32,
        2048, 3, audio_stream_params::DeviceSelection { test_helpers::makeDeviceId(1), 2 }).value();

    // A device the previous stream lost, and a reset request while the new stream opens
    wrapper.m_backendEvents.raise(audio_library_wrapper::BackendEvent::DeviceLost);
    EXPECT_TRUE(m_audioEngineMock.openStream());
    EXPECT_EQ(m_backendEvents.read(), 0u);

    // Once the stream runs, its events are kept
    wrapper.m_backendEvents.raise(audio_library_wrapper::BackendEvent::Dropout);
    EXPECT_EQ(m_backendEvents.read(), audio_library_wrapper::BackendEvents::bit(audio_library_wrapper::BackendEvent::Dropout));
}

TEST_F(AudioEngineTest, closeStream) {
    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), isStreamOpen)
        .Times(4)
        .WillOnce(testing::Return(false))
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), isStreamRunning)
        .Times(3)
        .WillOnce(testing::Return(false))
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), stopStream)
        .Times(2)
        .WillOnce(testing::Return(true))
        .WillOnce(testing::Return(false));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), closeStream)
        .Times(2);

    EXPECT_EQ(m_audioEngineMock.closeStream(), true);
    EXPECT_EQ(m_audioEngineMock.closeStream(), true);
    EXPECT_EQ(m_audioEngineMock.closeStream(), true);
    EXPECT_EQ(m_audioEngineMock.closeStream(), false);
}

TEST_F(AudioEngineTest, process) {
    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), isStreamOpen)
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), isStreamRunning)
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), startStream)
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), stopStream)
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), openStream(testing::_, testing::_))
        .WillRepeatedly(testing::Return(true));

    EXPECT_CALL(static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper), closeStream)
        .Times(1);

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    EXPECT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, 2048, 44100), (std::expected<void, std::string> {}));

    std::array inputSamples { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f };
    auto inputBuffer { audio_buffer::makeAudioBuffer<float>(audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }) };
    inputBuffer->copyFromRawBuffer(inputSamples.data(), audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);

    std::array outputSamples { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    auto outputBuffer { audio_buffer::makeAudioBuffer<float>(audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }) };
    outputBuffer->copyFromRawBuffer(outputSamples.data(), audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);

    std::array processedInputSamples { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    auto processedInputBuffer { audio_buffer::makeAudioBuffer<float>(audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }) };
    processedInputBuffer->copyFromRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    // Swapping because stream was opened with 2048 samples
    m_audioEngineMock.m_processedInputBuffer.swap(processedInputBuffer);
    processedInputBuffer = nullptr;

    // The same for the engine's buffer: the 2 input channels, then the 2 output channels
    auto buffer { audio_buffer::makeAudioBuffer<float>(audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }) };
    m_audioEngineMock.m_buffer.swap(buffer);
    buffer = nullptr;

    // The input strips on the engine's buffer, as process() runs them: inputBuffer and outputBuffer go in, and the output
    // channels come back out to outputBuffer
    const auto runInputStrips { [this, &inputBuffer, &outputBuffer] () {
        auto& engineBuffer { *m_audioEngineMock.m_buffer };

        for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < 2; ++channel) {
            engineBuffer.copyFrom(*inputBuffer, channel, channel);
            engineBuffer.copyFrom(*outputBuffer, channel, channel + 2);
        }

        m_audioEngineMock.processInput(engineBuffer);

        for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < 2; ++channel) {
            outputBuffer->copyFrom(engineBuffer, channel + 2, channel);
        }
    } };

    runInputStrips();
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    auto monoRouting { audio_mixer::makeChannelRouting(audio_mixer::Routing_t { 0 }).value() };
    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*monoRouting, audio_mixer::ChannelRouting {}), 1);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    runInputStrips();
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*monoRouting, audio_mixer::ChannelRouting {}), 0);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    runInputStrips();
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    auto stereoRouting { audio_mixer::makeChannelRouting(audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 }).value() };
    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*stereoRouting, audio_mixer::ChannelRouting {}), 1);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    runInputStrips();
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*stereoRouting, audio_mixer::ChannelRouting {}), 0);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    runInputStrips();
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(audio_mixer::ChannelRouting {}, audio_mixer::ChannelRouting {}), 0);
    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*stereoRouting, *stereoRouting), 1);
    m_audioEngineMock.m_audioMixer->outputRouting(*stereoRouting, 0);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    runInputStrips();
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));
    EXPECT_EQ(outputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*stereoRouting, *stereoRouting), 0);

    runInputStrips();
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));

    auto expectedResult  { std::array { 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 12.0f, 14.0f, 16.0f, 18.0f, 20.0f } };

    for (size_t i { 0 }; i < outputSamples.size(); ++i) {
        EXPECT_NEAR(outputSamples[i], expectedResult[i], std::numeric_limits<float>::epsilon());
    }

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*monoRouting, *stereoRouting), 0);

    runInputStrips();
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));

    expectedResult = std::array { 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 7.0f, 9.0f, 11.0f, 13.0f, 15.0f };

    for (size_t i { 0 }; i < outputSamples.size(); ++i) {
        EXPECT_NEAR(outputSamples[i], expectedResult[i], std::numeric_limits<float>::epsilon());
    }

    // A connected ring gets every block: the input channels, then the output channels
    ring_audio_buffer::RingAudioBuffer<float> ringAudioBuffer { audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 16 } };
    ASSERT_EQ(m_audioEngineMock.connectOutput(ringAudioBuffer, 0), (std::expected<void, std::string> {}));

    outputBuffer->clear();
    m_audioEngineMock.process(*inputBuffer, *outputBuffer);
    outputBuffer->clear();
    m_audioEngineMock.process(*inputBuffer, *outputBuffer);
    outputBuffer->clear();
    m_audioEngineMock.process(*inputBuffer, *outputBuffer);

    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < inputBuffer->numberOfChannels(); ++channel) {
        const auto [min, max, rms] { inputBuffer->computeStats(channel) };

        EXPECT_NEAR(min, m_audioEngineMock.m_inputAudioStats[channel]->min(), std::numeric_limits<float>::epsilon());
        EXPECT_NEAR(max, m_audioEngineMock.m_inputAudioStats[channel]->max(), std::numeric_limits<float>::epsilon());
        EXPECT_NEAR(rms, m_audioEngineMock.m_inputAudioStats[channel]->rms(), std::numeric_limits<float>::epsilon());
    }

    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < outputBuffer->numberOfChannels(); ++channel) {
        const auto [min, max, rms] { outputBuffer->computeStats(channel) };

        EXPECT_NEAR(min, m_audioEngineMock.m_outputAudioStats[channel]->min(), std::numeric_limits<float>::epsilon());
        EXPECT_NEAR(max, m_audioEngineMock.m_outputAudioStats[channel]->max(), std::numeric_limits<float>::epsilon());
        EXPECT_NEAR(rms, m_audioEngineMock.m_outputAudioStats[channel]->rms(), std::numeric_limits<float>::epsilon());
    }

    std::array expectedRingAudioBuffer {
        1.0f,2.0f,3.0f,4.0f,5.0f,  1.0f,2.0f,3.0f,4.0f,5.0f,  1.0f,2.0f,3.0f,4.0f,5.0f,           // input ch0
        6.0f,7.0f,8.0f,9.0f,10.0f, 6.0f,7.0f,8.0f,9.0f,10.0f, 6.0f,7.0f,8.0f,9.0f,10.0f,          // input ch1
        2.0f,4.0f,6.0f,8.0f,10.0f, 2.0f,4.0f,6.0f,8.0f,10.0f, 2.0f,4.0f,6.0f,8.0f,10.0f,          // output ch0
        7.0f,9.0f,11.0f,13.0f,15.0f, 7.0f,9.0f,11.0f,13.0f,15.0f, 7.0f,9.0f,11.0f,13.0f,15.0f     // output ch1
    };

    std::array<float, 60> rawRingAudioBuffer {};
    const auto ringContent { audio_buffer::makeAudioBuffer<float>(4, 0) };

    EXPECT_TRUE(ringAudioBuffer.dequeue(*ringContent));
    ringContent->writeToRawBuffer(rawRingAudioBuffer.data(), 4, 15, false);

    for (size_t i { 0 }; i < expectedRingAudioBuffer.size(); ++i) {
        EXPECT_NEAR(rawRingAudioBuffer[i], expectedRingAudioBuffer[i], std::numeric_limits<float>::epsilon()) << i;
    }

    m_audioEngineMock.disconnect(ringAudioBuffer);
}

// Compares sample by sample and reports only the first difference, instead of thousands of failures
auto expectSamples(const std::vector<float>& actual, const std::vector<float>& expected) -> void {
    ASSERT_EQ(actual.size(), expected.size());

    const auto [actualItr, expectedItr] { std::ranges::mismatch(actual, expected, [] (const float actualSample, const float expectedSample) {
        return std::abs(actualSample - expectedSample) <= 1e-6f;
    }) };

    EXPECT_TRUE(actualItr == std::ranges::end(actual)) << "First difference at sample " << std::ranges::distance(std::ranges::begin(actual), actualItr)
                                                       << ": " << *actualItr << " instead of " << *expectedItr;
}

// Regression test for the engine refactoring: a known signal goes in through the audio callback, as a device
// would send it, and the device output and the WAV files the recorders write must match it. When the code
// changes, keep the signal and the expected results: only the setup and the recording calls should need updating
TEST_F(AudioEngineTest, recordsKnownSignal) {
    auto& wrapper { static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper) };
    audio_library_wrapper::AudioCallback audioCallback {};

    EXPECT_CALL(wrapper, isStreamOpen).WillRepeatedly(testing::Return(true));
    EXPECT_CALL(wrapper, isStreamRunning).WillRepeatedly(testing::Return(true));
    EXPECT_CALL(wrapper, startStream).WillRepeatedly(testing::Return(true));
    EXPECT_CALL(wrapper, stopStream).WillRepeatedly(testing::Return(true));
    EXPECT_CALL(wrapper, closeStream).Times(testing::AnyNumber());

    // Keeps the callback the engine hands to the device, to drive the engine the way a device does
    EXPECT_CALL(wrapper, openStream(testing::_, testing::_))
        .WillRepeatedly([&audioCallback] (const audio_stream_params::AudioStreamParams&, const audio_library_wrapper::AudioCallback& callback) {
            audioCallback = callback;
            return true;
        });

    constexpr auto kBlockLength { audio_stream_params::BufferLength_t { 1024 } };
    constexpr auto kBlockCount { std::size_t { 8 } };

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    ASSERT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, kBlockLength, 44100), (std::expected<void, std::string> {}));
    ASSERT_TRUE(static_cast<bool>(audioCallback));

    // Mic (input 0) at half gain and Music (input 1) at a quarter, both mixed into Program (outputs 0/1)
    const auto& mixer { m_audioEngineMock.audioMixer() };
    const audio_mixer::ChannelRouting programRouting { audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } };

    mixer->inputName("Mic", 0);
    mixer->inputRouting(std::make_pair(audio_mixer::ChannelRouting { audio_mixer::Routing_t { 0 } }, programRouting), 0);
    mixer->inputGain(0.5f, 0);

    mixer->inputName("Music", 1);
    mixer->inputRouting(std::make_pair(audio_mixer::ChannelRouting { audio_mixer::Routing_t { 1 } }, programRouting), 1);
    mixer->inputGain(0.25f, 1);

    mixer->outputName("Program", 0);
    mixer->outputRouting(programRouting, 0);

    const auto recordingPathResult { test_helpers::makeTemporaryDirectory("recording-test") };
    ASSERT_TRUE(recordingPathResult.has_value()) << recordingPathResult.error();
    const auto& recordingPath { recordingPathResult.value() };

    // Records the way AudioRecorderManager does, with the functions it calls: a recorder for each side, whose files are
    // named and routed after the mixer channels, and a ring connected to every channel of the engine's blocks
    const auto audioStreamParams { m_audioEngineMock.audioStreamParams() };
    ASSERT_TRUE(audioStreamParams.has_value()) << audioStreamParams.error();
    const auto sampleRate { audioStreamParams.value()->m_sampleRate };
    const auto inputChannelCount { audioStreamParams.value()->inputChannelCount() };
    const auto outputChannelCount { audioStreamParams.value()->outputChannelCount() };

    auto inputRecorderResult { audio_recorder::makeRoutedAudioRecorder(sampleRate, audio_format::AudioFormat::Float32, recordingPath,
        { mixer->inputName(0), mixer->inputName(1) }, { mixer->inputRouting(0).first, mixer->inputRouting(1).first }, inputChannelCount) };
    ASSERT_TRUE(inputRecorderResult.has_value()) << inputRecorderResult.error();
    auto inputRecorder { std::move(inputRecorderResult).value() };
    ASSERT_NE(inputRecorder, nullptr);

    auto outputRecorderResult { audio_recorder::makeRoutedAudioRecorder(sampleRate, audio_format::AudioFormat::Float32, recordingPath,
        { mixer->outputName(0) }, { mixer->outputRouting(0) }, outputChannelCount) };
    ASSERT_TRUE(outputRecorderResult.has_value()) << outputRecorderResult.error();
    auto outputRecorder { std::move(outputRecorderResult).value() };
    ASSERT_NE(outputRecorder, nullptr);

    // Room for the whole recording, so that no block is dropped whenever the writes happen
    auto ringAudioBufferResult { ring_audio_buffer::makeRingAudioBuffer<float>(inputChannelCount + outputChannelCount,
        kBlockLength * audio_stream_params::BufferLength_t { kBlockCount }) };
    ASSERT_TRUE(ringAudioBufferResult.has_value()) << ringAudioBufferResult.error();
    const auto ringAudioBuffer { std::move(ringAudioBufferResult).value() };
    ASSERT_EQ(m_audioEngineMock.connectOutput(*ringAudioBuffer, 0), (std::expected<void, std::string> {}));

    const auto recordedBuffer { audio_buffer::makeAudioBuffer<float>(0, 0) };

    // A saw on the mic and a slower ramp on the music, so a swapped or missing channel shows
    const auto micSample { [] (const std::size_t frame) { return static_cast<float>(frame % 64) / 64.0f - 0.5f; } };
    const auto musicSample { [] (const std::size_t frame) { return static_cast<float>(frame % 50) / 100.0f; } };

    std::vector<float> expectedMic {};
    std::vector<float> expectedMusic {};
    std::vector<float> expectedProgram {};  // interleaved stereo
    std::vector<float> deviceOutput {};     // interleaved stereo: what the speakers get

    const auto inputBuffer { audio_buffer::makeAudioBuffer<float>(2, kBlockLength) };
    const auto outputBuffer { audio_buffer::makeAudioBuffer<float>(2, kBlockLength) };

    for (std::size_t block { 0 }; block < kBlockCount; ++block) {
        const auto mic { inputBuffer->view(0).m_leftMono };
        const auto music { inputBuffer->view(1).m_leftMono };

        for (std::size_t i { 0 }; i < kBlockLength; ++i) {
            const auto frame { block * kBlockLength + i };

            mic[i] = micSample(frame);
            music[i] = musicSample(frame);

            expectedMic.push_back(mic[i]);
            expectedMusic.push_back(music[i]);

            const auto program { 0.5f * mic[i] + 0.25f * music[i] };
            expectedProgram.push_back(program);
            expectedProgram.push_back(program);
        }

        // The device layer clears the output before every callback
        outputBuffer->clear();
        audioCallback(*inputBuffer, *outputBuffer);

        // What the write task does every 500 ms. The last block is left for the stop below
        if (block + 1 < kBlockCount) {
            EXPECT_TRUE(audio_recorder::writeAudio(*ringAudioBuffer, inputRecorder.get(), outputRecorder.get(), inputChannelCount, *recordedBuffer));
        }

        const auto left { outputBuffer->view(0).m_leftMono };
        const auto right { outputBuffer->view(1).m_leftMono };

        for (std::size_t i { 0 }; i < kBlockLength; ++i) {
            deviceOutput.push_back(left[i]);
            deviceOutput.push_back(right[i]);
        }
    }

    // Stops the way AudioRecorderManager does: once the engine no longer writes to the ring, the final write records the
    // last block, and the files close
    m_audioEngineMock.disconnect(*ringAudioBuffer);
    EXPECT_TRUE(audio_recorder::writeAudio(*ringAudioBuffer, inputRecorder.get(), outputRecorder.get(), inputChannelCount, *recordedBuffer));

    inputRecorder.reset();
    outputRecorder.reset();

    expectSamples(deviceOutput, expectedProgram);

    const auto micFile { test_helpers::readWavFile(recordingPath / "Mic.wav") };
    ASSERT_TRUE(micFile.has_value()) << micFile.error();
    expectSamples(micFile.value(), expectedMic);

    const auto musicFile { test_helpers::readWavFile(recordingPath / "Music.wav") };
    ASSERT_TRUE(musicFile.has_value()) << musicFile.error();
    expectSamples(musicFile.value(), expectedMusic);

    const auto programFile { test_helpers::readWavFile(recordingPath / "Program.wav") };
    ASSERT_TRUE(programFile.has_value()) << programFile.error();
    expectSamples(programFile.value(), expectedProgram);

    std::ignore = std::filesystem::remove_all(recordingPath);
}

TEST_F(AudioEngineTest, audioStreamParams) {
    allowDeviceCalls(m_audioEngineMock);

    EXPECT_EQ(m_audioEngineMock.audioStreamParams(), std::unexpected { std::string { "Audio stream is not running" } });

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    ASSERT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, 1024, 44100), (std::expected<void, std::string> {}));

    // The parameters the stream runs with
    const auto audioStreamParams { m_audioEngineMock.audioStreamParams() };
    ASSERT_TRUE(audioStreamParams.has_value()) << audioStreamParams.error();
    EXPECT_EQ(audioStreamParams.value(), m_audioEngineMock.m_audioStreamParams);

    // A stream change replaces them, and whoever got the previous ones can still read them
    ASSERT_EQ(m_audioEngineMock.startStream(std::nullopt, std::nullopt, "output", 1024, 48000), (std::expected<void, std::string> {}));
    EXPECT_NE(audioStreamParams.value(), m_audioEngineMock.m_audioStreamParams);
    EXPECT_EQ(audioStreamParams.value()->m_sampleRate, 44100);
    EXPECT_EQ(m_audioEngineMock.m_audioStreamParams->m_sampleRate, 48000);
}

TEST_F(AudioEngineTest, connectOutput) {
    allowDeviceCalls(m_audioEngineMock);

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    // No stream, no channels
    ring_audio_buffer::RingAudioBuffer<float> stereoRing { audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 16 } };
    EXPECT_EQ(m_audioEngineMock.connectOutput(stereoRing, 0), std::unexpected { std::string { "Ring channels are out of the stream's channels" } });

    // 2 input channels, then 2 output channels
    ASSERT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, 1024, 44100), (std::expected<void, std::string> {}));

    ring_audio_buffer::RingAudioBuffer<float> wideRing { audio_device::ChannelCount_t { 5 }, audio_stream_params::BufferLength_t { 16 } };
    EXPECT_EQ(m_audioEngineMock.connectOutput(wideRing, 0), std::unexpected { std::string { "Ring channels are out of the stream's channels" } });
    EXPECT_EQ(m_audioEngineMock.connectOutput(stereoRing, 3), std::unexpected { std::string { "Ring channels are out of the stream's channels" } });

    // The output channels
    EXPECT_EQ(m_audioEngineMock.connectOutput(stereoRing, 2), (std::expected<void, std::string> {}));
    m_audioEngineMock.disconnect(stereoRing);
}

// Every connected ring gets whole blocks of its own channels, until it's disconnected
TEST_F(AudioEngineTest, connectedRingsGetTheirChannels) {
    allowDeviceCalls(m_audioEngineMock);

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    constexpr auto kBlockLength { audio_stream_params::BufferLength_t { 1024 } };
    ASSERT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, kBlockLength, 44100), (std::expected<void, std::string> {}));

    // Input 1 at a quarter of its level into both output channels
    const auto& mixer { m_audioEngineMock.audioMixer() };
    const audio_mixer::ChannelRouting stereoRouting { audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } };

    mixer->inputRouting(std::make_pair(audio_mixer::ChannelRouting { audio_mixer::Routing_t { 1 } }, stereoRouting), 0);
    mixer->inputGain(0.25f, 0);
    mixer->outputRouting(stereoRouting, 0);

    // 1 on input 0 and 2 on input 1, so 0.5 on both outputs
    const auto inputBuffer { audio_buffer::makeAudioBuffer<float>(2, kBlockLength) };
    std::ranges::fill(inputBuffer->view(0).m_leftMono, 1.0f);
    std::ranges::fill(inputBuffer->view(1).m_leftMono, 2.0f);
    const auto outputBuffer { audio_buffer::makeAudioBuffer<float>(2, kBlockLength) };

    ring_audio_buffer::RingAudioBuffer<float> everyChannel { audio_device::ChannelCount_t { 4 }, kBlockLength * 4 };
    ring_audio_buffer::RingAudioBuffer<float> outputChannels { audio_device::ChannelCount_t { 2 }, kBlockLength * 4 };
    ring_audio_buffer::RingAudioBuffer<float> secondInput { audio_device::ChannelCount_t { 1 }, kBlockLength * 4 };

    ASSERT_EQ(m_audioEngineMock.connectOutput(everyChannel, 0), (std::expected<void, std::string> {}));
    ASSERT_EQ(m_audioEngineMock.connectOutput(outputChannels, 2), (std::expected<void, std::string> {}));
    ASSERT_EQ(m_audioEngineMock.connectOutput(secondInput, 1), (std::expected<void, std::string> {}));

    const auto runBlock { [this, &inputBuffer, &outputBuffer] () {
        // The device layer clears the output before every callback
        outputBuffer->clear();
        m_audioEngineMock.process(*inputBuffer, *outputBuffer);
    } };

    runBlock();
    runBlock();

    // Gets nothing from the next block
    m_audioEngineMock.disconnect(outputChannels);
    runBlock();

    expectRing(everyChannel, { 1.0f, 2.0f, 0.5f, 0.5f }, 3 * kBlockLength);
    expectRing(outputChannels, { 0.5f, 0.5f }, 2 * kBlockLength);
    expectRing(secondInput, { 2.0f }, 3 * kBlockLength);

    m_audioEngineMock.disconnect(everyChannel);
    m_audioEngineMock.disconnect(secondInput);
}

// An input routing past the input channels doesn't reach the output channels, which follow them in the engine's buffer
TEST_F(AudioEngineTest, inputRoutingStaysAmongInputChannels) {
    allowDeviceCalls(m_audioEngineMock);

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    constexpr auto kBlockLength { audio_stream_params::BufferLength_t { 1024 } };
    ASSERT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, kBlockLength, 44100), (std::expected<void, std::string> {}));

    // There are 2 input channels: channel 2 is the first output channel of the engine's buffer
    const auto& mixer { m_audioEngineMock.audioMixer() };
    const audio_mixer::ChannelRouting stereoRouting { audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } };

    mixer->inputRouting(std::make_pair(audio_mixer::ChannelRouting { audio_mixer::Routing_t { 2 } }, stereoRouting), 0);
    mixer->outputRouting(stereoRouting, 0);

    // The output channels start from what the device hands over
    const auto inputBuffer { audio_buffer::makeAudioBuffer<float>(2, kBlockLength) };
    const auto outputBuffer { audio_buffer::makeAudioBuffer<float>(2, kBlockLength) };
    std::ranges::fill(outputBuffer->view(0).m_leftMono, 0.5f);
    std::ranges::fill(outputBuffer->view(1).m_leftMono, 0.5f);

    m_audioEngineMock.process(*inputBuffer, *outputBuffer);

    // Unchanged: the strip didn't mix the output back into itself
    EXPECT_TRUE(std::ranges::all_of(outputBuffer->view(0).m_leftMono, [] (const float sample) { return sample == 0.5f; }));
    EXPECT_TRUE(std::ranges::all_of(outputBuffer->view(1).m_leftMono, [] (const float sample) { return sample == 0.5f; }));
}

// The rings were connected to the channels of the previous stream, which the new one may not have
TEST_F(AudioEngineTest, streamChangeDisconnects) {
    allowDeviceCalls(m_audioEngineMock);

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    constexpr auto kBlockLength { audio_stream_params::BufferLength_t { 1024 } };
    ASSERT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, kBlockLength, 44100), (std::expected<void, std::string> {}));

    ring_audio_buffer::RingAudioBuffer<float> ringAudioBuffer { audio_device::ChannelCount_t { 4 }, kBlockLength * 4 };
    ASSERT_EQ(m_audioEngineMock.connectOutput(ringAudioBuffer, 0), (std::expected<void, std::string> {}));

    ASSERT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, kBlockLength, 44100), (std::expected<void, std::string> {}));

    const auto inputBuffer { audio_buffer::makeAudioBuffer<float>(2, kBlockLength) };
    const auto outputBuffer { audio_buffer::makeAudioBuffer<float>(2, kBlockLength) };
    m_audioEngineMock.process(*inputBuffer, *outputBuffer);

    expectRing(ringAudioBuffer, { 0.0f, 0.0f, 0.0f, 0.0f }, 0);

    // Its connection is free: the ring can connect to the new stream
    EXPECT_EQ(m_audioEngineMock.connectOutput(ringAudioBuffer, 0), (std::expected<void, std::string> {}));
    m_audioEngineMock.disconnect(ringAudioBuffer);
}

// Stopping closes the stream through the wrapper, which stops it first, and frees the rings connected to it
TEST_F(AudioEngineTest, stopStream) {
    allowDeviceCalls(m_audioEngineMock);
    auto& wrapper { static_cast<AudioLibraryWrapperMock&>(*m_audioEngineMock.m_audioLibraryWrapper) };

    m_audioEngineMock.m_audioDevices.push_back(makeInputDevice());
    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    constexpr auto BLOCK_LENGTH { audio_stream_params::BufferLength_t { 1024 } };
    ASSERT_EQ(m_audioEngineMock.startStream("input", "output", std::nullopt, BLOCK_LENGTH, 44100), (std::expected<void, std::string> {}));

    ring_audio_buffer::RingAudioBuffer<float> ringAudioBuffer { audio_device::ChannelCount_t { 4 }, BLOCK_LENGTH * 4 };
    ASSERT_EQ(m_audioEngineMock.connectOutput(ringAudioBuffer, 0), (std::expected<void, std::string> {}));

    // Once: the stop below finds nothing open
    EXPECT_CALL(wrapper, closeStream).Times(1);
    m_audioEngineMock.stopStream();

    const auto inputBuffer { audio_buffer::makeAudioBuffer<float>(2, BLOCK_LENGTH) };
    const auto outputBuffer { audio_buffer::makeAudioBuffer<float>(2, BLOCK_LENGTH) };
    m_audioEngineMock.process(*inputBuffer, *outputBuffer);
    expectRing(ringAudioBuffer, { 0.0f, 0.0f, 0.0f, 0.0f }, 0);

    // Its connection is free: the ring can connect to the next stream
    EXPECT_EQ(m_audioEngineMock.connectOutput(ringAudioBuffer, 0), (std::expected<void, std::string> {}));
    m_audioEngineMock.disconnect(ringAudioBuffer);

    EXPECT_CALL(wrapper, isStreamOpen).WillRepeatedly(testing::Return(false));
    m_audioEngineMock.stopStream();
}

// The miniaudio wrapper hands what a loopback stream captures over as the output: it goes through the output strips, and
// reaches the rings
TEST_F(AudioEngineTest, loopbackCaptureGoesThroughOutputStrips) {
    allowDeviceCalls(m_audioEngineMock);

    m_audioEngineMock.m_audioDevices.push_back(makeOutputDevice());

    constexpr auto kBlockLength { audio_stream_params::BufferLength_t { 1024 } };
    ASSERT_EQ(m_audioEngineMock.startStream(std::nullopt, std::nullopt, "output", kBlockLength, 44100), (std::expected<void, std::string> {}));

    const auto& mixer { m_audioEngineMock.audioMixer() };
    mixer->outputRouting(audio_mixer::ChannelRouting { audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } }, 0);
    mixer->outputGain(0.5f, 0);

    ring_audio_buffer::RingAudioBuffer<float> ringAudioBuffer { audio_device::ChannelCount_t { 2 }, kBlockLength };
    ASSERT_EQ(m_audioEngineMock.connectOutput(ringAudioBuffer, 0), (std::expected<void, std::string> {}));

    const auto inputBuffer { audio_buffer::makeAudioBuffer<float>(0, 0) };
    const auto captureBuffer { audio_buffer::makeAudioBuffer<float>(2, kBlockLength) };
    std::ranges::fill(captureBuffer->view(0).m_leftMono, 1.0f);
    std::ranges::fill(captureBuffer->view(1).m_leftMono, -1.0f);

    m_audioEngineMock.process(*inputBuffer, *captureBuffer);

    EXPECT_TRUE(std::ranges::all_of(captureBuffer->view(0).m_leftMono, [] (const float sample) { return sample == 0.5f; }));
    EXPECT_TRUE(std::ranges::all_of(captureBuffer->view(1).m_leftMono, [] (const float sample) { return sample == -0.5f; }));
    expectRing(ringAudioBuffer, { 0.5f, -0.5f }, kBlockLength);

    m_audioEngineMock.disconnect(ringAudioBuffer);
}