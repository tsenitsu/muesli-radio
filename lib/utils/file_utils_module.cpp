export module utils:file_utils;

import std;

namespace utils {

export [[nodiscard]] auto sanitizeFileName(std::string_view name) -> std::string {
    // Illegal on Windows: \ / : * ? " < > |
    // Illegal on Unix: /
    // Control characters too: each of these becomes an underscore
    static constexpr std::string_view illegal { "\\/:*?\"<>|" };

    std::string result {};
    result.reserve(name.size());

    for (const auto c : name) {
        if (std::iscntrl(static_cast<unsigned char>(c)) or illegal.contains(c)) {
            result += '_';
        } else {
            result += c;
        }
    }

    return result;
}

// Whether name and otherName give the same file once sanitized. The case of ASCII letters doesn't matter: Windows and macOS
// ignore it in file names
export [[nodiscard]] auto isSameFileName(const std::string_view name, const std::string_view otherName) -> bool {
    constexpr auto toLower { [] (const unsigned char c) { return std::tolower(c); } };

    return std::ranges::equal(sanitizeFileName(name), sanitizeFileName(otherName), {}, toLower, toLower);
}

export auto pathToUtf8(const std::filesystem::path& path) -> std::string {
    return std::ranges::to<std::string>(path.u8string());
}

export auto pathFromUtf8(const std::string_view text) -> std::filesystem::path {
    return std::filesystem::path { std::u8string { text.begin(), text.end() } };
}

export auto truncateWithEllipsis(const std::string_view text, const std::size_t maxChars) -> std::string {
    constexpr std::size_t ellipsisLength { 3 };

    if (text.size() <= maxChars || maxChars <= ellipsisLength)
        return std::string { text };

    auto length { maxChars - ellipsisLength };

    // Back to the start of a UTF-8 character, whose other bytes are 10xxxxxx
    while (length > 0 and (static_cast<unsigned char>(text[length]) & 0b1100'0000) == 0b1000'0000)
        --length;

    return std::string { text.substr(0, length) } + "...";
}

}