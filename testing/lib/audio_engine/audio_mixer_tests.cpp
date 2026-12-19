#include <gtest/gtest.h>

import std;

import channel_routing;
import audio_channel;
import audio_mixer;
import audio_device;
import audio_buffer;

using namespace audio_engine;

TEST(AudioMixer, makeAudioMixer) {
    auto mixerResult { audio_mixer::makeAudioMixer<float>(0, 0) };
    ASSERT_FALSE(mixerResult.has_value());
    EXPECT_EQ(mixerResult.error(), "Mixer must have at least one input or output channel");

    mixerResult = audio_mixer::makeAudioMixer<float>(1, 0);
    ASSERT_TRUE(mixerResult.has_value());
    EXPECT_NE(mixerResult.value(), nullptr);

    mixerResult = audio_mixer::makeAudioMixer<float>(0, 1);
    ASSERT_TRUE(mixerResult.has_value());
    EXPECT_NE(mixerResult.value(), nullptr);
}

template <class T>
class AudioMixerMock final: public audio_mixer::AudioMixer<T> {
public:
    AudioMixerMock(): audio_mixer::AudioMixer<T> { 5, 3 } {}

    using audio_mixer::AudioMixer<T>::mixerChannelExists;
    using audio_mixer::AudioMixer<T>::m_inputChannels;
    using audio_mixer::AudioMixer<T>::m_outputChannels;
};

class AudioMixerTest: public testing::Test {
protected:
    AudioMixerMock<int> m_audioMixerMock;
};

TEST_F(AudioMixerTest, mixerChannelExists) {
    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_inputChannels); ++i) {
        EXPECT_TRUE(m_audioMixerMock.mixerChannelExists(i, m_audioMixerMock.m_inputChannels));
    }

    for (auto i { static_cast<audio_device::ChannelCount_t>(std::ranges::size(m_audioMixerMock.m_inputChannels)) }; i < std::ranges::size(m_audioMixerMock.m_inputChannels) + 5; ++i) {
        EXPECT_FALSE(m_audioMixerMock.mixerChannelExists(i, m_audioMixerMock.m_inputChannels));
    }

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_outputChannels); ++i) {
        EXPECT_TRUE(m_audioMixerMock.mixerChannelExists(i, m_audioMixerMock.m_outputChannels));
    }

    for (auto i { static_cast<audio_device::ChannelCount_t>(std::ranges::size(m_audioMixerMock.m_outputChannels)) }; i < std::ranges::size(m_audioMixerMock.m_outputChannels) + 5; ++i) {
        EXPECT_FALSE(m_audioMixerMock.mixerChannelExists(i, m_audioMixerMock.m_outputChannels));
    }
}

TEST_F(AudioMixerTest, inputName) {
    const std::string inputName { "Input channel" };

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_inputChannels) + 5; ++i) {
        m_audioMixerMock.inputName(std::format("{} {}", inputName, i), i);
    }

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_inputChannels); ++i) {
        EXPECT_EQ(m_audioMixerMock.inputName(i), std::format("{} {}", inputName, i));
    }

    for (auto i { static_cast<audio_device::ChannelCount_t>(std::ranges::size(m_audioMixerMock.m_inputChannels)) }; i < std::ranges::size(m_audioMixerMock.m_inputChannels) + 5; ++i) {
        EXPECT_EQ(m_audioMixerMock.inputName(i), std::string { "" });
    }
}

TEST_F(AudioMixerTest, outputName) {
    const std::string outputName { "Output channel" };

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_outputChannels) + 5; ++i) {
        m_audioMixerMock.outputName(std::format("{} {}", outputName, i), i);
    }

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_outputChannels); ++i) {
        EXPECT_EQ(m_audioMixerMock.outputName(i), std::format("{} {}", outputName, i));
    }

    for (auto i { static_cast<audio_device::ChannelCount_t>(std::ranges::size(m_audioMixerMock.m_outputChannels)) }; i < std::ranges::size(m_audioMixerMock.m_outputChannels) + 5; ++i) {
        EXPECT_EQ(m_audioMixerMock.outputName(i), std::string { "" });
    }
}

