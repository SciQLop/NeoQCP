#ifndef QCP_MISUSE_H
#define QCP_MISUSE_H

#include "global.h"
#include <QtGlobal>
#include <source_location>

namespace qcp
{
using MisuseHandler = void (*)(const char* where, const char* what);

// Returns the previous handler. nullptr restores the default (fatal in debug, warning in release).
QCP_LIB_DECL MisuseHandler setMisuseHandler(MisuseHandler handler);
QCP_LIB_DECL void reportMisuse(const char* where, const char* what);

// A checked helper behind a public method takes `std::source_location loc = current()` as its last
// parameter: the default is evaluated in the method that calls it, so the report names the method
// the user called, not the helper.
inline void reportMisuse(const std::source_location& loc, const char* what)
{
    reportMisuse(loc.function_name(), what);
}

template <class First, class... Rest>
bool sameSize(const First& first, const Rest&... rest)
{
    return ((first.size() == rest.size()) && ...);
}
} // namespace qcp

#define QCP_CHECK(cond, what)                                                                      \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
            qcp::reportMisuse(Q_FUNC_INFO, what);                                                  \
    } while (false)

// The release-build refusal: reports, then returns the trailing arguments (nothing for void).
#define QCP_CHECK_OR_RETURN(cond, what, ...)                                                       \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            qcp::reportMisuse(Q_FUNC_INFO, what);                                                  \
            return __VA_ARGS__;                                                                    \
        }                                                                                          \
    } while (false)

#define QCP_CHECK_OR_RETURN_AT(loc, cond, what, ...)                                               \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            qcp::reportMisuse(loc, what);                                                          \
            return __VA_ARGS__;                                                                    \
        }                                                                                          \
    } while (false)

#endif // QCP_MISUSE_H
