#include "logger.h"
#include "asserts.h"
#include "platform/platform.h"

// TODO: temporary
#include <stdio.h>
#include <string.h>
#include <stdarg.h>


b8 initialize_logging(void) {
    // TODO: create log file
    return TRUE;
}

void shutdown_logging(void) {
    // TODO: cleanup logging/write queued entries

}

void log_output(log_level level, const char* message, ...) {
    const char* level_strings[6] = {"[FATAL]: ", "[ERROR]: ", "[WARN]:  ", "[INFO]:  ", "[DEBUG]: ", "[TRACE]: "};
    if (level < LOG_LEVEL_FATAL || level > LOG_LEVEL_TRACE || !message) {
        return;
    }

    b8 is_error = level < LOG_LEVEL_WARN;

    // Impose 32k character limit on a single log entry
    // doing this so we do not have to do dynamic memory allocation, because it is slow
    enum { MSG_LENGTH = 32000 };
    char out_message[MSG_LENGTH];
    memset(out_message, 0, sizeof(out_message));

    va_list arg_ptr;
    va_start(arg_ptr, message);
    vsnprintf(out_message, MSG_LENGTH, message, arg_ptr);
    va_end(arg_ptr);

    char out_message2[MSG_LENGTH];
    snprintf(out_message2, sizeof(out_message2), "%s%.31980s\n", level_strings[level], out_message);

    // platform-specific output.
    if(is_error) {
        platform_console_write_error(out_message2, level);
    } else {
        platform_console_write(out_message2, level);
    }

}

void report_assertion_failure(const char* expression, const char* message, const char* file, i32 line) {
    log_output(LOG_LEVEL_FATAL, "Assertion Failure: %s, message: '%s', in file: %s, line: %d", expression, message, file, line);
}