TEST_F(AudioMixerTest, inputGain) {
    constexpr int inputGain { 1 };

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_inputChannels) + 5; ++i) {
        m_audioMixerMock.inputGain(inputGain + static_cast<int>(i), i);
    }

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_inputChannels); ++i) {
        EXPECT_EQ(m_audioMixerMock.inputGain(i), inputGain + static_cast<int>(i));
    }

    for (auto i { static_cast<audio_device::ChannelCount_t>(std::ranges::size(m_audioMixerMock.m_inputChannels)) }; i < std::ranges::size(m_audioMixerMock.m_inputChannels) + 5; ++i) {
        EXPECT_EQ(m_audioMixerMock.inputGain(i), 0);
    }
}

TEST_F(AudioMixerTest, outputGain) {
    constexpr int outputGain { 1 };

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_outputChannels) + 5; ++i) {
        m_audioMixerMock.outputGain(outputGain + static_cast<int>(i), i);
    }

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_outputChannels); ++i) {
        EXPECT_EQ(m_audioMixerMock.outputGain(i), outputGain + static_cast<int>(i));
    }

    for (auto i { static_cast<audio_device::ChannelCount_t>(std::ranges::size(m_audioMixerMock.m_outputChannels)) }; i < std::ranges::size(m_audioMixerMock.m_outputChannels) + 5; ++i) {
        EXPECT_EQ(m_audioMixerMock.outputGain(i), 0);
    }
}

TEST_F(AudioMixerTest, inputRouting) {
    const auto inputRouting  { audio_mixer::ChannelRouting { audio_mixer::Routing_t { 1 }, audio_mixer::Routing_t { 2 } } };

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_inputChannels) + 5; ++i) {
        m_audioMixerMock.inputRouting(std::make_pair<audio_mixer::ChannelRouting, audio_mixer::ChannelRouting>(
            audio_mixer::ChannelRouting { static_cast<audio_mixer::Routing_t>(inputRouting.m_leftMono.value() + i), static_cast<audio_mixer::Routing_t>(inputRouting.m_right.value() + i) },
            audio_mixer::ChannelRouting { static_cast<audio_mixer::Routing_t>(inputRouting.m_leftMono.value() + i + 1), static_cast<audio_mixer::Routing_t>(inputRouting.m_right.value() + i + 1) }), i);
    }

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_inputChannels); ++i) {
        EXPECT_EQ(m_audioMixerMock.inputRouting(i), (std::make_pair<audio_mixer::ChannelRouting, audio_mixer::ChannelRouting>(
            audio_mixer::ChannelRouting { static_cast<audio_mixer::Routing_t>(inputRouting.m_leftMono.value() + i), static_cast<audio_mixer::Routing_t>(inputRouting.m_right.value() + i) },
            audio_mixer::ChannelRouting { static_cast<audio_mixer::Routing_t>(inputRouting.m_leftMono.value() + i + 1), static_cast<audio_mixer::Routing_t>(inputRouting.m_right.value() + i + 1) })
        ));
    }

    for (auto i { static_cast<audio_device::ChannelCount_t>(std::ranges::size(m_audioMixerMock.m_inputChannels)) }; i < std::ranges::size(m_audioMixerMock.m_inputChannels) + 5; ++i) {
        EXPECT_EQ(m_audioMixerMock.inputRouting(i), (std::make_pair<audio_mixer::ChannelRouting, audio_mixer::ChannelRouting>(
            audio_mixer::ChannelRouting { },
            audio_mixer::ChannelRouting { })
        ));
    }
}

