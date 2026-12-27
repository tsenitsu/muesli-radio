export module task_executor;

import std;

import async_task;

namespace async_task_scheduler {

export class TaskExecutor final {
public:
    TaskExecutor();

    auto enqueueTask(std::unique_ptr<AsyncTask> task) -> void;

private:
    auto executeTasks(const std::stop_token& stopHandle) -> void;

    // Enqueued, and not taken by the executor thread yet: guarded by m_taskAccess
    std::vector<std::unique_ptr<AsyncTask>> m_tasks;
    // Taken by the executor thread, which runs them every round until they are done: only that thread touches them
    std::vector<std::unique_ptr<AsyncTask>> m_pendingTasks;
    std::mutex m_taskAccess;
    std::condition_variable_any m_taskAvailable;
    // Last, so that it is destroyed first: that stops and joins the thread, which uses the members above
    std::jthread m_taskExecutor;
};

export auto makeTaskExecutor() -> std::unique_ptr<TaskExecutor>;

}