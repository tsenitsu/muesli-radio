#include <gtest/gtest.h>

import std;
import logger;
import file_logger;
import utils;

using namespace logger;

namespace {

class TemporaryDirectory final {
public:
    TemporaryDirectory()
     :  m_path { std::filesystem::temp_directory_path() / std::format("logger-tests-{}-{}",
                    testing::UnitTest::GetInstance()->current_test_info()->test_suite_name(),
                    testing::UnitTest::GetInstance()->current_test_info()->name()) } {
        std::filesystem::remove_all(m_path);
        std::filesystem::create_directories(m_path);
    }

    ~TemporaryDirectory() {
        std::error_code ec {};
        std::filesystem::remove_all(m_path, ec);
    }

    TemporaryDirectory(const TemporaryDirectory&) = delete;
    auto operator=(const TemporaryDirectory&) -> TemporaryDirectory& = delete;

    [[nodiscard]] auto path() const -> const std::filesystem::path& { return m_path; }

private:
    std::filesystem::path m_path;
};

auto readLines(const std::filesystem::path& file) -> std::vector<std::string> {
    std::vector<std::string> lines {};
    std::ifstream stream { file };

    for (std::string line {}; std::getline(stream, line);)
        lines.push_back(line);

    return lines;
}

// For the loggers of tests that don't look at their events
LoggingEvents ignoredEvents {};

auto makeLogger(const std::filesystem::path& file, const std::uintmax_t maxFileSize = 1'000'000, const std::size_t maxRotatedFiles = 10,
    LoggingEvents& loggingEvents = ignoredEvents) -> std::unique_ptr<Logger> {
    return makeFileLogger(file, maxFileSize, std::chrono::hours { 24 }, maxRotatedFiles, loggingEvents).value();
}

// A file last written age ago, as a logger could have left it
auto makeAgedFile(const std::filesystem::path& directory, const std::string_view name, const std::chrono::hours age) -> std::filesystem::path {
    const auto path { directory / name };
    std::ofstream { path } << "old\n";
    std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now() - age);
    return path;
}

auto logMessage(Logger& logger, const LogLevel level, const std::string_view message) -> void {
    const std::array entries { LogEntry { level, "Test", message } };
    logger.log(entries);
}

#ifdef __linux__
// Sets an environment variable, or unsets it for std::nullopt, until the end of the test
class EnvironmentVariable final {
public:
    EnvironmentVariable(std::string name, const std::optional<std::string>& value)
     :  m_name { std::move(name) },
        m_previousValue { ::getenv(m_name.c_str()) != nullptr ? std::optional<std::string> { ::getenv(m_name.c_str()) } : std::nullopt } {
        set(value);
    }

    ~EnvironmentVariable() { set(m_previousValue); }

    EnvironmentVariable(const EnvironmentVariable&) = delete;
    auto operator=(const EnvironmentVariable&) -> EnvironmentVariable& = delete;

private:
    auto set(const std::optional<std::string>& value) const -> void {
        if (value.has_value())
            ::setenv(m_name.c_str(), value->c_str(), 1);
        else
            ::unsetenv(m_name.c_str());
    }

    std::string m_name;
    std::optional<std::string> m_previousValue;
};
#endif

}

TEST(LogEntry, trailingLineBreaksAndSpacesGo) {
    EXPECT_EQ(LogEntry(LogLevel::Info, "Test", "Loading library: libpulse.so\n").m_message, "Loading library: libpulse.so");
    EXPECT_EQ(LogEntry(LogLevel::Info, "Test", "Device lost\r\n").m_message, "Device lost");
    EXPECT_EQ(LogEntry(LogLevel::Info, "Test", " \n\t\n").m_message, "");
}

TEST(LogEntry, lineBreaksBecomeNewlines) {
    EXPECT_EQ(LogEntry(LogLevel::Info, "Test", "first\r\nsecond\rthird\nfourth").m_message, "first\nsecond\nthird\nfourth");
}

TEST(LogEntry, toStringStartsWithTheTime) {
    const auto text { toString(LogEntry { LogLevel::Warning, "Engine", "Something happened" }) };

    EXPECT_TRUE(std::regex_match(text, std::regex { R"(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3} \| W \| Engine \| Something happened)" }))
        << text;
}

