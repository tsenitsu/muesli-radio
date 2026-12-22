module logger_manager;

import console_logger;
#ifdef NDEBUG
import file_logger;
import utils;
#endif

namespace ats = async_task_scheduler;

namespace managers {

auto LoggerManager::writeLog(const std::chrono::milliseconds triggerInterval, LoggerManager& loggerManager) -> ats::ResumableTask<void> {
    auto triggerTime { std::chrono::steady_clock::now() + triggerInterval };

    while (loggerManager.isLoggingEnabled()) {
        if (std::chrono::steady_clock::now() >= triggerTime) {
            loggerManager.flushLogs();
            triggerTime += triggerInterval;
        }

        co_await std::suspend_always {};
    }
}

// Works around a GCC 16 bug: it crashes on the constructor below unless this member's type is complete before it
static_assert(sizeof(logger::LoggingEvents) != 0);

LoggerManager::LoggerManager(ats::AsyncTaskScheduler &scheduler, const unsigned int threadId)
 :  TaskManager { scheduler, threadId },
    m_loggingEvents {},
    m_logger { nullptr },
    m_logEntriesMutex {},
    m_logEntries {},
    m_loggingEnabled { true } {
#ifndef NDEBUG
    m_logger = logger::makeConsoleLogger();
#else
    constexpr std::string_view applicationName { "muesli-radio" };
    constexpr std::uintmax_t logFileSize { 5'000'000 /* in bytes */ };
    constexpr std::chrono::milliseconds retentionPeriod { std::chrono::days { 7 } };
    constexpr std::size_t maxRotatedFiles { 10 /* 55 MB at most, with the current file */ };

    // The user's log folder: the one beside the executable may not be writable, and isn't where logs are looked for
    const auto logFilePath { utils::userLogDirectory(applicationName) / utils::pathFromUtf8(std::format("{}.log", applicationName)) };

    if (auto loggerResult { logger::makeFileLogger(logFilePath, logFileSize, retentionPeriod, maxRotatedFiles, m_loggingEvents) }; loggerResult.has_value()) {
        m_logger.swap(loggerResult.value());
    } else {
        // Logs that can't go to a file must not keep the application from running: they go to the console
        m_logger = logger::makeConsoleLogger();
        m_loggingEvents.raise(logger::LoggingEvent::ConsoleFallback);
        log(logger::LogLevel::Error, "Logger", std::format("Error creating file logger, logging to the console: {}", loggerResult.error()));
    }
#endif

    std::unique_ptr<ats::AsyncTask> writeTask { ats::makeResumableTask<void>(writeLog(std::chrono::milliseconds { 500 }, *this)) };
    enqueueTasks(std::move(writeTask));
}

LoggerManager::~LoggerManager() {
    m_loggingEnabled.store(false, std::memory_order_release);
    waitForAllTasks();
    flushLogs();
}

auto LoggerManager::log(const logger::LogLevel level, const std::string_view entity, const std::string_view message) -> void {
    constexpr auto minLogLevel {
#ifndef NDEBUG
        logger::LogLevel::Debug
#else
        logger::LogLevel::Info
#endif
    };

    if (static_cast<std::underlying_type_t<logger::LogLevel>>(level) < static_cast<std::underlying_type_t<logger::LogLevel>>(minLogLevel))
        return;

    // Made before taking the lock, which only guards the vector
    logger::LogEntry entry { level, entity, message };

    std::lock_guard lock { m_logEntriesMutex };
    m_logEntries.push_back(std::move(entry));
}

auto LoggerManager::flushLogs() -> void {
    std::vector<logger::LogEntry> logEntriesToFlush {};
    {
        std::lock_guard lock { m_logEntriesMutex };
        logEntriesToFlush.swap(m_logEntries);
    }

    if (logEntriesToFlush.empty())
        return;

    // Each thread logs in order, but threads interleave: the stable sort keeps the order of entries logged at the same time
    std::ranges::stable_sort(logEntriesToFlush, {}, &logger::LogEntry::m_timestamp);

    // A logger that throws must neither end the write task nor escape the destructor
    try {
        m_logger->log(logEntriesToFlush);
    } catch (const std::exception& e) {
        m_loggingEvents.raise(logger::LoggingEvent::WriteFailed);
        std::println(std::cerr, "Failed to log: {}", e.what());
    }
}

auto LoggerManager::readLoggingEvents() -> event_flags::Events {
    return m_loggingEvents.read();
}

auto LoggerManager::isLoggingEnabled() const -> bool {
    return m_loggingEnabled.load(std::memory_order_acquire);
}

auto makeLoggerManager(ats::AsyncTaskScheduler& scheduler, const unsigned int threadId) -> std::expected<std::unique_ptr<LoggerManager>, std::string> {
    try {
        return std::make_unique<LoggerManager>(scheduler, threadId);
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what() } };
    }
}

}
