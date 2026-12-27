export module utils:time_utils;

import std;

namespace utils {

// The UTC date and time of timeStamp, joined by separator: 2026-12-09 09:49:48.337. The fields go from the year down, so
// the strings sort like the times they tell, and the times of a day or a month share a prefix
export [[nodiscard]] auto systemClockToString(std::chrono::system_clock::time_point timeStamp,
    std::string_view separator = " ",
    bool millisecondPrecision = true) -> std::string {

    if (millisecondPrecision) {
        const auto ms { std::chrono::floor<std::chrono::milliseconds>(timeStamp) };
        return std::format("{:%Y-%m-%d}{}{:%H:%M:%S}", ms, separator, ms);
    }

    const auto seconds { std::chrono::floor<std::chrono::seconds>(timeStamp) };
    return std::format("{:%Y-%m-%d}{}{:%H:%M:%S}", seconds, separator, seconds);
}

// The UTC date and time of timeStamp for a file name: 2026-12-09T09-49-48Z, as ISO 8601 writes it, with dashes for the
// colons file names can't hold. The names sort like the times
export [[nodiscard]] auto fileNameTimestamp(std::chrono::system_clock::time_point timeStamp) -> std::string {
    return std::format("{:%Y-%m-%dT%H-%M-%SZ}", std::chrono::floor<std::chrono::seconds>(timeStamp));
}

} // namespace utils