TEST(LogEntry, otherLinesStartUnderTheFirst) {
    const auto text { toString(LogEntry { LogLevel::Info, "Engine", "Devices:\nfirst\nsecond" }) };
    const auto messageStart { text.find("Devices:") };
    const auto firstLineEnd { text.find('\n') };

    ASSERT_NE(messageStart, std::string::npos);
    ASSERT_NE(firstLineEnd, std::string::npos);
    EXPECT_EQ(text.substr(firstLineEnd), std::format("\n{0}first\n{0}second", std::string(messageStart, ' ')));
}

TEST(TimeUtils, systemClockToStringSortsLikeTheTime) {
    using namespace std::chrono;
    const auto timePoint { sys_days { 2026y / December / 9d } + 9h + 49min + 48s + 337ms };

    EXPECT_EQ(utils::systemClockToString(timePoint), "2026-12-09 09:49:48.337");
    EXPECT_EQ(utils::systemClockToString(timePoint, "_", false), "2026-12-09_09:49:48");

    // Later times give greater strings, across a month and across a year
    EXPECT_LT(utils::systemClockToString(sys_days { 2026y / January / 31d }), utils::systemClockToString(sys_days { 2026y / February / 1d }));
    EXPECT_LT(utils::systemClockToString(sys_days { 2025y / December / 31d }), utils::systemClockToString(sys_days { 2026y / January / 1d }));
}

TEST(TimeUtils, fileNameTimestampHasNoColons) {
    using namespace std::chrono;

    EXPECT_EQ(utils::fileNameTimestamp(sys_days { 2026y / December / 9d } + 9h + 49min + 48s + 337ms), "2026-12-09T09-49-48Z");
}

TEST(FileUtils, isSameFileNameIgnoresTheCase) {
    EXPECT_TRUE(utils::isSameFileName("Mic", "Mic"));
    EXPECT_TRUE(utils::isSameFileName("Mic", "mIC"));
    EXPECT_FALSE(utils::isSameFileName("Mic", "Mic 1"));

    // Both sanitized to Mic_1
    EXPECT_TRUE(utils::isSameFileName("Mic/1", "Mic:1"));
}

TEST(Directories, userLogDirectoryIsAbsoluteAndNamedAfterTheApplication) {
    const auto directory { utils::userLogDirectory("muesli-radio") };

    EXPECT_TRUE(directory.is_absolute()) << utils::pathToUtf8(directory);
    EXPECT_TRUE(utils::pathToUtf8(directory).contains("muesli-radio")) << utils::pathToUtf8(directory);
}

#ifdef __linux__
TEST(Directories, userLogDirectoryFollowsXdgStateHome) {
    const EnvironmentVariable stateHome { "XDG_STATE_HOME", "/tmp/state" };

    EXPECT_EQ(utils::userLogDirectory("app"), std::filesystem::path { "/tmp/state/app/logs" });
}

TEST(Directories, userLogDirectoryIgnoresARelativeXdgStateHome) {
    const EnvironmentVariable stateHome { "XDG_STATE_HOME", "relative/state" };
    const EnvironmentVariable home { "HOME", "/home/someone" };

    EXPECT_EQ(utils::userLogDirectory("app"), std::filesystem::path { "/home/someone/.local/state/app/logs" });
}

TEST(Directories, userLogDirectoryDefaultsToTheLocalStateOfHome) {
    const EnvironmentVariable stateHome { "XDG_STATE_HOME", std::nullopt };
    const EnvironmentVariable home { "HOME", "/home/someone" };

    EXPECT_EQ(utils::userLogDirectory("app"), std::filesystem::path { "/home/someone/.local/state/app/logs" });
}
#endif

