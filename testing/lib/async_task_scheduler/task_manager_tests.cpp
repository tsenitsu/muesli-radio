#include <gtest/gtest.h>

import std;
import async_task;
import async_task_scheduler;
import task_manager;

using namespace async_task_scheduler;

namespace {

class CallbackTask final : public AsyncTask {
public:
    explicit CallbackTask(std::function<void()> body) : m_body { std::move(body) } {}

    auto operator()() -> void override {
        m_body();
        m_done = true;
        signalCompletion();
    }

    [[nodiscard]] auto done() const -> bool override { return m_done; }

private:
    std::function<void()> m_body;
    std::atomic<bool> m_done { false };
};

auto makeTask(std::function<void()> body) -> std::unique_ptr<CallbackTask> {
    return std::make_unique<CallbackTask>(std::move(body));
}

struct TestableTaskManager : TaskManager {
    using TaskManager::TaskManager;
    using TaskManager::enqueue;
    using TaskManager::waitForAllTasks;
};

// The OS thread that runs the tasks of manager
auto threadOf(TestableTaskManager& manager) -> std::thread::id {
    std::thread::id id;
    auto task = makeTask([&id] { id = std::this_thread::get_id(); });
    const auto dependency = task->dependency();

    manager.enqueueTasks(std::move(task));
    dependency.wait();
    return id;
}

class TaskManagerTest : public testing::Test {
protected:
    static constexpr unsigned int threads = 4;
    static constexpr unsigned int managerThread = 2;

    TaskManagerTest()
     :  scheduler { makeAsyncTaskScheduler(threads).value() },
        manager { *scheduler, managerThread } {}

    // Tasks capture test locals by reference, so none may outlive the test body
    auto TearDown() -> void override { manager.waitForAllTasks(); }

    std::unique_ptr<AsyncTaskScheduler> scheduler;
    TestableTaskManager manager;
};

TEST_F(TaskManagerTest, EveryTaskRunsOnTheManagersThread) {
    const auto expected = threadOf(manager);

    std::vector<std::thread::id> ids(50);
    for (auto& id : ids)
        manager.enqueueTasks(makeTask([&id] { id = std::this_thread::get_id(); }));

    // Several tasks in one call too
    std::array<std::thread::id, 4> sameCallIds {};
    auto record = [&sameCallIds](const std::size_t i) {
        return makeTask([&sameCallIds, i] { sameCallIds[i] = std::this_thread::get_id(); });
    };
    manager.enqueueTasks(record(0), record(1), record(2), record(3));
    manager.waitForAllTasks();

    for (const auto& id : ids)
        EXPECT_EQ(id, expected);

    for (const auto& id : sameCallIds)
        EXPECT_EQ(id, expected);
}

TEST_F(TaskManagerTest, ManagersOnDifferentThreadsNeverShareOne) {
    TestableTaskManager other { *scheduler, managerThread + 1 };
    TestableTaskManager sameThread { *scheduler, managerThread };

    const auto managerId = threadOf(manager);
    EXPECT_NE(threadOf(other), managerId);
    EXPECT_EQ(threadOf(sameThread), managerId);
}

TEST_F(TaskManagerTest, TasksRunInTheOrderTheyWereEnqueued) {
    // Only the manager's thread touches order, one task at a time
    std::vector<int> order {};
    for (int i = 0; i < 100; ++i)
        manager.enqueueTasks(makeTask([&order, i] { order.push_back(i); }));
    manager.waitForAllTasks();

    ASSERT_EQ(order.size(), 100u);
    EXPECT_TRUE(std::ranges::is_sorted(order));
}

TEST_F(TaskManagerTest, EnqueueReturnsWhatTheCallReturns) {
    EXPECT_EQ(manager.enqueue([] { return 42; }).get(), 42);
    EXPECT_EQ(manager.enqueue([] { return std::this_thread::get_id(); }).get(), threadOf(manager));

    bool ran = false;
    manager.enqueue([&ran] { ran = true; }).get();
    EXPECT_TRUE(ran);
}

TEST_F(TaskManagerTest, EnqueuePassesOnWhatTheCallThrows) {
    bool fail = true;
    const auto result = manager.enqueue([fail] {
        if (fail)
            throw std::runtime_error { "failed" };

        return 0;
    });

    EXPECT_THROW(std::ignore = result.get(), std::runtime_error);
}

TEST_F(TaskManagerTest, EnqueuePassesOnWhatAVoidCallThrows) {
    bool fail = true;
    const auto result = manager.enqueue([fail] {
        if (fail)
            throw std::runtime_error { "failed" };
    });

    EXPECT_THROW(result.get(), std::runtime_error);
}

TEST_F(TaskManagerTest, ThreadOutOfRangeIsRejected) {
    const auto makeManagerOn = [this](const unsigned int threadId) {
        [[maybe_unused]] const TestableTaskManager outOfRange(*scheduler, threadId);
    };

    EXPECT_THROW(makeManagerOn(threads), std::out_of_range);
    EXPECT_THROW(makeManagerOn(std::numeric_limits<unsigned int>::max()), std::out_of_range);

    EXPECT_FALSE(makeTaskManager(*scheduler, threads).has_value());
    EXPECT_TRUE(makeTaskManager(*scheduler, threads - 1).has_value());
}

TEST_F(TaskManagerTest, WaitForAllTasksBlocksUntilTasksFinish) {
    std::atomic<bool> finished { false };
    manager.enqueueTasks(makeTask([&finished] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        finished = true;
    }));

    manager.waitForAllTasks();
    EXPECT_TRUE(finished);
}

TEST_F(TaskManagerTest, ConcurrentEnqueueFromManyThreadsRunsEveryTask) {
    constexpr int producers = 8;
    constexpr int perProducer = 200;
    std::atomic<int> counter { 0 };

    {
        std::vector<std::jthread> workers;
        for (int p = 0; p < producers; ++p) {
            workers.emplace_back([&] {
                for (int i = 0; i < perProducer; ++i)
                    manager.enqueueTasks(makeTask([&counter] { ++counter; }));
            });
        }
    } // jthreads join here

    manager.waitForAllTasks();
    EXPECT_EQ(counter, producers * perProducer);
}

}