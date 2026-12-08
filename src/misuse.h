#ifndef QCP_MISUSE_H
#define QCP_MISUSE_H

#include "global.h"
#include <QtGlobal>
#include <source_location>

class QObject;

namespace qcp
{
using MisuseHandler = void (*)(const char* where, const char* what);

// Returns the previous handler. nullptr restores the default (fatal in debug, warning in release).
QCP_LIB_DECL MisuseHandler setMisuseHandler(MisuseHandler handler);
QCP_LIB_DECL void reportMisuse(const char* where, const char* what);

// True on the thread the object lives on. A plot and its parts are used from that thread only: a call
// from another one is refused as a misuse.
[[nodiscard]] QCP_LIB_DECL bool onObjectThread(const QObject& object);

// While one lives, every report on this thread names \a where instead of the check that raised it. A
// handle setter runs its change inside one, so a refusal deep in the change names the setter the
// user chained. The outermost wins: a setter that chains another still names the user's call.
class QCP_LIB_DECL MisuseSite
{
public:
    explicit MisuseSite(const std::source_location& where);
    ~MisuseSite();
    MisuseSite(const MisuseSite&) = delete;
    MisuseSite& operator=(const MisuseSite&) = delete;

private:
    const char* mOuter;
};

template <class First, class... Rest>
[[nodiscard]] bool sameSize(const First& first, const Rest&... rest)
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

#endif // QCP_MISUSE_H
