module;
#include <gtest/gtest.h>
export module temporary_directory;

import std;

// An empty directory for the running test's files, named after the test. It's removed with them when the test ends
export class TemporaryDirectory final {
public:
    TemporaryDirectory()
     :  m_path { std::filesystem::temp_directory_path() / std::format("muesli-radio-{}-{}",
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