TEST_F(AudioMixerTest, outputRouting) {
    const auto outputRouting  { audio_mixer::ChannelRouting { audio_mixer::Routing_t { 1 }, audio_mixer::Routing_t { 2 } } };

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_outputChannels) + 5; ++i) {
        m_audioMixerMock.outputRouting(audio_mixer::ChannelRouting { static_cast<audio_mixer::Routing_t>(outputRouting.m_leftMono.value() + i), static_cast<audio_mixer::Routing_t>(outputRouting.m_right.value() + i) }, i);
    }

    for (audio_device::ChannelCount_t i { 0 }; i < std::ranges::size(m_audioMixerMock.m_outputChannels); ++i) {
        EXPECT_EQ(m_audioMixerMock.outputRouting(i), (audio_mixer::ChannelRouting { static_cast<audio_mixer::Routing_t>(outputRouting.m_leftMono.value() + i), static_cast<audio_mixer::Routing_t>(outputRouting.m_right.value() + i) }));
    }

    for (auto i { static_cast<audio_device::ChannelCount_t>(std::ranges::size(m_audioMixerMock.m_outputChannels)) }; i < std::ranges::size(m_audioMixerMock.m_outputChannels) + 5; ++i) {
        EXPECT_EQ(m_audioMixerMock.outputRouting(i), (audio_mixer::ChannelRouting { }));
    }

    auto monoRouting { audio_mixer::ChannelRouting { audio_mixer::Routing_t { 1 } } };
    m_audioMixerMock.outputRouting(monoRouting, 0);
    EXPECT_EQ(m_audioMixerMock.outputRouting(0), (audio_mixer::ChannelRouting { audio_mixer::Routing_t { 1 }, audio_mixer::Routing_t { 2 } }));
}

