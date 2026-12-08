module audio_connections;

namespace audio_engine::audio_connections {

AudioConnections::AudioConnections(const std::size_t maxConnections)
  : m_connections(maxConnections) {}

auto AudioConnections::connect(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer, const audio_device::ChannelCount_t firstChannel)
                -> std::expected<void, std::string> {
    // Only this thread moves a slot out of Free or back to it, so a slot stays as read here until this thread changes it
    if (std::ranges::any_of(m_connections, [&ringAudioBuffer] (const auto& connection) {
            return connection.m_state.load(std::memory_order_relaxed) != State::Free and connection.m_ringAudioBuffer == &ringAudioBuffer; })) {
        return std::unexpected { std::string { "Ring already connected" } };
    }

    const auto freeConnection { std::ranges::find_if(m_connections, [] (const auto& connection) {
        return connection.m_state.load(std::memory_order_relaxed) == State::Free; }) };

    if (freeConnection == std::ranges::end(m_connections)) {
        return std::unexpected { std::string { "No free connection" } };
    }

    // forEach() can't take a free slot: the ring and its first channel are set before the slot is published
    freeConnection->m_ringAudioBuffer = &ringAudioBuffer;
    freeConnection->m_firstChannel = firstChannel;
    freeConnection->m_state.store(State::Connected, std::memory_order_release);

    return {};
}

auto AudioConnections::disconnect(const ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer) -> void {
    for (auto& connection : m_connections) {
        if (connection.m_state.load(std::memory_order_relaxed) != State::Free and connection.m_ringAudioBuffer == &ringAudioBuffer) {
            freeSlot(connection);
        }
    }
}

auto AudioConnections::disconnectAll() -> void {
    for (auto& connection : m_connections) {
        freeSlot(connection);
    }
}

auto AudioConnections::freeSlot(Connection& connection) -> void {
    auto expected { State::Connected };

    // Fails on a slot that forEach() holds, until it gives the slot back at the end of its pass. Weak, as a spurious failure
    // only means another try
    while (not connection.m_state.compare_exchange_weak(expected, State::Free, std::memory_order_acquire, std::memory_order_relaxed)) {
        // Only this thread frees slots, so a free one stays free
        if (expected == State::Free) {
            return;
        }

        expected = State::Connected;
        std::this_thread::yield();
    }
}

}
