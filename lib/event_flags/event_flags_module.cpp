export module event_flags;

import std;

namespace event_flags {

// A set of events, one bit each, as EventFlags::read() returns them
export using Events = std::uint64_t;

// The events that happened since they were last read, for threads that must not lock: one bit per enumerator of Event,
// whose last enumerator is Count. Raising an event is one atomic instruction, so the audio thread can do it.
// Reading clears them, so each event goes to the first read() after it: a single reader gets them all. An event raised
// more than once between two reads is read once, and the order of events is lost, so they tell what happened, not the
// state things are in
export template <typename Event>
    requires std::is_enum_v<Event>
             and (std::to_underlying(Event::Count) <= std::numeric_limits<Events>::digits)
             // Otherwise std::atomic would use a lock
             and std::atomic<Events>::is_always_lock_free
class EventFlags final {
public:
    // From any thread, the audio thread included: no lock, no allocation
    auto raise(const Event event) noexcept -> void {
        m_events.fetch_or(bit(event), std::memory_order_release);
    }

    // The events raised since the last call. Read and cleared in one operation, so that no event raised meanwhile is lost
    [[nodiscard]] auto read() noexcept -> Events {
        return m_events.exchange(0, std::memory_order_acquire);
    }

    [[nodiscard]] static constexpr auto bit(const Event event) noexcept -> Events {
        return Events { 1 } << std::to_underlying(event);
    }

    // Whether events, as read() returns them, hold event
    [[nodiscard]] static constexpr auto contains(const Events events, const Event event) noexcept -> bool {
        return (events & bit(event)) != 0;
    }

private:
    std::atomic<Events> m_events { 0 };
};

}