TEST(FileLogger, createsItsFolderAndAppends) {
    const TemporaryDirectory directory {};
    const auto file { directory.path() / "nested" / "test.log" };

    {
        const auto logger { makeLogger(file) };
        const std::array entries { LogEntry { LogLevel::Info, "Test", "first" }, LogEntry { LogLevel::Error, "Test", "second" } };
        logger->log(entries);
    }

    logMessage(*makeLogger(file), LogLevel::Info, "third");

    const auto lines { readLines(file) };

    ASSERT_EQ(lines.size(), 3u);
    EXPECT_TRUE(lines[0].ends_with("| I | Test | first")) << lines[0];
    EXPECT_TRUE(lines[1].ends_with("| E | Test | second")) << lines[1];
    EXPECT_TRUE(lines[2].ends_with("| I | Test | third")) << lines[2];
}

TEST(FileLogger, rotatesAFullFile) {
    const TemporaryDirectory directory {};
    const auto file { directory.path() / "test.log" };
    const auto logger { makeLogger(file, 10) };

    logMessage(*logger, LogLevel::Info, "first");
    // Past 10 bytes now: the next entries go to a new file
    logMessage(*logger, LogLevel::Info, "second");

    const auto lines { readLines(file) };
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_TRUE(lines[0].ends_with("second")) << lines[0];

    std::vector<std::filesystem::path> rotatedFiles {};
    for (const auto& entry : std::filesystem::directory_iterator { directory.path() }) {
        if (entry.path().filename() != file.filename())
            rotatedFiles.push_back(entry.path());
    }

    ASSERT_EQ(rotatedFiles.size(), 1u);
    EXPECT_TRUE(std::regex_match(utils::pathToUtf8(rotatedFiles[0].filename()), std::regex { R"(test_\d{4}-\d{2}-\d{2}T\d{2}-\d{2}-\d{2}Z\.log)" }))
        << utils::pathToUtf8(rotatedFiles[0]);

    const auto rotatedLines { readLines(rotatedFiles[0]) };
    ASSERT_EQ(rotatedLines.size(), 1u);
    EXPECT_TRUE(rotatedLines[0].ends_with("first")) << rotatedLines[0];
}

TEST(FileLogger, deletesOnlyItsOwnExpiredFiles) {
    const TemporaryDirectory directory {};
    const auto expired { makeAgedFile(directory.path(), "test_2020-01-01T00-00-00Z.log", std::chrono::hours { 48 }) };
    const auto recent { makeAgedFile(directory.path(), "test_2026-01-01T00-00-00Z.log", std::chrono::hours { 1 }) };
    const auto otherLogger { makeAgedFile(directory.path(), "other_2020-01-01T00-00-00Z.log", std::chrono::hours { 48 }) };
    const auto otherExtension { makeAgedFile(directory.path(), "test_2020-01-01T00-00-00Z.txt", std::chrono::hours { 48 }) };

    // A logger cleans up when it starts, with a retention of a day
    std::ignore = makeLogger(directory.path() / "test.log");

    EXPECT_FALSE(std::filesystem::exists(expired));
    EXPECT_TRUE(std::filesystem::exists(recent));
    EXPECT_TRUE(std::filesystem::exists(otherLogger));
    EXPECT_TRUE(std::filesystem::exists(otherExtension));
    EXPECT_TRUE(std::filesystem::exists(directory.path() / "test.log"));
}

TEST(FileLogger, keepsOnlyItsNewestRotatedFiles) {
    const TemporaryDirectory directory {};
    std::vector<std::filesystem::path> rotatedFiles {};

    // Five rotated files an hour apart, the newest first, all within the retention of a day
    for (auto hours { 1 }; hours <= 5; ++hours)
        rotatedFiles.push_back(makeAgedFile(directory.path(), std::format("test_2026-01-01T{:02}-00-00Z.log", 10 - hours), std::chrono::hours { hours }));

    // Newer than all of them, but another logger's: it doesn't take one of the places
    const auto otherLogger { makeAgedFile(directory.path(), "other_2026-01-01T10-00-00Z.log", std::chrono::hours { 0 }) };

    // A logger cleans up when it starts, here keeping 3 rotated files
    std::ignore = makeLogger(directory.path() / "test.log", 1'000'000, 3);

    EXPECT_TRUE(std::filesystem::exists(rotatedFiles[0]));
    EXPECT_TRUE(std::filesystem::exists(rotatedFiles[1]));
    EXPECT_TRUE(std::filesystem::exists(rotatedFiles[2]));
    EXPECT_FALSE(std::filesystem::exists(rotatedFiles[3]));
    EXPECT_FALSE(std::filesystem::exists(rotatedFiles[4]));
    EXPECT_TRUE(std::filesystem::exists(otherLogger));
}

