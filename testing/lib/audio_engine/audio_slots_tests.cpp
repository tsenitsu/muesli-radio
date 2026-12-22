#include <gtest/gtest.h>

import std;
import audio_device;
import audio_stream_params;
import audio_buffer;
import ring_audio_buffer;
import audio_slots;

using namespace audio_engine;

namespace {

// As the engine keeps the rings it fills
struct Connection {
    ring_audio_buffer::RingAudioBuffer<float>& m_ringAudioBuffer;
    audio_device::ChannelCount_t m_firstChannel { 0 };
};

using Connections = audio_slots::AudioSlots<Connection>;

// What forEach() hands over, in order
auto values(audio_slots::AudioSlots<std::unique_ptr<int>>& slots) -> std::vector<int> {
    std::vector<int> values {};
    slots.forEach([&values] (const std::unique_ptr<int>& value) { values.push_back(*value); });
    return values;
}

// Everything the ring holds, interleaved
auto drain(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer) -> std::vector<float> {
    const auto buffer { audio_buffer::makeAudioBuffer<float>(0, 0) };
    EXPECT_TRUE(ringAudioBuffer.dequeue(*buffer));

    std::vector<float> samples(buffer->numberOfChannels() * buffer->bufferLength());
    buffer->writeToRawBuffer(samples.data(), buffer->numberOfChannels(), buffer->bufferLength(), true);
    return samples;
}

// As the engine does on every block: each ring gets its channels of buffer
auto enqueueBlock(Connections& connections, const audio_buffer::AudioBuffer<float>& buffer) -> void {
    connections.forEach([&buffer] (const Connection& connection) {
        std::ignore = connection.m_ringAudioBuffer.enqueue(buffer, connection.m_firstChannel);
    });
}

}

// A value goes into the first free slot, whose number disconnects it. forEach() hands the values over in slot order
TEST(AudioSlots, connectAndDisconnect) {
    audio_slots::AudioSlots<std::unique_ptr<int>> slots { 3 };
    EXPECT_TRUE(values(slots).empty());

    EXPECT_EQ(slots.connect(std::make_unique<int>(1)), std::optional<std::size_t> { 0 });
    EXPECT_EQ(slots.connect(std::make_unique<int>(2)), std::optional<std::size_t> { 1 });
    EXPECT_EQ(slots.connect(std::make_unique<int>(3)), std::optional<std::size_t> { 2 });
    EXPECT_EQ(values(slots), (std::vector { 1, 2, 3 }));

    // Every slot is taken: std::move() only offers the value, which stays with the caller
    auto fourth { std::make_unique<int>(4) };
    EXPECT_FALSE(slots.connect(std::move(fourth)).has_value());
    ASSERT_NE(fourth, nullptr);

    slots.disconnect(1);
    EXPECT_EQ(values(slots), (std::vector { 1, 3 }));

    // The slot just freed is the first free one
    EXPECT_EQ(slots.connect(std::move(fourth)), std::optional<std::size_t> { 1 });
    EXPECT_EQ(values(slots), (std::vector { 1, 4, 3 }));

    // Nothing to disconnect in a free slot, or in one that doesn't exist
    slots.disconnect(1);
    slots.disconnect(1);
    slots.disconnect(3);
    EXPECT_EQ(values(slots), (std::vector { 1, 3 }));

    slots.disconnectAll();
    EXPECT_TRUE(values(slots).empty());
}

