module log_entry;

import utils;

namespace logger {

namespace {

// Libraries end their messages with a line break, and Windows ones break lines with \r\n
auto normalizeMessage(const std::string_view message) -> std::string {
    std::string normalized { message };

    for (auto position { normalized.find("\r\n") }; position != std::string::npos; position = normalized.find("\r\n", position))
        normalized.erase(position, 1);

    std::ranges::replace(normalized, '\r', '\n');

    const auto end { normalized.find_last_not_of(" \t\n") };
    normalized.erase(end == std::string::npos ? 0 : end + 1);

    return normalized;
}

}

LogEntry::LogEntry(const LogLevel level, std::string_view entity,
        std::string_view message, std::chrono::time_point<std::chrono::system_clock> timestamp)
         :  m_level { level }, m_entity { entity }, m_message { normalizeMessage(message) }, m_timestamp { timestamp } {}

auto toString(const LogEntry& logEntry) -> std::string {
    auto text { std::format("{} | {} | {} | ", utils::systemClockToString(logEntry.m_timestamp, " "), toString(logEntry.m_level), logEntry.m_entity) };
    const auto continuation { "\n" + std::string(text.size(), ' ') };

    for (const auto character : logEntry.m_message) {
        if (character == '\n')
            text += continuation;
        else
            text += character;
    }

    return text;
}

}

