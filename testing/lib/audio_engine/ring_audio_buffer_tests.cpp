#include <gtest/gtest.h>

import std;
import ring_audio_buffer;
import audio_device;
import audio_stream_params;
import audio_buffer;

using namespace audio_engine;

TEST(RingAudioBuffer, makeRingAudioBuffer) {
    auto rbResult { ring_audio_buffer::makeRingAudioBuffer<float>(1, 1) };
    EXPECT_TRUE(rbResult.has_value());

    rbResult = ring_audio_buffer::makeRingAudioBuffer<float>(0, 0);
    ASSERT_FALSE(rbResult.has_value());
    ASSERT_EQ(rbResult.error(), std::string { "Unable to initialize ring buffer" });
}

TEST(RingAudioBuffer, numberOfChannels) {
    ring_audio_buffer::RingAudioBuffer<float> rb { audio_device::ChannelCount_t { 3 }, audio_stream_params::BufferLength_t { 8 } };
    EXPECT_EQ(rb.numberOfChannels(), audio_device::ChannelCount_t { 3 });
}

TEST(RingAudioBuffer, enqueueChannels) {
    // 2 channels, capacity 4 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 4 }
    };

    // 4 channels of 2 frames: 1,2 then 3,4 then 5,6 then 7,8
    constexpr std::array input { 1,2, 3,4, 5,6, 7,8 };
    const auto inputBuffer { audio_buffer::makeAudioBuffer<int>(4, 2) };
    inputBuffer->copyFromRawBuffer(input.data(), 4, 2, false);

    // Channels 1 and 2
    ASSERT_TRUE(rb.enqueue(*inputBuffer, 1));

    // Channels 3 and 4: the buffer has no channel 4, so nothing is written
    EXPECT_FALSE(rb.enqueue(*inputBuffer, 3));

    // Channels 2 and 3, which fill the ring
    ASSERT_TRUE(rb.enqueue(*inputBuffer, 2));

    // No room left: nothing is written
    EXPECT_FALSE(rb.enqueue(*inputBuffer, 0));

    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*outputBuffer));
    ASSERT_EQ(outputBuffer->bufferLength(), 4);

    std::array<int, 8> outputSamples {};
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 4, true);

    // Interleaved: the 2 frames of channels 1 and 2, then the 2 frames of channels 2 and 3
    EXPECT_EQ(outputSamples, (std::array { 3,5, 4,6, 5,7, 6,8 }));
}

TEST(RingAudioBuffer, enqueueDequeue) {
    std::array inputSamples { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
    const auto inputAudioBuffer { audio_buffer::makeAudioBuffer<int>(3, 3)};
    inputAudioBuffer->copyFromRawBuffer(inputSamples.data(), 3, 3);

    ring_audio_buffer::RingAudioBuffer<int> rb {audio_device::ChannelCount_t { 3 }, audio_stream_params::BufferLength_t { 9 } };

    for (int i { 0 }; i < 3; ++i) {
        EXPECT_TRUE(rb.enqueue(*inputAudioBuffer));
        std::ranges::transform(inputSamples, inputSamples.begin(), [] (auto sample) { return ++sample; });
        inputAudioBuffer->copyFromRawBuffer(inputSamples.data(), 3, 3);
    }

    EXPECT_FALSE(rb.enqueue(*inputAudioBuffer));

    constexpr std::array expectedResult { 0, 1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 3, 4, 5, 6, 7, 8, 9, 2, 3, 4, 5, 6, 7, 8, 9, 10 };

    std::array<int, 27> outputSamples {};
    const auto outputAudioBuffer { audio_buffer::makeAudioBuffer<int>(3, 3)};
    outputAudioBuffer->copyFromRawBuffer(outputSamples.data(), 3, 3);

    EXPECT_TRUE(rb.dequeue(*outputAudioBuffer));
    outputAudioBuffer->writeToRawBuffer(outputSamples.data(), 3, 9);

    EXPECT_EQ(outputSamples, expectedResult);
    EXPECT_TRUE(rb.dequeue(*outputAudioBuffer));
}

TEST(RingAudioBuffer, wraparound) {
    // 2 channels, capacity 8 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 8 }
    };

    // Advance write/read pointers to 6 then discard
    constexpr std::array firstInput { 1,2, 3,4, 5,6, 7,8, 9,10, 11,12 };
    const auto firstBuffer { audio_buffer::makeAudioBuffer<int>(2, 6) };
    firstBuffer->copyFromRawBuffer(firstInput.data(), 2, 6, true);
    ASSERT_TRUE(rb.enqueue(*firstBuffer));

    const auto discardBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*discardBuffer));
    // write ptr = 6, read ptr = 6

    // Enqueue 2 frames — fits in the 2 contiguous slots remaining (pos 6,7)
    // write ptr wraps to 0
    const std::array secondInput { 100,200, 300,400 };
    const auto secondBuffer { audio_buffer::makeAudioBuffer<int>(2, 2) };
    secondBuffer->copyFromRawBuffer(secondInput.data(), 2, 2, true);
    ASSERT_TRUE(rb.enqueue(*secondBuffer));

    // Enqueue 4 frames — fits in the 4 contiguous slots at start (pos 0-3)
    // write ptr advances to 4
    constexpr std::array thirdInput { 500,600, 700,800, 900,1000, 1100,1200 };
    const auto thirdBuffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    thirdBuffer->copyFromRawBuffer(thirdInput.data(), 2, 4, true);
    ASSERT_TRUE(rb.enqueue(*thirdBuffer));
    // read ptr = 6, write ptr = 4: what dequeue reads runs across the end of the ring

    // Dequeue: the 2 frames at pos 6,7, then the 4 at pos 0-3, which miniaudio hands over as one contiguous block
    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*outputBuffer));

    ASSERT_EQ(outputBuffer->numberOfChannels(), 2);
    ASSERT_EQ(outputBuffer->bufferLength(), 6);

    std::array<int, 12> outputSamples {};
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 6, true);

    // Expected: secondInput followed by thirdInput, interleaved
    constexpr std::array expectedResult { 100,200, 300,400, 500,600, 700,800, 900,1000, 1100,1200 };
    EXPECT_EQ(outputSamples, expectedResult);
}