TEST_F(AudioMixerTest, processInput) {
    std::array inputAudioSamples { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 };
    const auto inputAudioBuffer { audio_buffer::makeAudioBuffer<int>(5, 4) };
    inputAudioBuffer->copyFromRawBuffer(inputAudioSamples.data(), 5, 4, false);

    std::array processedInputAudioSamples { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    const auto processedInputAudioBuffer { audio_buffer::makeAudioBuffer<int>(5, 4) };

    m_audioMixerMock.processInput(inputAudioBuffer->view(0), processedInputAudioBuffer->view(0), 0);
    processedInputAudioBuffer->writeToRawBuffer(processedInputAudioSamples.data(), 5, 4, false);
    EXPECT_EQ(processedInputAudioSamples, (std::array { 1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }));

    m_audioMixerMock.inputGain(2, 1);
    m_audioMixerMock.processInput(inputAudioBuffer->view(1), processedInputAudioBuffer->view(1), 1);
    processedInputAudioBuffer->writeToRawBuffer(processedInputAudioSamples.data(), 5, 4, false);
    EXPECT_EQ(processedInputAudioSamples, (std::array { 1, 2, 3, 4, 10, 12, 14, 16, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }));

    m_audioMixerMock.inputGain(3, 2);
    m_audioMixerMock.processInput(inputAudioBuffer->view(2, 3), processedInputAudioBuffer->view(2, 3), 2);
    processedInputAudioBuffer->writeToRawBuffer(processedInputAudioSamples.data(), 5, 4, false);
    EXPECT_EQ(processedInputAudioSamples, (std::array { 1, 2, 3, 4, 10, 12, 14, 16, 27, 30, 33, 36, 39, 42, 45, 48, 0, 0, 0, 0 }));

    m_audioMixerMock.inputGain(4, 4);
    m_audioMixerMock.processInput(inputAudioBuffer->view(4, 5), processedInputAudioBuffer->view(4, 5), 4);
    processedInputAudioBuffer->writeToRawBuffer(processedInputAudioSamples.data(), 5, 4, false);
    EXPECT_EQ(processedInputAudioSamples, (std::array { 1, 2, 3, 4, 10, 12, 14, 16, 27, 30, 33, 36, 39, 42, 45, 48, 68, 72, 76, 80 }));

    m_audioMixerMock.processInput(inputAudioBuffer->view(6), processedInputAudioBuffer->view(6), 6);
}

TEST_F(AudioMixerTest, processOutput) {
    std::array outputAudioSamples { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 };
    const auto outputAudioBuffer { audio_buffer::makeAudioBuffer<int>(5, 4) };
    outputAudioBuffer->copyFromRawBuffer(outputAudioSamples.data(), 5, 4, false);

    std::array processedOutputAudioSamples { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    const auto processedOutputAudioBuffer { audio_buffer::makeAudioBuffer<int>(5, 4) };

    m_audioMixerMock.processOutput(outputAudioBuffer->view(0), processedOutputAudioBuffer->view(0), 0);
    processedOutputAudioBuffer->writeToRawBuffer(processedOutputAudioSamples.data(), 5, 4, false);
    EXPECT_EQ(processedOutputAudioSamples, (std::array { 1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }));

    m_audioMixerMock.outputGain(2, 1);
    m_audioMixerMock.processOutput(outputAudioBuffer->view(1), processedOutputAudioBuffer->view(1), 1);
    processedOutputAudioBuffer->writeToRawBuffer(processedOutputAudioSamples.data(), 5, 4, false);
    EXPECT_EQ(processedOutputAudioSamples, (std::array { 1, 2, 3, 4, 10, 12, 14, 16, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }));

    m_audioMixerMock.outputGain(3, 2);
    m_audioMixerMock.processOutput(outputAudioBuffer->view(2, 3), processedOutputAudioBuffer->view(2, 3), 2);
    processedOutputAudioBuffer->writeToRawBuffer(processedOutputAudioSamples.data(), 5, 4, false);
    EXPECT_EQ(processedOutputAudioSamples, (std::array { 1, 2, 3, 4, 10, 12, 14, 16, 27, 30, 33, 36, 39, 42, 45, 48, 0, 0, 0, 0 }));

    m_audioMixerMock.outputGain(4, 4);
    m_audioMixerMock.processOutput(outputAudioBuffer->view(4, 5), processedOutputAudioBuffer->view(4, 5), 4);
    processedOutputAudioBuffer->writeToRawBuffer(processedOutputAudioSamples.data(), 5, 4, false);
    EXPECT_EQ(processedOutputAudioSamples, (std::array { 1, 2, 3, 4, 10, 12, 14, 16, 27, 30, 33, 36, 39, 42, 45, 48, 0, 0, 0, 0 }));

    m_audioMixerMock.processOutput(outputAudioBuffer->view(6), processedOutputAudioBuffer->view(6), 6);
}

TEST_F(AudioMixerTest, mix) {
    std::array inputSamples { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
    const auto inputBuffer { audio_buffer::makeAudioBuffer<int>(2, 5) };
    inputBuffer->copyFromRawBuffer(inputSamples.data(), 2, 5, false);

    std::array outputSamples { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(2, 5) };
    outputBuffer->copyFromRawBuffer(outputSamples.data(), 2, 5, false);

    // Both mono
    m_audioMixerMock.mix(inputBuffer->view(0), outputBuffer->view(0));
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 5, false);

    EXPECT_EQ(outputSamples, (std::array { 1, 2, 3, 4, 5, 0, 0, 0, 0, 0 }));
    outputBuffer->clear();

    // Input mono, output stereo
    m_audioMixerMock.mix(inputBuffer->view(0), outputBuffer->view(0, 1));
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 5, false);

    EXPECT_EQ(outputSamples, (std::array { 1, 2, 3, 4, 5, 1, 2, 3, 4, 5 }));
    outputBuffer->clear();

    // Input stereo, output mono: the average of left and right
    m_audioMixerMock.mix(inputBuffer->view(0, 1), outputBuffer->view(0));
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 5, false);

    EXPECT_EQ(outputSamples, (std::array { 3, 4, 5, 6, 7, 0, 0, 0, 0, 0 }));
    outputBuffer->clear();

    // A mono input, then a stereo input, into the same mono output: the stereo one adds its average, and what the mono
    // one put there stays as it is
    m_audioMixerMock.mix(inputBuffer->view(0), outputBuffer->view(0));
    m_audioMixerMock.mix(inputBuffer->view(0, 1), outputBuffer->view(0));
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 5, false);

    EXPECT_EQ(outputSamples, (std::array { 4, 6, 8, 10, 12, 0, 0, 0, 0, 0 }));
}

