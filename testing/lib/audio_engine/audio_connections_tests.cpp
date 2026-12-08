#include <gtest/gtest.h>

import std;
import audio_device;
import audio_stream_params;
import audio_buffer;
import ring_audio_buffer;
import audio_connections;

using namespace audio_engine;

namespace {

// Everything the ring holds, interleaved
auto drain(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer) -> std::vector<float> {
    const auto buffer { audio_buffer::makeAudioBuffer<float>(0, 0) };
    EXPECT_TRUE(ringAudioBuffer.dequeue(*buffer));

    std::vector<float> samples(buffer->numberOfChannels() * buffer->bufferLength());
    buffer->writeToRawBuffer(samples.data(), buffer->numberOfChannels(), buffer->bufferLength(), true);
    return samples;
}

// The output side, as the engine runs it on every block: each ring gets its channels of buffer
auto enqueueBlock(audio_connections::AudioConnections& audioConnections, const audio_buffer::AudioBuffer<float>& buffer) -> void {
    audioConnections.forEach([&buffer] (ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer, const audio_device::ChannelCount_t firstChannel) {
        std::ignore = ringAudioBuffer.enqueue(buffer, firstChannel);
    });
}

}

TEST(AudioConnections, connect) {
    constexpr std::size_t MAX_CONNECTIONS { 3 };
    audio_connections::AudioConnections audioConnections { MAX_CONNECTIONS };
    ring_audio_buffer::RingAudioBuffer<float> ring { audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 16 } };

    EXPECT_EQ(audioConnections.connect(ring, 0), (std::expected<void, std::string> {}));
    EXPECT_EQ(audioConnections.connect(ring, 2), std::unexpected { std::string { "Ring already connected" } });

    // Every connection the constructor made is taken
    std::vector<std::unique_ptr<ring_audio_buffer::RingAudioBuffer<float>>> otherRings {};

    for (std::size_t connection { 1 }; connection < MAX_CONNECTIONS; ++connection) {
        otherRings.push_back(ring_audio_buffer::makeRingAudioBuffer<float>(1, 16).value());
        EXPECT_EQ(audioConnections.connect(*otherRings.back(), 0), (std::expected<void, std::string> {}));
    }

    ring_audio_buffer::RingAudioBuffer<float> lastRing { audio_device::ChannelCount_t { 1 }, audio_stream_params::BufferLength_t { 16 } };
    EXPECT_EQ(audioConnections.connect(lastRing, 0), std::unexpected { std::string { "No free connection" } });

    // A disconnected ring frees its connection, and disconnecting it again does nothing
    audioConnections.disconnect(ring);
    audioConnections.disconnect(ring);
    EXPECT_EQ(audioConnections.connect(lastRing, 0), (std::expected<void, std::string> {}));

    // Every connection free again
    audioConnections.disconnectAll();
    EXPECT_EQ(audioConnections.connect(ring, 0), (std::expected<void, std::string> {}));
    audioConnections.disconnect(ring);
}

// The output side: every connected ring gets whole blocks of its own channels, until it's disconnected
TEST(AudioConnections, fillsRings) {
    audio_connections::AudioConnections audioConnections { 2 };

    // 3 channels of 2 frames: 1,2 then 3,4 then 5,6
    constexpr std::array samples { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f };
    const auto buffer { audio_buffer::makeAudioBuffer<float>(3, 2) };
    buffer->copyFromRawBuffer(samples.data(), 3, 2, false);

    ring_audio_buffer::RingAudioBuffer<float> everyChannel { audio_device::ChannelCount_t { 3 }, audio_stream_params::BufferLength_t { 8 } };
    ring_audio_buffer::RingAudioBuffer<float> lastTwoChannels { audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 8 } };

    ASSERT_EQ(audioConnections.connect(everyChannel, 0), (std::expected<void, std::string> {}));
    ASSERT_EQ(audioConnections.connect(lastTwoChannels, 1), (std::expected<void, std::string> {}));

    enqueueBlock(audioConnections, *buffer);

    // Gets nothing from the next block
    audioConnections.disconnect(lastTwoChannels);
    enqueueBlock(audioConnections, *buffer);

    // Interleaved, a frame at a time
    EXPECT_EQ(drain(everyChannel), (std::vector { 1.0f, 3.0f, 5.0f, 2.0f, 4.0f, 6.0f, 1.0f, 3.0f, 5.0f, 2.0f, 4.0f, 6.0f }));
    EXPECT_EQ(drain(lastTwoChannels), (std::vector { 3.0f, 5.0f, 4.0f, 6.0f }));

    audioConnections.disconnect(everyChannel);
}

