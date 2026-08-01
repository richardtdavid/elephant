#pragma once
#include "defines.h"

#define LOG_WARN_ENABLED 1
#define LOG_INFO_ENABLED 1
#define LOG_DEBUG_ENABLED 1
#define LOG_TRACE_ENABLED 1

// disable debug and trace logging for release builds
#if defined(EPHRELEASE)
#undef LOG_DEBUG_ENABLED
#undef LOG_TRACE_ENABLED
#define LOG_DEBUG_ENABLED 0
#define LOG_TRACE_ENABLED 0
#endif

typedef enum log_level {
    LOG_LEVEL_FATAL = 0,
    LOG_LEVEL_ERROR = 1,
    LOG_LEVEL_WARN = 2,
    LOG_LEVEL_INFO = 3,
    LOG_LEVEL_DEBUG = 4,
    LOG_LEVEL_TRACE = 5,
} log_level;

b8 initialize_logging(void);
void shutdown_logging(void);

EPHAPI void log_output(log_level level, const char* message, ...);

// logs a fatal-level message
#define EPHFATAL(...) log_output(LOG_LEVEL_FATAL, __VA_ARGS__)

#ifndef EPHERROR
// logs an error-level message
#define EPHERROR(...) log_output(LOG_LEVEL_ERROR, __VA_ARGS__)
#endif

#if LOG_WARN_ENABLED == 1
// logs a warning-level message
#define EPHWARN(...) log_output(LOG_LEVEL_WARN, __VA_ARGS__)
#else
// does nothing when LOG_WARN_ENABLED != 1
#define EPHWARN(...) ((void)0)
#endif

#if LOG_INFO_ENABLED == 1
// logs a info-level message
#define EPHINFO(...) log_output(LOG_LEVEL_INFO, __VA_ARGS__)
#else
// does nothing when LOG_INFO_ENABLED != 1
#define EPHINFO(...) ((void)0)
#endif

#if LOG_DEBUG_ENABLED == 1
// logs a debug-level message
#define EPHDEBUG(...) log_output(LOG_LEVEL_DEBUG, __VA_ARGS__)
#else
// does nothing when LOG_DEBUG_ENABLED != 1
#define EPHDEBUG(...) ((void)0)
#endif

#if LOG_TRACE_ENABLED == 1
// logs a trace-level message
#define EPHTRACE(...) log_output(LOG_LEVEL_TRACE, __VA_ARGS__)
#else
// does nothing when LOG_TRACE_ENABLED != 1
#define EPHTRACE(...) ((void)0)
#endif
