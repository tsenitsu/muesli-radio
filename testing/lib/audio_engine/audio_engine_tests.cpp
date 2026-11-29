#include <gtest/gtest.h>
#include <gmock/gmock.h>

import std;
import audio_engine;
import test_helpers;

using namespace audio_engine;

class AudioLibraryWrapperMock final: public audio_library_wrapper::AudioLibraryWrapper {
public:
    AudioLibraryWrapperMock([[maybe_unused]] const audio_library_wrapper::LogCallback& callback, [[maybe_unused]] const audio_driver::AudioDriver audioDriver) : AudioLibraryWrapper(nullptr) {}

    MOCK_METHOD((std::expected<std::vector<std::unique_ptr<const audio_device::AudioDevice>>, std::string>), probeDevices, (), (override));
    MOCK_METHOD((std::expected<audio_driver::AudioDriver, std::string>), audioDriver, (), (const, override));
    MOCK_METHOD(bool, openStream, (const audio_stream_params::AudioStreamParams& audioStreamParams, const audio_library_wrapper::AudioCallback& audioCallback), (override));
    MOCK_METHOD(void, closeStream, (), (override));
    MOCK_METHOD(bool, startStream, (), (override));
    MOCK_METHOD(bool, stopStream, (), (override));
    MOCK_METHOD(bool, isStreamOpen, (),  (const, override));
    MOCK_METHOD(bool, isStreamRunning, (), (const, override));
};

class AudioEngineMock final: public AudioEngine {
public:
    AudioEngineMock() : AudioEngine { nullptr, std::make_unique<AudioLibraryWrapperMock>(nullptr, audio_driver::availableAudioDrivers[0]) } {}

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
    using AudioEngine::m_inputRingAudioBuffer;
    using AudioEngine::m_outputRingAudioBuffer;
    using AudioEngine::m_isRecording;
    using AudioEngine::m_inputAudioStats;
    using AudioEngine::m_outputAudioStats;
};

class AudioEngineTest: public testing::Test {
protected:
    AudioEngineMock m_audioEngineMock;
};

auto makeInputDevice() -> auto { return audio_device::makeAudioDevice(test_helpers::makeDeviceId(1), "input", false,
                    audio_device::AudioDeviceType::Input, std::vector { audio_device::NativeDataFormat { 0, audio_format::AudioFormat::Float32, 2, 2, 44100, 44100 } }).value(); }

auto makeOutputDevice() -> auto { return audio_device::makeAudioDevice(test_helpers::makeDeviceId(2), "output", false,
                    audio_device::AudioDeviceType::Output, std::vector { audio_device::NativeDataFormat { 0, audio_format::AudioFormat::Float32, 2, 2, 44100, 44100 } }).value(); }

auto makeDefaultInputDevice() -> auto { return audio_device::makeAudioDevice(test_helpers::makeDeviceId(1), "defaultInput", true,
                    audio_device::AudioDeviceType::Input, std::vector { audio_device::NativeDataFormat { 0, audio_format::AudioFormat::Float32, 2, 2, 44100, 44100 } }).value(); }