// The input side: the audio callback empties the rings their sources fill, and a ring that runs dry gives silence
TEST(AudioConnections, emptiesRings) {
    audio_connections::AudioConnections audioConnections { 1 };

    // The source filled its ring with 2 frames of 2 channels: 1,2 then 3,4
    constexpr std::array samples { 1.0f, 2.0f, 3.0f, 4.0f };
    const auto source { audio_buffer::makeAudioBuffer<float>(2, 2) };
    source->copyFromRawBuffer(samples.data(), 2, 2, false);

    ring_audio_buffer::RingAudioBuffer<float> ring { audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 8 } };
    ASSERT_TRUE(ring.enqueue(*source));
    ASSERT_EQ(audioConnections.connect(ring, 0), (std::expected<void, std::string> {}));

    // A block of 4 frames, holding something the ring must replace
    const auto block { audio_buffer::makeAudioBuffer<float>(2, 4) };
    std::ranges::fill(block->view(0).m_leftMono, 9.0f);
    std::ranges::fill(block->view(1).m_leftMono, 9.0f);

    // Connected at channel 0, which is where dequeue() writes
    audioConnections.forEach([&block] (ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer, const audio_device::ChannelCount_t) {
        std::ignore = ringAudioBuffer.dequeue(*block, block->bufferLength());
    });

    // The 2 frames the ring held, then silence
    std::array<float, 8> blockSamples {};
    block->writeToRawBuffer(blockSamples.data(), 2, 4, false);
    EXPECT_EQ(blockSamples, (std::array { 1.0f, 2.0f, 0.0f, 0.0f, 3.0f, 4.0f, 0.0f, 0.0f }));

    audioConnections.disconnect(ring);
}

namespace {

// Another thread runs forEach() block after block, as the audio callback does, while a new ring is connected and then
// disconnected with disconnectRing(), again and again. Counts the rings that got no whole blocks, or got some after their
// disconnect. Each ring is destroyed right after its disconnect: a write still going on would show, and AddressSanitizer
// would catch it
template <typename DisconnectRing>
auto countBadDisconnects(DisconnectRing disconnectRing) -> int {
    audio_connections::AudioConnections audioConnections { 1 };

    constexpr auto kBlockLength { audio_stream_params::BufferLength_t { 1024 } };
    const auto buffer { audio_buffer::makeAudioBuffer<float>(4, kBlockLength) };
    std::atomic_bool isAudioThreadRunning { true };

    // The yield leaves a gap between blocks, as a real callback does: without it, a single CPU could keep the disconnect
    // waiting for whole time slices
    std::thread audioThread { [&audioConnections, &buffer, &isAudioThreadRunning] {
        while (isAudioThreadRunning.load(std::memory_order_relaxed)) {
            enqueueBlock(audioConnections, *buffer);
            std::this_thread::yield();
        }
    } };

    auto badDisconnects { 0 };

    for (auto iteration { 0 }; iteration < 1000; ++iteration) {
        const auto ringAudioBuffer { ring_audio_buffer::makeRingAudioBuffer<float>(4, kBlockLength * 64).value() };

        if (not audioConnections.connect(*ringAudioBuffer, 0).has_value()) {
            ++badDisconnects;
            break;
        }

        const auto ringContent { audio_buffer::makeAudioBuffer<float>(0, 0) };
        auto frames { audio_stream_params::BufferLength_t { 0 } };

        // Disconnects once the audio thread is writing to the ring, or after a second if it never gets to
        const auto deadline { std::chrono::steady_clock::now() + std::chrono::seconds { 1 } };

        while (frames == 0 and std::chrono::steady_clock::now() < deadline) {
            std::ignore = ringAudioBuffer->dequeue(*ringContent);
            frames += ringContent->bufferLength();
        }

        disconnectRing(audioConnections, *ringAudioBuffer);

        std::ignore = ringAudioBuffer->dequeue(*ringContent);
        frames += ringContent->bufferLength();

        // Nothing may arrive once the disconnect has returned
        const auto settled { std::chrono::steady_clock::now() + std::chrono::microseconds { 100 } };

        while (std::chrono::steady_clock::now() < settled) {
            std::this_thread::yield();
        }

        std::ignore = ringAudioBuffer->dequeue(*ringContent);

        // Whole blocks only, and none after the disconnect
        if (frames == 0 or frames % kBlockLength != 0 or ringContent->bufferLength() != 0) {
            ++badDisconnects;
        }
    }

    isAudioThreadRunning.store(false, std::memory_order_relaxed);
    audioThread.join();

    return badDisconnects;
}

}

// disconnect() returns only once forEach() no longer touches the ring, so that its owner can destroy it right away
TEST(AudioConnections, disconnectWaitsForForEach) {
    const auto badDisconnects { countBadDisconnects([] (audio_connections::AudioConnections& audioConnections,
                                                        const ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer) {
        audioConnections.disconnect(ringAudioBuffer);
    }) };

    EXPECT_EQ(badDisconnects, 0);
}

// So does disconnectAll() for every ring, whatever the audio thread is doing
TEST(AudioConnections, disconnectAllWaitsForForEach) {
    const auto badDisconnects { countBadDisconnects([] (audio_connections::AudioConnections& audioConnections,
                                                        const ring_audio_buffer::RingAudioBuffer<float>&) {
        audioConnections.disconnectAll();
    }) };

    EXPECT_EQ(badDisconnects, 0);
}