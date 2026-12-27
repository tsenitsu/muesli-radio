#include <gtest/gtest.h>

import std;
import audio_buffer;
import audio_device;

using namespace audio_engine;

TEST(AudioBuffer, makeAudioBuffer) {
    const auto buffer { audio_buffer::makeAudioBuffer<int>(2, 5) };

    EXPECT_EQ(buffer->numberOfChannels(), 2);
    EXPECT_EQ(buffer->bufferLength(), 5);

    const auto anotherBuffer { audio_buffer::makeAudioBuffer<int>(3, 1) };

    EXPECT_EQ(anotherBuffer->numberOfChannels(), 3);
    EXPECT_EQ(anotherBuffer->bufferLength(), 1);
}

TEST(AudioBuffer, clearAudioBuffer) {
    std::array samples { 1, 2, 3, 4, 5, 6, 7, 8, 9 };

    const auto buffer { audio_buffer::makeAudioBuffer<int>(3, 3) };
    buffer->copyFromRawBuffer(samples.data(), 3, 3, false);

    buffer->clear(3);
    buffer->writeToRawBuffer(samples.data(), 3, 3, false);
    EXPECT_EQ(samples, (std::array { 1, 2, 3, 4, 5, 6, 7, 8, 9 }));

    buffer->clear(1);
    buffer->writeToRawBuffer(samples.data(), 3, 3, false);
    EXPECT_EQ(samples, (std::array { 1, 2, 3, 0, 0, 0, 7, 8, 9 }));

    buffer->clear(0);
    buffer->writeToRawBuffer(samples.data(), 3, 3, false);
    EXPECT_EQ(samples, (std::array { 0, 0, 0, 0, 0, 0, 7, 8, 9 }));

    buffer->clear(2);
    buffer->writeToRawBuffer(samples.data(), 3, 3, false);
    EXPECT_EQ(samples, (std::array { 0, 0, 0, 0, 0, 0, 0, 0, 0 }));

    samples = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };

    buffer->clear();
    buffer->writeToRawBuffer(samples.data(), 3, 3, false);
    EXPECT_EQ(samples, (std::array { 0, 0, 0, 0, 0, 0, 0, 0, 0 }));
}

TEST(AudioBuffer, addFrom) {
    std::array samplesDest { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    std::array samplesSrc { 11, 22, 33, 44 };

    const auto bufferDest { audio_buffer::makeAudioBuffer<int>(3, 3) };
    bufferDest->copyFromRawBuffer(samplesDest.data(), 3, 3, false);

    const auto bufferSrc { audio_buffer::makeAudioBuffer<int>(2, 2) };
    bufferSrc->copyFromRawBuffer(samplesSrc.data(), 2, 2, false);

    bufferDest->addFrom(*bufferSrc, 2, 0);
    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 1, 2, 3, 4, 5, 6, 7, 8, 9 }));

    bufferDest->addFrom(*bufferSrc, 0, 3);
    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 1, 2, 3, 4, 5, 6, 7, 8, 9 }));

    bufferDest->addFrom(*bufferSrc, 1, 2);
    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 1, 2, 3, 4, 5, 6, 40, 52, 9 }));

    bufferDest->addFrom(*bufferSrc, 0, 0);
    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 12, 24, 3, 4, 5, 6, 40, 52, 9 }));

    bufferSrc->addFrom(*bufferDest, 1, 1);
    bufferSrc->writeToRawBuffer(samplesSrc.data(), 2, 2, false);
    EXPECT_EQ(samplesSrc, (std::array { 11, 22, 37, 49 }));
}

TEST(AudioBuffer, copyFrom) {
    std::array samplesDest { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    std::array samplesSrc { 11, 22, 33, 44 };

    const auto bufferDest { audio_buffer::makeAudioBuffer<int>(3, 3) };
    bufferDest->copyFromRawBuffer(samplesDest.data(), 3, 3, false);

    const auto bufferSrc { audio_buffer::makeAudioBuffer<int>(2, 2) };
    bufferSrc->copyFromRawBuffer(samplesSrc.data(), 2, 2, false);

    bufferDest->copyFrom(*bufferSrc, 2, 0);
    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 1, 2, 3, 4, 5, 6, 7, 8, 9 }));

    bufferDest->copyFrom(*bufferSrc, 0, 3);
    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 1, 2, 3, 4, 5, 6, 7, 8, 9 }));

    bufferDest->copyFrom(*bufferSrc, 1, 2);
    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 1, 2, 3, 4, 5, 6, 33, 44, 9 }));

    bufferDest->copyFrom(*bufferSrc, 0, 0);
    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 11, 22, 3, 4, 5, 6, 33, 44, 9 }));

    bufferSrc->copyFrom(*bufferDest, 1, 1);
    bufferSrc->writeToRawBuffer(samplesSrc.data(), 2, 2, false);
    EXPECT_EQ(samplesSrc, (std::array { 11, 22, 4, 5 }));
}

