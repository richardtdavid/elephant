#pragma once

#include "defines.h"

#if !defined(EPHRELEASE)
#define EPHASSERTIONS_ENABLED
#endif

#ifdef EPHASSERTIONS_ENABLED
#if defined(_MSC_VER)
#include <intrin.h>
#define debugBreak() __debugbreak()
#else
#define debugBreak() __builtin_trap()
#endif

EPHAPI void report_assertion_failure(const char* expression, const char* message, const char* file, i32 line);

#define EPHASSERT(expr)                                                 \
    do {                                                                \
        if (!(expr)) {                                                  \
            report_assertion_failure(#expr, "", __FILE__, __LINE__);   \
            debugBreak();                                               \
        }                                                               \
    } while (0)
#define EPHASSERT_MSG(expr, message)                                      \
    do {                                                                  \
        if (!(expr)) {                                                    \
            report_assertion_failure(#expr, message, __FILE__, __LINE__); \
            debugBreak();                                                 \
        }                                                                 \
    } while (0)

#ifdef _DEBUG
#define EPHASSERT_DEBUG(expr)                                           \
    do {                                                                \
        if (!(expr)) {                                                  \
            report_assertion_failure(#expr, "", __FILE__, __LINE__);   \
            debugBreak();                                               \
        }                                                               \
    } while (0)
#else
#define EPHASSERT_DEBUG(expr) ((void)0)
#endif

#else
#define EPHASSERT(expr) ((void)0)
#define EPHASSERT_MSG(expr, message) ((void)0)
#define EPHASSERT_DEBUG(expr) ((void)0)
#endif