TEST(RingAudioBuffer, enqueue_wraparound) {
    // 2 channels, capacity 8 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 8 }
    };

    // Advance write/read pointers to 6, then discard
    constexpr std::array firstInput { 1,2, 3,4, 5,6, 7,8, 9,10, 11,12 };
    const auto firstBuffer { audio_buffer::makeAudioBuffer<int>(2, 6) };
    firstBuffer->copyFromRawBuffer(firstInput.data(), 2, 6, true);
    ASSERT_TRUE(rb.enqueue(*firstBuffer));

    const auto discardBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*discardBuffer));
    // write ptr = 6, read ptr = 6

    // Single enqueue of 4 frames spanning the boundary:
    // frames 0-1 of input → ring positions 6-7
    // frames 2-3 of input → ring positions 0-1  ← exercises enqueue wraparound
    constexpr std::array wrapInput { 100,200, 300,400, 500,600, 700,800 };
    const auto wrapBuffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    wrapBuffer->copyFromRawBuffer(wrapInput.data(), 2, 4, true);
    ASSERT_TRUE(rb.enqueue(*wrapBuffer));
    // write ptr = 2, read ptr = 6

    // Dequeue and verify round-trip integrity
    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*outputBuffer));

    ASSERT_EQ(outputBuffer->numberOfChannels(), 2);
    ASSERT_EQ(outputBuffer->bufferLength(), 4);

    std::array<int, 8> outputSamples {};
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 4, true);

    EXPECT_EQ(outputSamples, wrapInput);
}

TEST(RingAudioBuffer, enqueueAllOrNothing) {
    // 2 channels, capacity 8 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 8 }
    };

    constexpr std::array firstInput { 1,2, 3,4, 5,6, 7,8, 9,10, 11,12 };
    const auto firstBuffer { audio_buffer::makeAudioBuffer<int>(2, 6) };
    firstBuffer->copyFromRawBuffer(firstInput.data(), 2, 6, true);
    ASSERT_TRUE(rb.enqueue(*firstBuffer));

    // 4 frames don't fit in the 2 frames left: nothing must be written
    constexpr std::array tooBigInput { 100,200, 300,400, 500,600, 700,800 };
    const auto tooBigBuffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    tooBigBuffer->copyFromRawBuffer(tooBigInput.data(), 2, 4, true);
    EXPECT_FALSE(rb.enqueue(*tooBigBuffer));

    // The 2 free frames are still there
    constexpr std::array fittingInput { 13,14, 15,16 };
    const auto fittingBuffer { audio_buffer::makeAudioBuffer<int>(2, 2) };
    fittingBuffer->copyFromRawBuffer(fittingInput.data(), 2, 2, true);
    ASSERT_TRUE(rb.enqueue(*fittingBuffer));

    // The ring holds the first and the fitting buffer, and nothing from the one that failed
    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*outputBuffer));
    ASSERT_EQ(outputBuffer->bufferLength(), 8);

    std::array<int, 16> outputSamples {};
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 8, true);

    constexpr std::array expectedSamples { 1,2, 3,4, 5,6, 7,8, 9,10, 11,12, 13,14, 15,16 };
    EXPECT_EQ(outputSamples, expectedSamples);
}

