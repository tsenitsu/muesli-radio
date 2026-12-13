#include <gtest/gtest.h>

import std;
import event_flags;

namespace {

enum class TestEvent { First, Second, Last = 63, Count };

using TestEvents = event_flags::EventFlags<TestEvent>;

}

TEST(EventFlagsTests, bit) {
    EXPECT_EQ(TestEvents::bit(TestEvent::First), 1u);
    EXPECT_EQ(TestEvents::bit(TestEvent::Second), 2u);
    EXPECT_EQ(TestEvents::bit(TestEvent::Last), event_flags::Events { 1 } << 63);
}

TEST(EventFlagsTests, raiseAndRead) {
    TestEvents events {};

    EXPECT_EQ(events.read(), 0u);

    events.raise(TestEvent::Second);
    events.raise(TestEvent::Second);
    events.raise(TestEvent::Last);

    // Each event once, however often it was raised
    const auto readEvents { events.read() };

    EXPECT_EQ(readEvents, TestEvents::bit(TestEvent::Second) | TestEvents::bit(TestEvent::Last));
    EXPECT_FALSE(TestEvents::contains(readEvents, TestEvent::First));
    EXPECT_TRUE(TestEvents::contains(readEvents, TestEvent::Second));
    EXPECT_TRUE(TestEvents::contains(readEvents, TestEvent::Last));

    // Reading them clears them
    EXPECT_EQ(events.read(), 0u);

    events.raise(TestEvent::First);
    EXPECT_EQ(events.read(), TestEvents::bit(TestEvent::First));
}

// Events raised by several threads while another one reads them are all read
TEST(EventFlagsTests, concurrentRaises) {
    constexpr auto kRaisers { 8 };

    TestEvents events {};
    std::atomic isStarted { false };
    event_flags::Events readEvents { 0 };

    // std::thread rather than std::jthread: in a file that both includes standard headers, as gtest does, and imports std,
    // Clang leaves a symbol of the stop token that std::jthread uses undefined at link time (llvm/llvm-project#172241)
    std::vector<std::thread> raisers {};

    for (auto raiser { 0 }; raiser < kRaisers; ++raiser) {
        raisers.emplace_back([&events, &isStarted, raiser] {
            while (not isStarted.load())
                std::this_thread::yield();

            for (auto i { 0 }; i < 1000; ++i)
                events.raise(static_cast<TestEvent>(raiser));
        });
    }

    isStarted = true;

    for (auto i { 0 }; i < 1000; ++i)
        readEvents |= events.read();

    for (auto& raiser : raisers)
        raiser.join();

    readEvents |= events.read();
    EXPECT_EQ(readEvents, (event_flags::Events { 1 } << kRaisers) - 1);
}