TEST(FileLogger, rejectsWhatItCannotLogWith) {
    const TemporaryDirectory directory {};

    EXPECT_FALSE(makeFileLogger(directory.path() / "test.log", 0, std::chrono::hours { 1 }, 10, ignoredEvents).has_value());
    EXPECT_FALSE(makeFileLogger(directory.path() / "test.log", 10, std::chrono::milliseconds::zero(), 10, ignoredEvents).has_value());
    EXPECT_FALSE(makeFileLogger(directory.path() / "test.log", 10, std::chrono::hours { 1 }, 0, ignoredEvents).has_value());
    // A folder where the file should be
    EXPECT_FALSE(makeFileLogger(directory.path(), 10, std::chrono::hours { 1 }, 10, ignoredEvents).has_value());
}

TEST(FileLogger, raisesRotationFailedAndKeepsWritingToTheFullFile) {
    const TemporaryDirectory directory {};
    const auto file { directory.path() / "test.log" };
    LoggingEvents loggingEvents {};
    const auto logger { makeLogger(file, 10, 10, loggingEvents) };

    logMessage(*logger, LogLevel::Info, "first");
    EXPECT_EQ(loggingEvents.read(), 0u);

    // Folders take the names the rotation would give the file over the next seconds: it can't be renamed
    const auto now { std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()) };

    for (auto second { 0 }; second < 10; ++second)
        std::filesystem::create_directory(directory.path() / utils::pathFromUtf8(std::format("test_{:%Y-%m-%dT%H-%M-%SZ}.log", now + std::chrono::seconds { second })));

    // Past 10 bytes now: the rotation fails, and the entry goes to the full file
    logMessage(*logger, LogLevel::Info, "second");
    EXPECT_EQ(loggingEvents.read(), LoggingEvents::bit(LoggingEvent::RotationFailed));

    const auto lines { readLines(file) };
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_TRUE(lines[1].ends_with("second")) << lines[1];
}

// Windows doesn't let a file open for writing be deleted
#ifndef _WIN32
TEST(FileLogger, startsANewFileWhenItsFileIsDeleted) {
    const TemporaryDirectory directory {};
    const auto file { directory.path() / "test.log" };
    const auto logger { makeLogger(file) };

    logMessage(*logger, LogLevel::Info, "first");
    std::filesystem::remove(file);
    logMessage(*logger, LogLevel::Info, "second");

    const auto lines { readLines(file) };
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_TRUE(lines[0].ends_with("second")) << lines[0];
}

TEST(FileLogger, resumesOnceItsFileCanBeWrittenAgain) {
    const TemporaryDirectory directory {};
    const auto file { directory.path() / "test.log" };
    LoggingEvents loggingEvents {};
    const auto logger { makeLogger(file, 1'000'000, 10, loggingEvents) };

    logMessage(*logger, LogLevel::Info, "first");
    EXPECT_EQ(loggingEvents.read(), 0u);

    // A folder takes the file's name: the entries are lost, without an exception. Each loss raises WriteFailed
    std::filesystem::remove(file);
    std::filesystem::create_directory(file);
    EXPECT_NO_THROW(logMessage(*logger, LogLevel::Info, "lost"));
    EXPECT_EQ(loggingEvents.read(), LoggingEvents::bit(LoggingEvent::WriteFailed));
    EXPECT_NO_THROW(logMessage(*logger, LogLevel::Info, "lost again"));
    EXPECT_EQ(loggingEvents.read(), LoggingEvents::bit(LoggingEvent::WriteFailed));

    std::filesystem::remove(file);
    logMessage(*logger, LogLevel::Info, "third");
    EXPECT_EQ(loggingEvents.read(), 0u);

    const auto lines { readLines(file) };
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_TRUE(lines[0].ends_with("third")) << lines[0];
}
#endif
