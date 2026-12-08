export module task_manager;

import std;

import async_task;
import async_task_scheduler;

namespace async_task_scheduler {

// Every task of a manager runs on the same scheduler thread, one after the other: what only its tasks touch needs no lock
export class TaskManager {
public:
    // On the manager's thread
    template <typename... Task> requires (std::is_convertible_v<Task, std::unique_ptr<AsyncTask>> && ...) and (sizeof...(Task) > 0)
    auto enqueueTasks(Task&&... tasks) -> void {
        std::vector<Dependency> taskDependencies {};
        taskDependencies.reserve(sizeof...(Task));
        (taskDependencies.emplace_back(tasks->dependency()), ...); // First capture dependencies

        (m_scheduler.enqueueTask(std::forward<Task>(tasks), m_threadId), ...); // Then move the tasks

        {
            std::lock_guard lock { m_pendingTasksMutex };
            m_pendingTasks.insert(std::ranges::end(m_pendingTasks), std::make_move_iterator(std::ranges::begin(taskDependencies)), std::make_move_iterator(std::ranges::end(taskDependencies)));
            std::erase_if(m_pendingTasks, [](const auto& dependency) { return dependency.waitFor(std::chrono::milliseconds(0)); });
        }
    }

    // Throws std::out_of_range when the scheduler has no thread threadId: it would drop every task
    TaskManager(AsyncTaskScheduler& scheduler, const unsigned int threadId)
     :  m_scheduler { scheduler },
        m_threadId { threadId },
        m_pendingTasksMutex {},
        m_pendingTasks {} {
        if (threadId >= scheduler.concurrencyLevel())
            throw std::out_of_range { std::format("The scheduler has no thread {}: it runs {}", threadId, scheduler.concurrencyLevel()) };
    }


    virtual ~TaskManager() = default;

protected:
    // Runs callable as a task on the manager's thread: its result is ready once it ran
    template <typename Callable> requires std::invocable<Callable>
    [[nodiscard]] auto enqueue(Callable&& callable) -> Result<std::invoke_result_t<Callable>> {
        auto task { makeAtomicTask(std::forward<Callable>(callable)) };
        auto result { task->result() };
        enqueueTasks(std::move(task));

        return result;
    }

    auto waitForAllTasks() -> void {
        std::vector<Dependency> tasksToWait {};
        {
            std::lock_guard lock { m_pendingTasksMutex };
            tasksToWait.swap(m_pendingTasks);
        }

        for (const auto& dependency : tasksToWait)
            dependency.wait();
    }

private:
    AsyncTaskScheduler& m_scheduler;
    unsigned int m_threadId;
    std::mutex m_pendingTasksMutex;
    std::vector<Dependency> m_pendingTasks;
};

export [[nodiscard]] auto makeTaskManager(AsyncTaskScheduler& scheduler, const unsigned int threadId) -> std::expected<std::unique_ptr<TaskManager>, std::string> {
    try {
        return std::make_unique<TaskManager>(scheduler, threadId);
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what() } };
    }
}

}