namespace {

// sample * factor + offset, on every sample: two of them in a row show their order, as x * 3 + 1 isn't (x + 1) * 3
template <typename T>
class TestEffect final : public audio_mixer::AudioEffect<T> {
public:
    TestEffect(const T factor, const T offset)
     :  m_factor { factor },
        m_offset { offset } {}

    auto process(const audio_buffer::AudioBufferView<T>& audio) -> void override {
        for (auto& sample : audio.m_leftMono) {
            sample = sample * m_factor + m_offset;
        }

        for (auto& sample : audio.m_right) {
            sample = sample * m_factor + m_offset;
        }
    }

private:
    T m_factor;
    T m_offset;
};

auto makeTestEffect(const int factor, const int offset) -> std::unique_ptr<audio_mixer::AudioEffect<int>> {
    return std::make_unique<TestEffect<int>>(factor, offset);
}

}

// The effects run in slot order on what the gain gave. An effect takes the first free slot, and one removed no longer runs
TEST_F(AudioMixerTest, inputEffects) {
    std::array inputSamples { 1, 2, 3, 4 };
    const auto inputBuffer { audio_buffer::makeAudioBuffer<int>(1, 4) };
    inputBuffer->copyFromRawBuffer(inputSamples.data(), 1, 4, false);
    const auto processedBuffer { audio_buffer::makeAudioBuffer<int>(1, 4) };

    const auto runStrip { [this, &inputBuffer, &processedBuffer] () {
        m_audioMixerMock.processInput(inputBuffer->view(0), processedBuffer->view(0), 0);

        std::array<int, 4> processedSamples {};
        processedBuffer->writeToRawBuffer(processedSamples.data(), 1, 4, false);
        return processedSamples;
    } };

    m_audioMixerMock.inputGain(2, 0);
    ASSERT_EQ(m_audioMixerMock.insertInputEffect(makeTestEffect(3, 0), 0), (std::expected<std::size_t, std::string> { 0 }));
    ASSERT_EQ(m_audioMixerMock.insertInputEffect(makeTestEffect(1, 1), 0), (std::expected<std::size_t, std::string> { 1 }));

    // x * 2 * 3 + 1
    EXPECT_EQ(runStrip(), (std::array { 7, 13, 19, 25 }));

    m_audioMixerMock.removeInputEffect(0, 0);

    // x * 2 + 1
    EXPECT_EQ(runStrip(), (std::array { 3, 5, 7, 9 }));

    // Slot 0 is the first free one again: its effect runs first
    ASSERT_EQ(m_audioMixerMock.insertInputEffect(makeTestEffect(3, 0), 0), (std::expected<std::size_t, std::string> { 0 }));
    EXPECT_EQ(runStrip(), (std::array { 7, 13, 19, 25 }));
}

// Output channels run their effects too, on both sides, in place as the engine processes them
TEST_F(AudioMixerTest, outputEffects) {
    std::array samples { 1, 2, 3, 4, 5, 6, 7, 8 };
    const auto buffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    buffer->copyFromRawBuffer(samples.data(), 2, 4, false);

    m_audioMixerMock.outputGain(2, 0);
    ASSERT_EQ(m_audioMixerMock.insertOutputEffect(makeTestEffect(1, 1), 0), (std::expected<std::size_t, std::string> { 0 }));

    m_audioMixerMock.processOutput(buffer->view(0, 1), buffer->view(0, 1), 0);
    buffer->writeToRawBuffer(samples.data(), 2, 4, false);

    // x * 2 + 1
    EXPECT_EQ(samples, (std::array { 3, 5, 7, 9, 11, 13, 15, 17 }));
}

