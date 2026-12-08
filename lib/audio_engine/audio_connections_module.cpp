export module audio_connections;

import std;

import audio_device;
import ring_audio_buffer;

namespace audio_engine::audio_connections {

// Rings connected to channels of the engine's buffer: the audio callback fills them on the output side, and empties them
// on the input side. forEach() runs on the audio thread, the rest on one control thread at a time
export class AudioConnections final {
public:
    // Room for maxConnections rings at once, made here once: the audio thread goes through the connections, so they never
    // move or grow
    explicit AudioConnections(std::size_t maxConnections);

    // From the next forEach() on, ringAudioBuffer is handed over with firstChannel: it stands for channels
    // [firstChannel, firstChannel + ringAudioBuffer.numberOfChannels()) of the engine's buffer. The caller keeps the ring
    // alive until disconnect() returns. Fails when the ring is already connected, or when every connection is taken
    [[nodiscard]] auto connect(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer,
                               audio_device::ChannelCount_t firstChannel) -> std::expected<void, std::string>;

    // Returns once forEach() no longer touches ringAudioBuffer. Does nothing for a ring that isn't connected
    auto disconnect(const ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer) -> void;

    // Returns once forEach() no longer touches any ring, as disconnect() does for one
    auto disconnectAll() -> void;

    // For the audio callback: calls function(ringAudioBuffer, firstChannel) for every connected ring. What function does
    // makes the side: it enqueues the block to the ring on the output side, and dequeues from it on the input side
    template <typename Function>
        requires std::invocable<Function&, ring_audio_buffer::RingAudioBuffer<float>&, audio_device::ChannelCount_t>
    auto forEach(Function&& function) -> void {
        for (auto& connection : m_connections) {
            // Takes the slot, unless it's free: while it's held, it can't be freed. Strong, as a spurious failure would skip
            // the ring for a whole block
            auto expected { State::Connected };

            if (connection.m_state.compare_exchange_strong(expected, State::InUse, std::memory_order_acquire, std::memory_order_relaxed)) {
                function(*connection.m_ringAudioBuffer, connection.m_firstChannel);

                // Gives it back: what function did to the ring is done before the slot can be freed
                connection.m_state.store(State::Connected, std::memory_order_release);
            }
        }
    }

private:
    // Free: no ring. Connected: forEach() can take the slot. InUse: forEach() holds it, and freeing the slot waits for it.
    // Only the control thread moves a slot out of Free or back to it
    enum class State : std::uint8_t { Free, Connected, InUse };

    static_assert(std::atomic<State>::is_always_lock_free);

    struct Connection {
        std::atomic<State> m_state { State::Free };
        // Written by the control thread only while the slot is free, read by forEach() only while it holds the slot
        ring_audio_buffer::RingAudioBuffer<float>* m_ringAudioBuffer { nullptr };
        audio_device::ChannelCount_t m_firstChannel { 0 };
    };

    // Frees the slot once forEach() isn't holding it: from then on, nothing touches its ring. Does nothing to a free slot
    auto freeSlot(Connection& connection) -> void;

    // Sized by the constructor and never resized: a resize would free what forEach() goes through
    std::vector<Connection> m_connections;
};

}