TEST(RingAudioBuffer, droppedFrames) {
    // 2 channels, capacity 4 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 4 }
    };

    const auto inputBuffer { audio_buffer::makeAudioBuffer<int>(2, 3) };
    ASSERT_TRUE(rb.enqueue(*inputBuffer));
    EXPECT_EQ(rb.droppedFrames(), std::size_t { 0 });

    // 3 frames don't fit in the 1 frame left: all 3 are dropped
    EXPECT_FALSE(rb.enqueue(*inputBuffer));
    EXPECT_EQ(rb.droppedFrames(), std::size_t { 3 });

    // Channels the buffer doesn't have aren't a full ring: nothing is counted
    EXPECT_FALSE(rb.enqueue(*inputBuffer, 1));
    EXPECT_EQ(rb.droppedFrames(), std::size_t { 3 });

    // Once read, the ring has room again, and the count keeps adding up
    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*outputBuffer));
    ASSERT_TRUE(rb.enqueue(*inputBuffer));
    EXPECT_FALSE(rb.enqueue(*inputBuffer));
    EXPECT_EQ(rb.droppedFrames(), std::size_t { 6 });
}

TEST(RingAudioBuffer, dequeueFrames) {
    // 2 channels, capacity 8 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 8 }
    };

    constexpr std::array input { 1,2, 3,4, 5,6, 7,8, 9,10, 11,12 };
    const auto inputBuffer { audio_buffer::makeAudioBuffer<int>(2, 6) };
    inputBuffer->copyFromRawBuffer(input.data(), 2, 6, true);
    ASSERT_TRUE(rb.enqueue(*inputBuffer));

    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    std::array<int, 8> outputSamples {};

    // 4 of the 6 frames: the other 2 stay in the ring
    EXPECT_EQ(rb.dequeue(*outputBuffer, 4), 4);
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 4, true);
    EXPECT_EQ(outputSamples, (std::array { 1,2, 3,4, 5,6, 7,8 }));

    // Only 2 frames left: the other 2 requested frames are silence
    EXPECT_EQ(rb.dequeue(*outputBuffer, 4), 2);
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 4, true);
    EXPECT_EQ(outputSamples, (std::array { 9,10, 11,12, 0,0, 0,0 }));

    // Empty ring: nothing read, and the buffer was never resized
    EXPECT_EQ(rb.dequeue(*outputBuffer, 4), 0);
    EXPECT_EQ(outputBuffer->numberOfChannels(), 2);
    EXPECT_EQ(outputBuffer->bufferLength(), 4);
}

TEST(RingAudioBuffer, dequeueFramesWraparound) {
    // 2 channels, capacity 8 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 8 }
    };

    // Move the read and write positions to 6
    const auto firstBuffer { audio_buffer::makeAudioBuffer<int>(2, 6) };
    ASSERT_TRUE(rb.enqueue(*firstBuffer));
    const auto discardBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*discardBuffer));

    // Two writes: ring positions 6-7, then 0-1
    constexpr std::array endInput { 100,200, 300,400 };
    const auto endBuffer { audio_buffer::makeAudioBuffer<int>(2, 2) };
    endBuffer->copyFromRawBuffer(endInput.data(), 2, 2, true);
    ASSERT_TRUE(rb.enqueue(*endBuffer));

    constexpr std::array startInput { 500,600, 700,800 };
    const auto startBuffer { audio_buffer::makeAudioBuffer<int>(2, 2) };
    startBuffer->copyFromRawBuffer(startInput.data(), 2, 2, true);
    ASSERT_TRUE(rb.enqueue(*startBuffer));

    // One read across the end of the ring
    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    EXPECT_EQ(rb.dequeue(*outputBuffer, 4), 4);

    std::array<int, 8> outputSamples {};
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 4, true);
    EXPECT_EQ(outputSamples, (std::array { 100,200, 300,400, 500,600, 700,800 }));
}

TEST(RingAudioBuffer, dequeueFramesLeavesRestOfBuffer) {
    // 2 channels, capacity 8 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 8 }
    };

    constexpr std::array input { 1,2, 3,4, 5,6, 7,8, 9,10, 11,12 };
    const auto inputBuffer { audio_buffer::makeAudioBuffer<int>(2, 6) };
    inputBuffer->copyFromRawBuffer(input.data(), 2, 6, true);
    ASSERT_TRUE(rb.enqueue(*inputBuffer));

    // A 4-frame buffer filled with -1, of which only the first 2 frames are requested
    constexpr std::array marker { -1,-1, -1,-1, -1,-1, -1,-1 };
    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    outputBuffer->copyFromRawBuffer(marker.data(), 2, 4, true);

    EXPECT_EQ(rb.dequeue(*outputBuffer, 2), 2);

    std::array<int, 8> outputSamples {};
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 4, true);
    EXPECT_EQ(outputSamples, (std::array { 1,2, 3,4, -1,-1, -1,-1 }));

    // Asking for more than the buffer holds reads only what fits
    EXPECT_EQ(rb.dequeue(*outputBuffer, 10), 4);
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 4, true);
    EXPECT_EQ(outputSamples, (std::array { 5,6, 7,8, 9,10, 11,12 }));
}

