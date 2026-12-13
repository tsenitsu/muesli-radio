module;

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#endif

export module utils:directories;

import std;

import :file_utils;

namespace utils {

// Where applicationName keeps its log files for the current user: %LOCALAPPDATA%\<applicationName>\logs on Windows,
// ~/Library/Logs/<applicationName> on macOS, $XDG_STATE_HOME/<applicationName>/logs elsewhere, with ~/.local/state when
// XDG_STATE_HOME is not set or not an absolute path. The temporary folder stands in for a home the system doesn't tell. The
// folder may not exist yet
export [[nodiscard]] auto userLogDirectory(const std::string_view applicationName) -> std::filesystem::path {
    const auto application { pathFromUtf8(applicationName) };

#ifdef _WIN32
    // Logs belong to this machine: the local application data, not the roaming one
    PWSTR localAppData { nullptr };
    const auto result { SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &localAppData) };
    const auto base { SUCCEEDED(result) ? std::filesystem::path { localAppData } : std::filesystem::path {} };
    // Freed even when the call fails
    CoTaskMemFree(localAppData);

    if (not base.empty())
        return base / application / "logs";
#elif defined(__APPLE__)
    if (const auto* const home { std::getenv("HOME") }; home != nullptr and *home != '\0')
        return pathFromUtf8(home) / "Library" / "Logs" / application;
#else
    // The XDG base directory specification puts logs in the state home, which must be an absolute path
    if (const auto* const stateHome { std::getenv("XDG_STATE_HOME") }; stateHome != nullptr) {
        if (const auto path { pathFromUtf8(stateHome) }; path.is_absolute())
            return path / application / "logs";
    }

    if (const auto* const home { std::getenv("HOME") }; home != nullptr and *home != '\0')
        return pathFromUtf8(home) / ".local" / "state" / application / "logs";
#endif

    std::error_code ec {};
    return std::filesystem::temp_directory_path(ec) / application / "logs";
}

} // namespace utils