auto makeDefaultOutputDevice() -> auto { return audio_device::makeAudioDevice(test_helpers::makeDeviceId(2), "defaultOutput", true,
                    audio_device::AudioDeviceType::Output, std::vector { audio_device::NativeDataFormat { 0, audio_format::AudioFormat::Float32, 2, 2, 44100, 44100 } }).value(); }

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

    m_audioEngineMock.m_audioStreamParams = audio_stream_params::makeAudioStreamParams(44100, audio_format::AudioFormat::Float32,
        2048, 3, audio_stream_params::DeviceSelection { test_helpers::makeDeviceId(1), 2 }).value();

    EXPECT_EQ(m_audioEngineMock.openStream(), true);
    EXPECT_EQ(m_audioEngineMock.openStream(), false);
    EXPECT_EQ(m_audioEngineMock.openStream(), false);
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

    m_audioEngineMock.processInput(*inputBuffer, *outputBuffer);
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    auto monoRouting { audio_mixer::makeChannelRouting(audio_mixer::Routing_t { 0 }).value() };
    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*monoRouting, audio_mixer::ChannelRouting {}), 1);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    m_audioEngineMock.processInput(*inputBuffer, *outputBuffer);
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*monoRouting, audio_mixer::ChannelRouting {}), 0);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    m_audioEngineMock.processInput(*inputBuffer, *outputBuffer);
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    auto stereoRouting { audio_mixer::makeChannelRouting(audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 }).value() };
    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*stereoRouting, audio_mixer::ChannelRouting {}), 1);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    m_audioEngineMock.processInput(*inputBuffer, *outputBuffer);
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*stereoRouting, audio_mixer::ChannelRouting {}), 0);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    m_audioEngineMock.processInput(*inputBuffer, *outputBuffer);
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));
    EXPECT_EQ(outputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }));

    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(audio_mixer::ChannelRouting {}, audio_mixer::ChannelRouting {}), 0);
    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*stereoRouting, *stereoRouting), 1);
    m_audioEngineMock.m_audioMixer->outputRouting(*stereoRouting, 0);

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    m_audioEngineMock.processInput(*inputBuffer, *outputBuffer);
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));
    EXPECT_EQ(outputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));

    m_audioEngineMock.m_processedInputBuffer->clear();
    outputBuffer->clear();

    m_audioEngineMock.m_audioMixer->inputRouting(std::make_pair(*stereoRouting, *stereoRouting), 0);

    m_audioEngineMock.processInput(*inputBuffer, *outputBuffer);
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

    m_audioEngineMock.processInput(*inputBuffer, *outputBuffer);
    m_audioEngineMock.m_processedInputBuffer->writeToRawBuffer(processedInputSamples.data(), audio_device::ChannelCount_t { 4 }, audio_stream_params::BufferLength_t { 5 }, false);
    outputBuffer->writeToRawBuffer(outputSamples.data(),audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 5 }, false);
    EXPECT_EQ(processedInputSamples, (std::array { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f }));

    expectedResult = std::array { 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 7.0f, 9.0f, 11.0f, 13.0f, 15.0f };

    for (size_t i { 0 }; i < outputSamples.size(); ++i) {
        EXPECT_NEAR(outputSamples[i], expectedResult[i], std::numeric_limits<float>::epsilon());
    }

    m_audioEngineMock.m_isRecording = true;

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

    std::array expectedInputRingAudioBuffer {
        1.0f,2.0f,3.0f,4.0f,5.0f,  1.0f,2.0f,3.0f,4.0f,5.0f,  1.0f,2.0f,3.0f,4.0f,5.0f,   // ch0
        6.0f,7.0f,8.0f,9.0f,10.0f, 6.0f,7.0f,8.0f,9.0f,10.0f, 6.0f,7.0f,8.0f,9.0f,10.0f   // ch1
    };

    std::array expectedOutputRingAudioBuffer {
        2.0f,4.0f,6.0f,8.0f,10.0f, 2.0f,4.0f,6.0f,8.0f,10.0f, 2.0f,4.0f,6.0f,8.0f,10.0f,        // ch0
        7.0f,9.0f,11.0f,13.0f,15.0f, 7.0f,9.0f,11.0f,13.0f,15.0f, 7.0f,9.0f,11.0f,13.0f,15.0f   // ch1
    };

    std::array<float, 30> rawInputRingAudioBuffer {};
    std::array<float, 30> rawOutputRingAudioBuffer {};

    auto inputRingAudioBuffer { audio_buffer::makeAudioBuffer<float>(2, 0) };
    auto outputRingAudioBuffer { audio_buffer::makeAudioBuffer<float>(2, 0) };

    EXPECT_TRUE(m_audioEngineMock.m_inputRingAudioBuffer->dequeue(*inputRingAudioBuffer));
    EXPECT_TRUE(m_audioEngineMock.m_outputRingAudioBuffer->dequeue(*outputRingAudioBuffer));

    inputRingAudioBuffer->writeToRawBuffer(rawInputRingAudioBuffer.data(), 2, 15, false);
    outputRingAudioBuffer->writeToRawBuffer(rawOutputRingAudioBuffer.data(), 2, 15, false);

    for (size_t i { 0 }; i < expectedInputRingAudioBuffer.size(); ++i) {
        EXPECT_NEAR(rawInputRingAudioBuffer[i], expectedInputRingAudioBuffer[i], std::numeric_limits<float>::epsilon()) << i;
    }

    for (size_t i { 0 }; i < expectedOutputRingAudioBuffer.size(); ++i) {
        EXPECT_NEAR(rawOutputRingAudioBuffer[i], expectedOutputRingAudioBuffer[i], std::numeric_limits<float>::epsilon());
    }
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

    const auto recordingPath { std::filesystem::temp_directory_path() / "muesli-radio-recording-test" };
    std::ignore = std::filesystem::remove_all(recordingPath);
    ASSERT_TRUE(std::filesystem::create_directories(recordingPath));

    ASSERT_EQ(m_audioEngineMock.startRecording(audio_format::AudioFormat::Float32, recordingPath), (std::expected<void, std::string> {}));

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

        const auto left { outputBuffer->view(0).m_leftMono };
        const auto right { outputBuffer->view(1).m_leftMono };

        for (std::size_t i { 0 }; i < kBlockLength; ++i) {
            deviceOutput.push_back(left[i]);
            deviceOutput.push_back(right[i]);
        }
    }

    // Writes what was recorded to the files, then closes them
    EXPECT_TRUE(m_audioEngineMock.write());
    m_audioEngineMock.stopRecording();
    m_audioEngineMock.finalizeRecording();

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