TEST(RingAudioBuffer, reset) {
    // 2 channels, capacity 8 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 8 }
    };

    // Enqueue some frames and leave them unread
    constexpr std::array input { 1,2, 3,4, 5,6, 7,8 };
    const auto inputBuffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    inputBuffer->copyFromRawBuffer(input.data(), 2, 4, true);
    ASSERT_TRUE(rb.enqueue(*inputBuffer));

    // Reset before draining — simulates stopping a recording with unread backlog still in the buffer
    rb.reset();

    // After reset, there should be nothing to dequeue
    const auto emptyCheckBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*emptyCheckBuffer));
    EXPECT_EQ(emptyCheckBuffer->numberOfChannels(), 2);
    EXPECT_EQ(emptyCheckBuffer->bufferLength(), 0);

    // Ring buffer must still be fully usable after reset: fill it completely again
    constexpr std::array secondInput { 10,20, 30,40, 50,60, 70,80, 90,100, 110,120, 130,140, 150,160 };
    const auto secondBuffer { audio_buffer::makeAudioBuffer<int>(2, 8) };
    secondBuffer->copyFromRawBuffer(secondInput.data(), 2, 8, true);
    ASSERT_TRUE(rb.enqueue(*secondBuffer));

    // Buffer is now full (8/8 frames), a further enqueue must fail
    const auto overflowBuffer { audio_buffer::makeAudioBuffer<int>(2, 1) };
    EXPECT_FALSE(rb.enqueue(*overflowBuffer));

    // Dequeue should return exactly what was written post-reset, from the start
    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*outputBuffer));

    ASSERT_EQ(outputBuffer->numberOfChannels(), 2);
    ASSERT_EQ(outputBuffer->bufferLength(), 8);

    std::array<int, 16> outputSamples {};
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 8, true);

    EXPECT_EQ(outputSamples, secondInput);
}

TEST(RingAudioBuffer, resetAfterWraparound) {
    // 2 channels, capacity 8 frames
    ring_audio_buffer::RingAudioBuffer<int> rb {
        audio_device::ChannelCount_t { 2 },
        audio_stream_params::BufferLength_t { 8 }
    };

    // Advance write/read pointers to 6, near the end of the ring, like the wraparound test
    constexpr std::array firstInput { 1,2, 3,4, 5,6, 7,8, 9,10, 11,12 };
    const auto firstBuffer { audio_buffer::makeAudioBuffer<int>(2, 6) };
    firstBuffer->copyFromRawBuffer(firstInput.data(), 2, 6, true);
    ASSERT_TRUE(rb.enqueue(*firstBuffer));

    const auto discardBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*discardBuffer));
    // write ptr = 6, read ptr = 6

    // Enqueue 4 more frames, unread — leaves a backlog straddling the wrap boundary
    constexpr std::array secondInput { 100,200, 300,400, 500,600, 700,800 };
    const auto secondBuffer { audio_buffer::makeAudioBuffer<int>(2, 4) };
    secondBuffer->copyFromRawBuffer(secondInput.data(), 2, 4, true);
    ASSERT_TRUE(rb.enqueue(*secondBuffer));
    // write ptr = 2, read ptr = 6 — 4 unread frames left over, wrapped

    // Reset must clear this backlog regardless of wraparound state
    rb.reset();

    const auto emptyCheckBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*emptyCheckBuffer));
    EXPECT_EQ(emptyCheckBuffer->bufferLength(), 0);

    // Buffer must behave as freshly constructed: full capacity available again
    constexpr std::array thirdInput { 1,1, 2,2, 3,3, 4,4, 5,5, 6,6, 7,7, 8,8 };
    const auto thirdBuffer { audio_buffer::makeAudioBuffer<int>(2, 8) };
    thirdBuffer->copyFromRawBuffer(thirdInput.data(), 2, 8, true);
    ASSERT_TRUE(rb.enqueue(*thirdBuffer));

    const auto outputBuffer { audio_buffer::makeAudioBuffer<int>(0, 0) };
    ASSERT_TRUE(rb.dequeue(*outputBuffer));
    ASSERT_EQ(outputBuffer->bufferLength(), 8);

    std::array<int, 16> outputSamples {};
    outputBuffer->writeToRawBuffer(outputSamples.data(), 2, 8, true);
    EXPECT_EQ(outputSamples, thirdInput);
}