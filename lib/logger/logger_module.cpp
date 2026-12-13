export module logger;

import std;

export import event_flags;
export import log_entry;
export import log_level;

namespace logger {

// What goes wrong while logging: the log itself can't tell it
export enum class LoggingEvent {
    // The log file could not be set up as logging started: the entries go to the console instead, for the whole session
    ConsoleFallback,
    // Entries could not be written: the log file could not be opened or written to, or the logger failed. They are lost, and
    // the logger tries again with the next ones
    WriteFailed,
    // The log file is full but could not be rotated, e.g. because another program holds it open: entries go on to it, past
    // its maximum size, and the rotation is tried again with the next ones
    RotationFailed,
    Count
};

export using LoggingEvents = event_flags::EventFlags<LoggingEvent>;

export class Logger {
public:
    virtual ~Logger() = default;

    virtual auto log(std::span<const LogEntry> entries) -> void = 0;
};

}