// disconnect() returns only once forEach() is done with the value, and destroys it
TEST(AudioSlots, disconnectWaitsForForEach) {
    audio_slots::AudioSlots<std::shared_ptr<int>> slots { 1 };
    auto value { std::make_shared<int>(0) };
    const std::weak_ptr<int> watcher { value };
    ASSERT_EQ(slots.connect(std::move(value)), std::optional<std::size_t> { 0 });

    std::atomic_bool isUsing { false };
    std::atomic_bool mayFinish { false };

    // Holds the slot until it's told to give it back, as a long block would
    std::thread audioThread { [&slots, &isUsing, &mayFinish] {
        slots.forEach([&isUsing, &mayFinish] (const std::shared_ptr<int>& used) {
            isUsing.store(true);

            while (not mayFinish.load()) {
                std::this_thread::yield();
            }

            // A last write, which the value's destruction comes after
            *used = 1;
        });
    } };

    while (not isUsing.load()) {
        std::this_thread::yield();
    }

    std::atomic_bool isDisconnected { false };

    std::thread controlThread { [&slots, &isDisconnected] {
        slots.disconnect(0);
        isDisconnected.store(true);
    } };

    // Still in use: disconnect() waits
    std::this_thread::sleep_for(std::chrono::milliseconds { 50 });
    EXPECT_FALSE(isDisconnected.load());
    EXPECT_FALSE(watcher.expired());

    mayFinish.store(true);
    audioThread.join();
    controlThread.join();

    EXPECT_TRUE(watcher.expired());
}

// The engine's output side: every ring connected gets whole blocks of its own channels, until it's disconnected
TEST(AudioSlots, fillsRings) {
    Connections connections { 2 };

    // 3 channels of 2 frames: 1,2 then 3,4 then 5,6
    constexpr std::array samples { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f };
    const auto buffer { audio_buffer::makeAudioBuffer<float>(3, 2) };
    buffer->copyFromRawBuffer(samples.data(), 3, 2, false);

    ring_audio_buffer::RingAudioBuffer<float> everyChannel { audio_device::ChannelCount_t { 3 }, audio_stream_params::BufferLength_t { 8 } };
    ring_audio_buffer::RingAudioBuffer<float> lastTwoChannels { audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 8 } };

    ASSERT_EQ(connections.connect(Connection { everyChannel, 0 }), std::optional<std::size_t> { 0 });
    ASSERT_EQ(connections.connect(Connection { lastTwoChannels, 1 }), std::optional<std::size_t> { 1 });

    enqueueBlock(connections, *buffer);

    // lastTwoChannels gets nothing from the next block
    connections.disconnect(1);
    enqueueBlock(connections, *buffer);

    // Interleaved, a frame at a time
    EXPECT_EQ(drain(everyChannel), (std::vector { 1.0f, 3.0f, 5.0f, 2.0f, 4.0f, 6.0f, 1.0f, 3.0f, 5.0f, 2.0f, 4.0f, 6.0f }));
    EXPECT_EQ(drain(lastTwoChannels), (std::vector { 3.0f, 5.0f, 4.0f, 6.0f }));

    connections.disconnect(0);
}

// An input side: the audio callback empties the rings their sources fill, and a ring that runs dry gives silence
TEST(AudioSlots, emptiesRings) {
    Connections connections { 1 };

    // The source filled its ring with 2 frames of 2 channels: 1,2 then 3,4
    constexpr std::array samples { 1.0f, 2.0f, 3.0f, 4.0f };
    const auto source { audio_buffer::makeAudioBuffer<float>(2, 2) };
    source->copyFromRawBuffer(samples.data(), 2, 2, false);

    ring_audio_buffer::RingAudioBuffer<float> ring { audio_device::ChannelCount_t { 2 }, audio_stream_params::BufferLength_t { 8 } };
    ASSERT_TRUE(ring.enqueue(*source));
    ASSERT_EQ(connections.connect(Connection { ring, 0 }), std::optional<std::size_t> { 0 });

    // A block of 4 frames, holding something the ring must replace
    const auto block { audio_buffer::makeAudioBuffer<float>(2, 4) };
    std::ranges::fill(block->view(0).m_leftMono, 9.0f);
    std::ranges::fill(block->view(1).m_leftMono, 9.0f);

    // Connected at channel 0, which is where dequeue() writes
    connections.forEach([&block] (const Connection& connection) {
        std::ignore = connection.m_ringAudioBuffer.dequeue(*block, block->bufferLength());
    });

    // The 2 frames the ring held, then silence
    std::array<float, 8> blockSamples {};
    block->writeToRawBuffer(blockSamples.data(), 2, 4, false);
    EXPECT_EQ(blockSamples, (std::array { 1.0f, 2.0f, 0.0f, 0.0f, 3.0f, 4.0f, 0.0f, 0.0f }));

    connections.disconnect(0);
}

