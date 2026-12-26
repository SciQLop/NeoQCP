#ifndef QCP_MISUSE_H
#define QCP_MISUSE_H

#include "global.h"
#include <QtGlobal>
#include <optional>
#include <source_location>

class QObject;
class QCPRange;

namespace qcp
{
using MisuseHandler = void (*)(const char* where, const char* what);

// Returns the previous handler. nullptr restores the default (fatal in debug, warning in release).
QCP_LIB_DECL MisuseHandler setMisuseHandler(MisuseHandler handler);
QCP_LIB_DECL void reportMisuse(const char* where, const char* what);

// Reports something accepted with a warning: the default handler only warns (never aborts), and a
// custom misuse handler hears it as it hears a misuse.
QCP_LIB_DECL void reportWarning(const char* where, const char* what);

// Converts a size or extent to the int a drawing part takes. A size larger than
// INT_MAX cannot be drawn by that part: it is reported as a misuse (named \a where) and nullopt returned.
[[nodiscard]] QCP_LIB_DECL std::optional<int> checkedInt(qsizetype n, const char* where);

// The message for a range \a target refuses: an empty span (lower == upper), or one outside what the
// target can show. \a target names the refusing part ("the axis", "the colour scale", "the colour map").
[[nodiscard]] QCP_LIB_DECL QByteArray invalidRangeMessage(const QCPRange& range, const char* target);

// True on the thread the object lives on. A plot and its parts are used from that thread only: a call
// from another one is refused as a misuse.
[[nodiscard]] QCP_LIB_DECL bool onObjectThread(const QObject& object);

// Marks a call that starts on its own (see MisuseSite): nothing below it on the stack asked for it.
struct SeparateCall
{
    explicit constexpr SeparateCall() = default;
};

// While one lives, every report on this thread names \a where instead of the check that raised it. A
// handle setter runs its change inside one, so a refusal deep in the change names the setter the
// user chained. The outermost wins: a setter that chains another still names the user's call.
// A queued call may run in an event loop opened inside another call: with SeparateCall its own name
// replaces that call's while it runs.
class QCP_LIB_DECL MisuseSite
{
public:
    explicit MisuseSite(const std::source_location& where);
    MisuseSite(const std::source_location& where, SeparateCall);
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

// The thread guard every plot entry point starts with: a call from another thread than \a object's is
// refused, returning the trailing arguments (nothing for void). One definition, so the refusal reads
// the same at every entry point.
#define QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(object, ...)                                          \
    QCP_CHECK_OR_RETURN(qcp::onObjectThread(object),                                               \
                        "called from a thread other than the one the plot lives on", __VA_ARGS__)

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