TEST(AudioBuffer, assignmentOperator) {
    std::array samplesDest { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    std::array samplesSrc { 11, 22, 33, 44 };

    const auto bufferDest { audio_buffer::makeAudioBuffer<int>(3, 3) };
    bufferDest->copyFromRawBuffer(samplesDest.data(), 3, 3, false);

    const auto bufferSrc { audio_buffer::makeAudioBuffer<int>(2, 2) };
    bufferSrc->copyFromRawBuffer(samplesSrc.data(), 2, 2, false);

    *bufferDest = *bufferSrc;
    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 11, 22, 3, 33, 44, 6, 7, 8, 9 }));

    std::array samplesDest2 { 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 1100, 1200 };

    const auto bufferDest2 { audio_buffer::makeAudioBuffer<int>(4, 3) };
    bufferDest2->copyFromRawBuffer(samplesDest2.data(), 4, 3, false);

    *bufferSrc = *bufferDest2;

    bufferSrc->writeToRawBuffer(samplesSrc.data(), 2, 2, false);
    EXPECT_EQ(samplesSrc, (std::array { 100, 200, 400, 500 }));

    *bufferDest2 = *bufferDest;

    bufferDest2->writeToRawBuffer(samplesDest2.data(), 4, 3, false);
    EXPECT_EQ(samplesDest2, (std::array { 11, 22, 3, 33, 44, 6, 7, 8, 9, 1000, 1100, 1200 }));
}

TEST(AudioBuffer, additionAssignmentOperator) {
    std::array samplesDest { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    std::array samplesSrc { 11, 22, 33, 44 };

    const auto bufferDest { audio_buffer::makeAudioBuffer<int>(3, 3) };
    bufferDest->copyFromRawBuffer(samplesDest.data(), 3, 3, false);

    const auto bufferSrc { audio_buffer::makeAudioBuffer<int>(2, 2) };
    bufferSrc->copyFromRawBuffer(samplesSrc.data(), 2, 2, false);

    *bufferDest += *bufferDest;

    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 1, 2, 3, 4, 5, 6, 7, 8, 9 }));

    *bufferDest += *bufferSrc;

    bufferDest->writeToRawBuffer(samplesDest.data(), 3, 3, false);
    EXPECT_EQ(samplesDest, (std::array { 12, 24, 3, 37, 49, 6, 7, 8, 9 }));

    std::array samplesDest2 { 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 1100, 1200 };

    const auto bufferDest2 { audio_buffer::makeAudioBuffer<int>(4, 3) };
    bufferDest2->copyFromRawBuffer(samplesDest2.data(), 4, 3, false);

    *bufferSrc += *bufferDest2;

    bufferSrc->writeToRawBuffer(samplesSrc.data(), 2, 2, false);
    EXPECT_EQ(samplesSrc, (std::array { 111, 222, 433, 544 }));

    *bufferDest2 += *bufferDest;

    bufferDest2->writeToRawBuffer(samplesDest2.data(), 4, 3, false);
    EXPECT_EQ(samplesDest2, (std::array { 112, 224, 303, 437, 549, 606, 707, 808, 909, 1000, 1100, 1200 }));
}

TEST(AudioBuffer, deinterleave) {
    std::array audioSamples { 1, 2, 3, 4, 5, 6, 1, 2, 3, 4, 5, 6, 1, 2, 3, 4, 5, 6, 1, 2, 3, 4, 5, 6 };
    const auto audioBuffer { audio_buffer::makeAudioBuffer<int>(6, 4) };
    audioBuffer->copyFromRawBuffer(audioSamples.data(), 6, 4, true);

    audioBuffer->writeToRawBuffer(audioSamples.data(), 6, 4, false);
    EXPECT_EQ(audioSamples, (std::array { 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6 }));

    std::array audioSamples2 { 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3 };
    const auto audioBuffer2 { audio_buffer::makeAudioBuffer<int>(3, 5) };
    audioBuffer2->copyFromRawBuffer(audioSamples2.data(), 3, 5, true);

    audioBuffer2->writeToRawBuffer(audioSamples2.data(), 3, 5, false);
    EXPECT_EQ(audioSamples2, (std::array { 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3 }));

    std::array audioSamples3 { 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3 };
    const auto audioBuffer3 { audio_buffer::makeAudioBuffer<int>(3, 5) };
    audioBuffer3->copyFromRawBuffer(audioSamples3.data(), 3, 3, true, 2);

    audioBuffer3->writeToRawBuffer(audioSamples3.data(), 3, 5, false);
    EXPECT_EQ(audioSamples3, (std::array { 0, 0, 1, 1, 1, 0, 0, 2, 2, 2, 0, 0, 3, 3, 3 }));
}

