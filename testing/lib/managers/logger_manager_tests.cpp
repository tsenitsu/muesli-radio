#include <gtest/gtest.h>

import std;
import async_task_scheduler;
import logger;
import logger_manager;

namespace ats = async_task_scheduler;

using namespace managers;

// Debug builds log to the console, which the test reads; release builds log to the user's log folder
#ifndef NDEBUG
TEST(LoggerManagerTest, writesEveryEntryInOrderByTheTimeItGoes) {
    constexpr int kThreads { 4 };
    constexpr int kEntriesPerThread { 50 };

    auto scheduler { ats::makeAsyncTaskScheduler(1).value() };
    auto loggerManager { makeLoggerManager(*scheduler, 0).value() };

    testing::internal::CaptureStdout();

    // std::thread rather than std::jthread: see event_flags_tests.cpp
    std::vector<std::thread> threads {};

    for (int thread { 0 }; thread < kThreads; ++thread) {
        threads.emplace_back([&loggerManager, thread] () {
            for (int entry { 0 }; entry < kEntriesPerThread; ++entry)
                loggerManager->log(logger::LogLevel::Info, "Test", std::format("thread {} entry {:03}", thread, entry));
        });
    }

    for (auto& thread : threads)
        thread.join();

    // What the write task hasn't written yet goes out with the manager
    loggerManager.reset();
    const auto output { testing::internal::GetCapturedStdout() };

    // Every entry, each thread's in the order it logged them
    for (int thread { 0 }; thread < kThreads; ++thread) {
        std::size_t position { 0 };

        for (int entry { 0 }; entry < kEntriesPerThread; ++entry) {
            const auto found { output.find(std::format("thread {} entry {:03}", thread, entry), position) };
            ASSERT_NE(found, std::string::npos) << std::format("thread {} entry {:03}", thread, entry);
            position = found;
        }
    }
}
#endif