// An effect goes into the first free slot of a channel that exists: otherwise the caller keeps it
TEST_F(AudioMixerTest, insertEffectFailures) {
    auto effect { makeTestEffect(1, 0) };

    // std::move() only offers the effect: a failed insert leaves it where it was
    EXPECT_EQ(m_audioMixerMock.insertInputEffect(std::move(effect), 5), std::unexpected { std::string { "There is no input channel 5" } });
    EXPECT_EQ(m_audioMixerMock.insertOutputEffect(std::move(effect), 3), std::unexpected { std::string { "There is no output channel 3" } });
    EXPECT_NE(effect, nullptr);

    EXPECT_EQ(m_audioMixerMock.insertInputEffect(nullptr, 0), std::unexpected { std::string { "No effect to insert" } });

    for (std::size_t slot { 0 }; slot < audio_mixer::MAX_EFFECTS; ++slot) {
        ASSERT_EQ(m_audioMixerMock.insertInputEffect(makeTestEffect(1, 0), 0), (std::expected<std::size_t, std::string> { slot }));
    }

    EXPECT_EQ(m_audioMixerMock.insertInputEffect(std::move(effect), 0), std::unexpected { std::string { "Every effect slot is taken" } });
    EXPECT_NE(effect, nullptr);

    // Nothing to remove from a slot or a channel that doesn't exist
    m_audioMixerMock.removeInputEffect(audio_mixer::MAX_EFFECTS, 0);
    m_audioMixerMock.removeInputEffect(0, 5);
}

// reset() puts every channel back to how the constructor made it, its effects removed
TEST_F(AudioMixerTest, reset) {
    const audio_mixer::ChannelRouting mono { audio_mixer::Routing_t { 0 } };
    const audio_mixer::ChannelRouting stereo { audio_mixer::Routing_t { 0 }, audio_mixer::Routing_t { 1 } };

    m_audioMixerMock.inputName("Mic", 0);
    m_audioMixerMock.inputGain(3, 0);
    m_audioMixerMock.inputRouting(std::make_pair(mono, stereo), 0);
    ASSERT_TRUE(m_audioMixerMock.insertInputEffect(makeTestEffect(1, 0), 0).has_value());

    m_audioMixerMock.outputName("Program", 2);
    m_audioMixerMock.outputGain(4, 2);
    m_audioMixerMock.outputRouting(stereo, 2);
    ASSERT_TRUE(m_audioMixerMock.insertOutputEffect(makeTestEffect(1, 0), 2).has_value());

    m_audioMixerMock.reset();

    EXPECT_EQ(m_audioMixerMock.inputName(0), "Input channel 0");
    EXPECT_EQ(m_audioMixerMock.inputGain(0), 1);
    EXPECT_EQ(m_audioMixerMock.inputRouting(0), (std::make_pair(audio_mixer::ChannelRouting {}, audio_mixer::ChannelRouting {})));
    // No effect left: slot 0 is free again
    EXPECT_EQ(m_audioMixerMock.insertInputEffect(makeTestEffect(1, 0), 0), (std::expected<std::size_t, std::string> { 0 }));

    EXPECT_EQ(m_audioMixerMock.outputName(2), "Output channel 2");
    EXPECT_EQ(m_audioMixerMock.outputGain(2), 1);
    EXPECT_EQ(m_audioMixerMock.outputRouting(2), audio_mixer::ChannelRouting {});
    EXPECT_EQ(m_audioMixerMock.insertOutputEffect(makeTestEffect(1, 0), 2), (std::expected<std::size_t, std::string> { 0 }));
}