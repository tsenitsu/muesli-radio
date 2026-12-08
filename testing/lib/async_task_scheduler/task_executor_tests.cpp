#include <gtest/gtest.h>

import std;

import async_task;
import atomic_task;
import task_executor;
import dependency;

using namespace async_task_scheduler;

constexpr unsigned int numberOfTasks { 10 };

namespace {

// Not done until finish turns true, like a resumable task: the executor runs it every round. Counts the rounds
class PollingTask final : public AsyncTask {
public:
    PollingTask(std::atomic<int>& rounds, const std::atomic<bool>& finish) : m_rounds { rounds }, m_finish { finish } {}

    auto operator()() -> void override {
        ++m_rounds;

        if (m_finish and not m_done) {
            m_done = true;
            signalCompletion();
        }
    }

    [[nodiscard]] auto done() const -> bool override { return m_done; }

private:
    std::atomic<int>& m_rounds;
    const std::atomic<bool>& m_finish;
    std::atomic<bool> m_done { false };
};

}

TEST(TaskExecutor, executeTasks) {
    std::array<bool, numberOfTasks> tasksCompletion {};
    tasksCompletion.fill(false);

    auto executor { makeTaskExecutor() };

    std::vector<std::unique_ptr<AsyncTask>> tasks {};
    std::vector<Dependency> dependencies {};

    std::array<std::jthread, numberOfTasks> threads {};

    for (unsigned int i { 0 }; i < numberOfTasks; ++i) {
        auto task { makeAtomicTask([&tasksCompletion, i] () { tasksCompletion[i] = true; }) };
        dependencies.emplace_back(task->dependency());
        tasks.emplace_back(std::move(task));
    }

    for (unsigned int i { 0 }; i < numberOfTasks; ++i) {
        threads[i] = std::jthread { [&executor, task = std::move(tasks[i])] () mutable {  executor->enqueueTask(std::move(task)); } };
    }

    for (auto& thread: threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }

    for (auto& dependency: dependencies) {
        dependency.wait();
    }

    for (auto taskCompletion: tasksCompletion) {
        ASSERT_EQ(taskCompletion, true);
    }
}

// A task that is not done keeps the executor polling every 50 ms: a new task must not wait for the next poll
TEST(TaskExecutor, newTaskRunsWithoutWaitingForThePoll) {
    std::atomic<int> rounds { 0 };
    std::atomic<bool> finish { false };
    auto executor { makeTaskExecutor() };

    auto pollingTask { std::make_unique<PollingTask>(rounds, finish) };
    const auto pollingTaskDone { pollingTask->dependency() };
    executor->enqueueTask(std::move(pollingTask));

    const auto start { std::chrono::steady_clock::now() };

    for (unsigned int i { 0 }; i < 20; ++i) {
        auto task { makeAtomicTask([] () {}) };
        const auto taskDone { task->dependency() };
        executor->enqueueTask(std::move(task));
        taskDone.wait();
    }

    // Waiting for every poll would take a second
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(500));

    finish = true;
    pollingTaskDone.wait();
}

// With no new task, a task that is not done still runs every 50 ms, without the executor spinning
TEST(TaskExecutor, unfinishedTaskRunsEveryPoll) {
    std::atomic<int> rounds { 0 };
    std::atomic<bool> finish { false };
    auto executor { makeTaskExecutor() };

    auto pollingTask { std::make_unique<PollingTask>(rounds, finish) };
    const auto pollingTaskDone { pollingTask->dependency() };
    executor->enqueueTask(std::move(pollingTask));

    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    // About ten rounds
    EXPECT_GE(rounds.load(), 3);
    EXPECT_LE(rounds.load(), 30);

    finish = true;
    pollingTaskDone.wait();
}