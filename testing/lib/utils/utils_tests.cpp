#include <gtest/gtest.h>

import std;
import utils;

#ifdef __linux__
namespace {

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

}
#endif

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

TEST(FileUtils, sanitizeFileNameReplacesIllegalCharacters) {
    EXPECT_EQ(utils::sanitizeFileName("\\/:*?\"<>|"), "_________");
    EXPECT_EQ(utils::sanitizeFileName("Mic\t1\n"), "Mic_1_");

    // The rest stays, characters outside ASCII too
    EXPECT_EQ(utils::sanitizeFileName("Caf\xC3\xA9 (take 1.5)"), "Caf\xC3\xA9 (take 1.5)");
}

TEST(FileUtils, isSameFileNameIgnoresTheCase) {
    EXPECT_TRUE(utils::isSameFileName("Mic", "Mic"));
    EXPECT_TRUE(utils::isSameFileName("Mic", "mIC"));
    EXPECT_FALSE(utils::isSameFileName("Mic", "Mic 1"));

    // Both sanitized to Mic_1
    EXPECT_TRUE(utils::isSameFileName("Mic/1", "Mic:1"));
}

// U+00E9 is C3 A9 in UTF-8
TEST(FileUtils, pathToUtf8EncodesNonAsciiCharacters) {
    EXPECT_EQ(utils::pathToUtf8(std::filesystem::path { u"Caf\u00E9" }), "Caf\xC3\xA9");
}

TEST(FileUtils, pathFromUtf8DecodesNonAsciiCharacters) {
    EXPECT_EQ(utils::pathFromUtf8("Caf\xC3\xA9"), std::filesystem::path { u"Caf\u00E9" });
}

TEST(FileUtils, truncateWithEllipsisShortensLongText) {
    EXPECT_EQ(utils::truncateWithEllipsis("Speakers", 8), "Speakers");
    EXPECT_EQ(utils::truncateWithEllipsis("Speakers", 7), "Spea...");
    EXPECT_EQ(utils::truncateWithEllipsis("Speakers", 4), "S...");

    // No room for a character and the ellipsis: the text stays whole
    EXPECT_EQ(utils::truncateWithEllipsis("Speakers", 3), "Speakers");
}

TEST(FileUtils, truncateWithEllipsisCutsBetweenCharacters) {
    // The two bytes of U+00E9 both fit, then only the first
    EXPECT_EQ(utils::truncateWithEllipsis("Caf\xC3\xA9 del Mar", 8), "Caf\xC3\xA9...");
    EXPECT_EQ(utils::truncateWithEllipsis("Caf\xC3\xA9 del Mar", 7), "Caf...");

    // Three of the four bytes of U+1F3B5 fit
    EXPECT_EQ(utils::truncateWithEllipsis("Mic \xF0\x9F\x8E\xB5 left", 10), "Mic ...");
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