namespace {

// Not in the template below, where GCC 16 reports this comparison as a zero used as a null pointer
auto isBefore(const std::chrono::steady_clock::time_point deadline) -> bool {
    return std::chrono::steady_clock::now() < deadline;
}

// Another thread runs forEach() block after block, as the audio callback does, while a new ring is connected and then
// disconnected with disconnectRing(), again and again. Counts the rings that got no whole blocks, or got some once
// disconnected. Each ring is destroyed right after: a write still going on would show, and AddressSanitizer would catch it
template <typename DisconnectRing>
auto countBadDisconnects(DisconnectRing disconnectRing) -> int {
    Connections connections { 1 };

    constexpr auto kBlockLength { audio_stream_params::BufferLength_t { 1024 } };
    const auto buffer { audio_buffer::makeAudioBuffer<float>(4, kBlockLength) };
    std::atomic_bool isAudioThreadRunning { true };

    // The yield leaves a gap between blocks, as a real callback does: without it, a single CPU could keep the disconnection
    // waiting for whole time slices
    std::thread audioThread { [&connections, &buffer, &isAudioThreadRunning] {
        while (isAudioThreadRunning.load(std::memory_order_relaxed)) {
            enqueueBlock(connections, *buffer);
            std::this_thread::yield();
        }
    } };

    auto badDisconnects { 0 };

    for (auto iteration { 0 }; iteration < 1000; ++iteration) {
        const auto ringAudioBuffer { ring_audio_buffer::makeRingAudioBuffer<float>(4, kBlockLength * 64).value() };
        const auto slot { connections.connect(Connection { *ringAudioBuffer, 0 }) };

        if (not slot.has_value()) {
            ++badDisconnects;
            break;
        }

        const auto ringContent { audio_buffer::makeAudioBuffer<float>(0, 0) };
        auto frames { audio_stream_params::BufferLength_t { 0 } };

        // Disconnects the ring once the audio thread is writing to it, or after a second if it never gets to
        const auto deadline { std::chrono::steady_clock::now() + std::chrono::seconds { 1 } };

        while (frames == 0 and isBefore(deadline)) {
            std::ignore = ringAudioBuffer->dequeue(*ringContent);
            frames += ringContent->bufferLength();
        }

        disconnectRing(connections, slot.value());

        std::ignore = ringAudioBuffer->dequeue(*ringContent);
        frames += ringContent->bufferLength();

        // Nothing may arrive once the disconnection has returned
        const auto settled { std::chrono::steady_clock::now() + std::chrono::microseconds { 100 } };

        while (isBefore(settled)) {
            std::this_thread::yield();
        }

        std::ignore = ringAudioBuffer->dequeue(*ringContent);

        // Whole blocks only, and none once disconnected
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
TEST(AudioSlots, disconnectedRingGetsNoMoreBlocks) {
    const auto badDisconnects { countBadDisconnects([] (Connections& connections, const std::size_t slot) {
        connections.disconnect(slot);
    }) };

    EXPECT_EQ(badDisconnects, 0);
}

// So does disconnectAll() for every ring, whatever the audio thread is doing
TEST(AudioSlots, disconnectAllWaitsForForEach) {
    const auto badDisconnects { countBadDisconnects([] (Connections& connections, std::size_t) {
        connections.disconnectAll();
    }) };

    EXPECT_EQ(badDisconnects, 0);
}