module file_logger;

import utils;

namespace logger {

FileLogger::FileLogger(std::filesystem::path filePath, const std::uintmax_t maxFileSize, const std::chrono::milliseconds retentionPeriod, const std::size_t maxRotatedFiles,
                       LoggingEvents& loggingEvents)
 :  m_filePath { std::move(filePath) },
    m_maxFileSize { maxFileSize },
    m_file {},
    m_retentionPeriod { retentionPeriod },
    m_maxRotatedFiles { maxRotatedFiles },
    m_lastFailure {},
    m_loggingEvents { loggingEvents } {

    if (not m_filePath.has_filename()) {
        throw std::invalid_argument("Log file path must name a file");
    }

    if (m_maxFileSize == 0) {
        throw std::invalid_argument("Log file size must be greater than 0");
    }

    if (m_retentionPeriod <= std::chrono::milliseconds::zero()) {
        throw std::invalid_argument("Log file retention period must be greater than 0");
    }

    if (m_maxRotatedFiles == 0) {
        throw std::invalid_argument("Number of rotated log files must be greater than 0");
    }

    if (const auto opened { openFile() }; not opened.has_value()) {
        throw std::runtime_error(opened.error());
    }

    deleteOldFiles();
}

auto FileLogger::log(const std::span<const LogEntry> entries) -> void {
    if (entries.empty())
        return;

    try {
        if (const auto prepared { prepareFile() }; not prepared.has_value()) {
            reportFailure(prepared.error(), LoggingEvent::WriteFailed);
            return;
        }

        for (const auto& entry : entries) {
            m_file << toString(entry) << '\n';
        }

        m_file.flush();

        if (not m_file) {
            reportFailure(std::format("Failed to write to log file {}", utils::pathToUtf8(m_filePath)), LoggingEvent::WriteFailed);
            // Opened again on the next call
            m_file.close();
        }
    } catch (const std::exception& e) {
        reportFailure(std::format("Failed to log to {}: {}", utils::pathToUtf8(m_filePath), e.what()), LoggingEvent::WriteFailed);
    }
}

auto FileLogger::openFile() -> std::expected<void, std::string> {
    if (m_filePath.has_parent_path()) {
        std::error_code ec {};
        std::filesystem::create_directories(m_filePath.parent_path(), ec);

        if (ec) {
            return std::unexpected { std::format("Failed to create directory {}: {}", utils::pathToUtf8(m_filePath.parent_path()), ec.message()) };
        }
    }

    m_file.close();
    m_file.clear();
    m_file.open(m_filePath, std::ios::app);

    if (not m_file.is_open()) {
        return std::unexpected { std::format("Failed to open file {}", utils::pathToUtf8(m_filePath)) };
    }

    return {};
}

auto FileLogger::prepareFile() -> std::expected<void, std::string> {
    std::error_code ec {};
    const auto size { std::filesystem::file_size(m_filePath, ec) };

    // Closed after a failure, or deleted while open: entries would go nowhere, so a new file starts
    if (not m_file.is_open() or ec) {
        return openFile();
    }

    if (size <= m_maxFileSize) {
        return {};
    }

    m_file.close();

    // The entries go to the full file rather than nowhere: the rotation is tried again on the next call
    if (const auto rotated { rotateFile() }; not rotated.has_value()) {
        reportFailure(rotated.error(), LoggingEvent::RotationFailed);
    } else {
        deleteOldFiles();
    }

    return openFile();
}

auto FileLogger::rotateFile() const -> std::expected<void, std::string> {
    // muesli-radio.log becomes muesli-radio_2026-12-08T18-39-04Z.log: the UTC time as ISO 8601 writes it, with dashes for
    // the colons file names can't hold, so the names sort like the times. deleteOldFiles() only looks at names made here
    auto rotatedName { m_filePath.stem() };
    rotatedName += utils::pathFromUtf8(std::format("_{:%Y-%m-%dT%H-%M-%SZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())));
    rotatedName += m_filePath.extension();
    const auto rotatedPath { m_filePath.parent_path() / rotatedName };

    std::error_code ec {};
    std::filesystem::rename(m_filePath, rotatedPath, ec);

    if (ec) {
        return std::unexpected { std::format("Failed to rotate file {}: {}", utils::pathToUtf8(m_filePath), ec.message()) };
    }

    return {};
}

auto FileLogger::deleteOldFiles() const -> void {
    // The names rotateFile() gives: the stem and an underscore, then the time, with the same extension. Compared as native
    // strings: on Windows, a file name that doesn't fit the narrow encoding would throw
    auto prefix { m_filePath.stem().native() };
    prefix += '_';
    const auto extension { m_filePath.extension() };
    const auto logDirectory { m_filePath.has_parent_path() ? m_filePath.parent_path() : std::filesystem::path { "." } };

    struct RotatedFile {
        std::filesystem::file_time_type lastWriteTime;
        std::filesystem::path path;
    };

    std::vector<RotatedFile> rotatedFiles {};
    std::error_code ec {};

    // Walked with error codes throughout: the increment of a range-for would throw
    for (std::filesystem::directory_iterator entry { logDirectory, ec }, end {}; not ec and entry != end; entry.increment(ec)) {
        const auto& path { entry->path() };

        if (path.extension() != extension or not path.stem().native().starts_with(prefix))
            continue;

        std::error_code entryEc {};

        if (not entry->is_regular_file(entryEc) or entryEc)
            continue;

        if (const auto lastWriteTime { entry->last_write_time(entryEc) }; not entryEc)
            rotatedFiles.push_back({ lastWriteTime, path });
    }

    // The newest first: past the newest m_maxRotatedFiles, a file goes whatever its age. Removed after the walk, which
    // removing could disturb. A file that stays is tried again on the next rotation
    std::ranges::sort(rotatedFiles, std::ranges::greater {}, &RotatedFile::lastWriteTime);
    const auto now { std::filesystem::file_time_type::clock::now() };

    for (std::size_t position {}; position < rotatedFiles.size(); ++position) {
        const auto& [lastWriteTime, path] { rotatedFiles[position] };

        if (position >= m_maxRotatedFiles or now - lastWriteTime > m_retentionPeriod) {
            std::error_code removeEc {};
            std::filesystem::remove(path, removeEc);
        }
    }
}

auto FileLogger::reportFailure(const std::string& failure, const LoggingEvent event) -> void {
    // Raised every time, unlike the message: a reader learns that the failure lasts
    m_loggingEvents.raise(event);

    if (failure == m_lastFailure)
        return;

    m_lastFailure = failure;
    std::println(std::cerr, "{}", failure);
}

auto makeFileLogger(std::filesystem::path filePath, std::uintmax_t maxFileSize, std::chrono::milliseconds retentionPeriod, std::size_t maxRotatedFiles,
                    LoggingEvents& loggingEvents) -> std::expected<std::unique_ptr<Logger>, std::string> {
    try {
        return std::make_unique<FileLogger>(std::move(filePath), maxFileSize, retentionPeriod, maxRotatedFiles, loggingEvents);
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what() } };
    }
}

}