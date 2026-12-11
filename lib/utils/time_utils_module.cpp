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

} // namespace utils