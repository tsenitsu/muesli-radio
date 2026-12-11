export module file_logger;

import std;

import logger;

namespace logger {

export class FileLogger final : public Logger {
public:
    FileLogger(std::filesystem::path filePath,
               std::uintmax_t maxFileSize,
               std::chrono::milliseconds retentionPeriod,
               std::size_t maxRotatedFiles);

    auto log(std::span<const LogEntry> entries) -> void override;

private:
    [[nodiscard]] auto openFile() -> std::expected<void, std::string>;
    [[nodiscard]] auto prepareFile() -> std::expected<void, std::string>;
    [[nodiscard]] auto rotateFile() const -> std::expected<void, std::string>;
    auto deleteOldFiles() const -> void;
    auto reportFailure(const std::string& failure) -> void;

    std::filesystem::path m_filePath;
    std::uintmax_t m_maxFileSize;
    std::ofstream m_file;
    std::chrono::milliseconds m_retentionPeriod;
    std::size_t m_maxRotatedFiles;
    std::string m_lastFailure;
};

export [[nodiscard]] auto makeFileLogger(std::filesystem::path filePath, std::uintmax_t maxFileSize, std::chrono::milliseconds retentionPeriod, std::size_t maxRotatedFiles)-> std::expected<std::unique_ptr<Logger>, std::string>;

}