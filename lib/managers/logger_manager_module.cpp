export module logger_manager;

import std;

import event_flags;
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

    // The logging events raised since the last call, e.g. entries that could not be written: see LoggingEvents::contains().
    // From any thread, without a task. For a single reader, since reading clears them
    [[nodiscard]] auto readLoggingEvents() -> event_flags::Events;

private:
    static auto writeLog(std::chrono::milliseconds triggerInterval, LoggerManager& loggerManager) -> ats::ResumableTask<void>;

    auto flushLogs() -> void;
    [[nodiscard]] auto isLoggingEnabled() const -> bool;

    // Declared before the logger, which raises its events here: so that it outlives the logger
    logger::LoggingEvents m_loggingEvents;
    std::unique_ptr<logger::Logger> m_logger;
    std::mutex m_logEntriesMutex;
    std::vector<logger::LogEntry> m_logEntries;
    std::atomic_bool m_loggingEnabled;
};

export [[nodiscard]] auto makeLoggerManager(ats::AsyncTaskScheduler& scheduler, unsigned int threadId) -> std::expected<std::unique_ptr<LoggerManager>, std::string>;

}