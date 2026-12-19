export module audio_slots;

import std;

namespace audio_engine::audio_slots {

// What the audio thread goes through on every block, e.g. the effects of a mixer channel or the rings the engine fills,
// which a control thread connects and disconnects meanwhile. One control thread at a time connects and disconnects, and only
// the audio thread calls forEach(). disconnect() waits until forEach() no longer uses the value, then destroys it: the audio
// thread frees nothing
export template <typename T> requires std::move_constructible<T>
class AudioSlots final {
public:
    // count slots, made here once: forEach() goes through them, so they never move or grow
    explicit AudioSlots(const std::size_t count)
      : m_slots { count } {}

    // From the next forEach() on, value is in the first free slot, whose number disconnect() takes. std::nullopt, leaving
    // value to the caller, when every slot is taken
    [[nodiscard]] auto connect(T&& value) -> std::optional<std::size_t> {
        for (std::size_t slot { 0 }; slot < m_slots.size(); ++slot) {
            // Relaxed: only this thread frees a slot or fills it, so the load is exact, and disconnect() acquired the old
            // value's last use when it freed the slot
            if (m_slots[slot].m_state.load(std::memory_order_relaxed) == State::Free) {
                m_slots[slot].m_value.emplace(std::move(value));
                // The value is set before forEach() sees the slot
                m_slots[slot].m_state.store(State::Connected, std::memory_order_release);
                return slot;
            }
        }

        return std::nullopt;
    }

    // Destroys the value in slot, a number connect() returned, once forEach() no longer uses it. Does nothing for a free
    // slot or one that doesn't exist
    auto disconnect(const std::size_t slot) -> void {
        if (slot >= m_slots.size()) {
            return;
        }

        auto expected { State::Connected };

        // Fails while forEach() uses the value, until it's done. Weak, as a spurious failure only means another try.
        // Relaxed on failure, which touches no data: reset() comes after a success, which acquires
        while (not m_slots[slot].m_state.compare_exchange_weak(expected, State::Free, std::memory_order_acquire, std::memory_order_relaxed)) {
            // Only this thread frees slots, so a free one stays free
            if (expected == State::Free) {
                return;
            }

            expected = State::Connected;
            std::this_thread::yield();
        }

        m_slots[slot].m_value.reset();
    }

    auto disconnectAll() -> void {
        for (std::size_t slot { 0 }; slot < m_slots.size(); ++slot) {
            disconnect(slot);
        }
    }

    // Audio thread: calls function with the value of each connected slot, in slot order. Meanwhile, that slot can't be
    // disconnected
    template <typename Function> requires std::invocable<Function&, const T&>
    auto forEach(Function&& function) -> void {
        for (auto& slot : m_slots) {
            auto expected { State::Connected };

            // Strong, as a spurious failure would skip the value for a whole block. Relaxed on failure, which only skips
            // the slot: a success acquires the value connect() published
            if (slot.m_state.compare_exchange_strong(expected, State::InUse, std::memory_order_acquire, std::memory_order_relaxed)) {
                function(std::as_const(*slot.m_value));

                // What function did is done before the slot can be disconnected
                slot.m_state.store(State::Connected, std::memory_order_release);
            }
        }
    }

private:
    // Free: nothing for forEach(). Connected: forEach() can use the value. InUse: forEach() uses it, and disconnect() waits
    enum class State : std::uint8_t { Free, Connected, InUse };

    static_assert(std::atomic<State>::is_always_lock_free);

    struct Slot {
        std::atomic<State> m_state { State::Free };
        // Set by connect() while the slot is free, used by forEach() while it's in use
        std::optional<T> m_value {};
    };

    // Sized by the constructor and never resized: a resize would free what forEach() goes through
    std::vector<Slot> m_slots;
};

}