TEST(AudioBuffer, interleave) {
    std::array audioSamples { 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6 };
    const auto audioBuffer { audio_buffer::makeAudioBuffer<int>(6, 4) };
    audioBuffer->copyFromRawBuffer(audioSamples.data(), 6, 4, false);

    audioBuffer->writeToRawBuffer(audioSamples.data(), 6, 4, true);
    EXPECT_EQ(audioSamples, (std::array { 1, 2, 3, 4, 5, 6, 1, 2, 3, 4, 5, 6, 1, 2, 3, 4, 5, 6, 1, 2, 3, 4, 5, 6 }));

    std::array audioSamples2 { 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3 };
    const auto audioBuffer2 { audio_buffer::makeAudioBuffer<int>(3, 5) };
    audioBuffer2->copyFromRawBuffer(audioSamples2.data(), 3, 5, false);

    audioBuffer2->writeToRawBuffer(audioSamples2.data(), 3, 5, true);
    EXPECT_EQ(audioSamples2, (std::array { 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3 }));

    std::array audioSamples3 { 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3 };
    // buffer read is { 1, 1, 1, 1, 1, 2, 2, 2, 2 } because 3x3
    // copied is { 0, 0, 1, 1, 1, 0, 0, 1, 1, 2, 0, 0, 2, 2, 2 }
    // interleaved is { 0, 0, 0, 0, 0, 0, 1, 1, 2, 1, 1, 2, 1, 2, 2 }

    // Test should be done with a 3x3 support array
    const auto audioBuffer3 { audio_buffer::makeAudioBuffer<int>(3, 5) };
    audioBuffer3->copyFromRawBuffer(audioSamples3.data(), 3, 3, false, 2);

    audioBuffer3->writeToRawBuffer(audioSamples3.data(), 3, 5, true);
    EXPECT_EQ(audioSamples3, (std::array { 0, 0, 0, 0, 0, 0, 1, 1, 2, 1, 1, 2, 1, 2, 2 }));
}

// Not interleaved, and fewer samples than the buffer holds: each channel stays apart, and nothing is written past them
TEST(AudioBuffer, copyFewerSamplesThanTheBufferHolds) {
    constexpr std::array source { 1, 1, 2, 2 };
    const auto audioBuffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    audioBuffer->copyFromRawBuffer(source.data(), 2, 2, false);

    EXPECT_TRUE(std::ranges::equal(audioBuffer->view(0).m_leftMono, std::array { 1, 1, 0, 0 }));
    EXPECT_TRUE(std::ranges::equal(audioBuffer->view(1).m_leftMono, std::array { 2, 2, 0, 0 }));

    std::array destination { 9, 9, 9, 9, 9, 9, 9, 9 };
    audioBuffer->writeToRawBuffer(destination.data(), 2, 2, false);

    EXPECT_EQ(destination, (std::array { 1, 1, 2, 2, 9, 9, 9, 9 }));
}

