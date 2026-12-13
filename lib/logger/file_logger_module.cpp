export module file_logger;

import std;

import logger;

namespace logger {

export class FileLogger final : public Logger {
public:
    // Raises in loggingEvents what goes wrong while it logs: loggingEvents must outlive it
    FileLogger(std::filesystem::path filePath,
               std::uintmax_t maxFileSize,
               std::chrono::milliseconds retentionPeriod,
               std::size_t maxRotatedFiles,
               LoggingEvents& loggingEvents);

    auto log(std::span<const LogEntry> entries) -> void override;

private:
    [[nodiscard]] auto openFile() -> std::expected<void, std::string>;
    [[nodiscard]] auto prepareFile() -> std::expected<void, std::string>;
    [[nodiscard]] auto rotateFile() const -> std::expected<void, std::string>;
    auto deleteOldFiles() const -> void;
    auto reportFailure(const std::string& failure, LoggingEvent event) -> void;

    std::filesystem::path m_filePath;
    std::uintmax_t m_maxFileSize;
    std::ofstream m_file;
    std::chrono::milliseconds m_retentionPeriod;
    std::size_t m_maxRotatedFiles;
    std::string m_lastFailure;
    LoggingEvents& m_loggingEvents;
};

export [[nodiscard]] auto makeFileLogger(std::filesystem::path filePath, std::uintmax_t maxFileSize, std::chrono::milliseconds retentionPeriod, std::size_t maxRotatedFiles,
    LoggingEvents& loggingEvents) -> std::expected<std::unique_ptr<Logger>, std::string>;

}