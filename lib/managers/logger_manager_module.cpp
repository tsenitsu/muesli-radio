export module logger_manager;

import std;

import logger;
import task_manager;
import async_task_scheduler;

namespace ats = async_task_scheduler;

namespace managers {

export class LoggerManager final: public ats::TaskManager {
public:
    LoggerManager(ats::AsyncTaskScheduler& scheduler, unsigned int threadId);
    ~LoggerManager() override;

    auto log(logger::LogLevel level, std::string_view entity, std::string_view message) -> void;

private:
    static auto writeLog(std::chrono::milliseconds triggerInterval, LoggerManager& loggerManager) -> ats::ResumableTask<void>;

    auto flushLogs() -> void;
    [[nodiscard]] auto isLoggingEnabled() const -> bool;

    std::unique_ptr<logger::Logger> m_logger;
    std::mutex m_logEntriesMutex;
    std::vector<logger::LogEntry> m_logEntries;
    std::atomic_bool m_loggingEnabled;
};

export [[nodiscard]] auto makeLoggerManager(ats::AsyncTaskScheduler& scheduler, unsigned int threadId) -> std::expected<std::unique_ptr<LoggerManager>, std::string>;

}