TEST(AudioBuffer, view) {
    std::array audioSamples { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
    const auto audioBuffer { audio_buffer::makeAudioBuffer<int>(5, 2) };
    audioBuffer->copyFromRawBuffer(audioSamples.data(), 5, 2, false);

    for (audio_device::ChannelCount_t channel { 0 }; channel < audio_device::ChannelCount_t { 4 }; channel += 2) {
        auto view { audioBuffer->view(channel, channel + 1) };
        ASSERT_NE(view.m_leftMono.data(), nullptr);
        EXPECT_EQ(view.m_leftMono.size(), 2);

        ASSERT_NE(view.m_right.data(), nullptr);
        EXPECT_EQ(view.m_right.size(), 2);

        for (size_t i { 0 }; i < view.m_leftMono.size(); ++i) {
            EXPECT_EQ(view.m_leftMono[i], audioSamples[channel * 2 + i]);
            view.m_leftMono[i] *= 2;
        }

        for (size_t i { 0 }; i < view.m_right.size(); ++i) {
            EXPECT_EQ(view.m_right[i], audioSamples[(channel * 2) + i + 2]);
            view.m_right[i] *= 2;
        }
    }

    auto view { audioBuffer->view(4, 5) };
    ASSERT_NE(view.m_leftMono.data(), nullptr);
    EXPECT_EQ(view.m_leftMono.size(), 2);

    ASSERT_EQ(view.m_right.data(), nullptr);

    for (size_t i { 0 }; i < view.m_leftMono.size(); ++i) {
        EXPECT_EQ(view.m_leftMono[i], audioSamples[4 * 2 + i]);
        view.m_leftMono[i] *= 2;
    }

    audioBuffer->writeToRawBuffer(audioSamples.data(), 5, 2, false);
    EXPECT_EQ(audioSamples, (std::array { 2, 4, 6, 8, 10, 12, 14, 16, 18, 20 }));

    view = audioBuffer->view(5);
    ASSERT_EQ(view.m_leftMono.data(), nullptr);
    ASSERT_EQ(view.m_right.data(), nullptr);
}

TEST(AudioBuffer, viewFromFirstChannel) {
    // 4 channels of 2 frames: 1,2 then 3,4 then 5,6 then 7,8
    constexpr std::array audioSamples { 1, 2, 3, 4, 5, 6, 7, 8 };
    const auto audioBuffer { audio_buffer::makeAudioBuffer<int>(4, 2) };
    audioBuffer->copyFromRawBuffer(audioSamples.data(), 4, 2, false);

    // Channels 0 and 1 counted from channel 2: channels 2 and 3
    const auto stereoView { audioBuffer->view(0, 1, 2) };
    EXPECT_TRUE(std::ranges::equal(stereoView.m_leftMono, std::array { 5, 6 }));
    EXPECT_TRUE(std::ranges::equal(stereoView.m_right, std::array { 7, 8 }));

    // Channel 1 counted from channel 2: channel 3
    const auto monoView { audioBuffer->view(1, std::nullopt, 2) };
    EXPECT_TRUE(std::ranges::equal(monoView.m_leftMono, std::array { 7, 8 }));
    EXPECT_TRUE(monoView.m_right.empty());

    // Channel 1 counted from channel 3 is channel 4, which the buffer doesn't have
    const auto outsideView { audioBuffer->view(0, 1, 3) };
    EXPECT_TRUE(std::ranges::equal(outsideView.m_leftMono, std::array { 7, 8 }));
    EXPECT_TRUE(outsideView.m_right.empty());
}

TEST(AudioBuffer, resize) {
    constexpr std::array audioSamples { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    std::array output { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

    const auto audioBuffer { audio_buffer::makeAudioBuffer<int>(2, 5) };
    audioBuffer->copyFromRawBuffer(audioSamples.data(), 2, 5, false);

    audioBuffer->writeToRawBuffer(output.data(), 2, 5, false);
    EXPECT_EQ(output, (std::array { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 0 }));

    audioBuffer->resize(3, 4);
    audioBuffer->copyFromRawBuffer(audioSamples.data(), 3, 4, false);

    output.fill(0);
    audioBuffer->writeToRawBuffer(output.data(), 3, 4, false);
    EXPECT_EQ(output, (std::array { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }));

    audioBuffer->resize(4, 3);
    audioBuffer->copyFromRawBuffer(audioSamples.data(), 4, 3, false);

    output.fill(0);
    audioBuffer->writeToRawBuffer(output.data(), 4, 3, false);
    EXPECT_EQ(output, (std::array { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }));

    audioBuffer->resize(2, 2);
    audioBuffer->copyFromRawBuffer(audioSamples.data(), 2, 2, false);

    output.fill(0);
    audioBuffer->writeToRawBuffer(output.data(), 2, 2, false);
    EXPECT_EQ(output, (std::array { 1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0 }));
}

TEST(AudioBuffer, computeStats) {
    constexpr std::array audioSamples { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    const auto audioBuffer { audio_buffer::makeAudioBuffer<int>(2, 6) };
    audioBuffer->copyFromRawBuffer(audioSamples.data(), 2, 6, false);

    {
        const auto [min, max, rms] { audioBuffer->computeStats(0) };
        EXPECT_EQ(min, 1);
        EXPECT_EQ(max, 6);
        EXPECT_NEAR(rms, 3.894440481849308f, std::numeric_limits<float>::epsilon());
    }

    {
        const auto [min, max, rms] { audioBuffer->computeStats(1) };
        EXPECT_EQ(min, 7);
        EXPECT_EQ(max, 12);
        EXPECT_NEAR(rms, 9.652288157046839f, std::numeric_limits<float>::epsilon());
    }

    {
        const auto [min, max, rms] { audioBuffer->computeStats(2) };
        EXPECT_EQ(min, std::numeric_limits<int>::max());
        EXPECT_EQ(max, std::numeric_limits<int>::lowest());
        EXPECT_EQ(rms, 0.0f);
    }

    {
        const auto emptyBuffer { audio_buffer::makeAudioBuffer<int>(2, 0) };
        const auto [min, max, rms] { emptyBuffer->computeStats(0) };
        EXPECT_EQ(min, std::numeric_limits<int>::max());
        EXPECT_EQ(max, std::numeric_limits<int>::lowest());
        EXPECT_EQ(rms, 0.0f);
    }
}