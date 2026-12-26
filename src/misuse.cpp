#include "misuse.h"
#include "axis/range.h"
#include <QDebug>
#include <QObject>
#include <QThread>
#include <atomic>
#include <limits>

namespace qcp
{
namespace
{
void defaultHandler(const char* where, const char* what)
{
#ifdef QT_NO_DEBUG
    qWarning("NeoQCP misuse in %s: %s", where, what);
#else
    qFatal("%s: %s", where, what);
#endif
}

std::atomic<MisuseHandler>& handler()
{
    static std::atomic<MisuseHandler> h{defaultHandler};
    return h;
}

thread_local const char* tSite = nullptr;
} // namespace

MisuseSite::MisuseSite(const std::source_location& where) : mOuter(tSite)
{
    if (!tSite)
        tSite = where.function_name();
}

MisuseSite::MisuseSite(const std::source_location& where, SeparateCall) : mOuter(tSite)
{
    tSite = where.function_name();
}

MisuseSite::~MisuseSite()
{
    tSite = mOuter;
}

MisuseHandler setMisuseHandler(MisuseHandler newHandler)
{
    return handler().exchange(newHandler ? newHandler : defaultHandler);
}

void reportMisuse(const char* where, const char* what)
{
    handler().load()(tSite ? tSite : where, what);
}

void reportWarning(const char* where, const char* what)
{
    const char* const at = tSite ? tSite : where;
    const MisuseHandler report = handler().load();
    if (report == defaultHandler)
        qWarning("NeoQCP warning in %s: %s", at, what);
    else
        report(at, what);
}

std::optional<int> checkedInt(qsizetype n, const char* where)
{
    if (n < static_cast<qsizetype>(std::numeric_limits<int>::min())
        || n > static_cast<qsizetype>(std::numeric_limits<int>::max()))
    {
        const QByteArray message = "size " + QByteArray::number(static_cast<qlonglong>(n))
            + " is larger than this part can draw (INT_MAX)";
        reportMisuse(where, message.constData());
        return std::nullopt;
    }
    return static_cast<int>(n);
}

QByteArray invalidRangeMessage(const QCPRange& range, const char* target)
{
    const QString lower = QString::number(range.lower, 'g', 10);
    const QString upper = QString::number(range.upper, 'g', 10);
    if (range.lower == range.upper)
        return QStringLiteral("the range (%1, %2) is empty (lower == upper)")
                   .arg(lower, upper)
                   .toUtf8();
    // qAbs is NaN for a NaN bound, so a NaN range falls through to the bounds text.
    if (qAbs(range.lower - range.upper) <= QCPRange::minRange)
        return QStringLiteral("the range (%1, %2) is narrower than the smallest span %3 can show (%4)")
                   .arg(lower, upper, QString::fromUtf8(target),
                        QString::number(QCPRange::minRange, 'g', 10))
                   .toUtf8();
    return QStringLiteral("the range (%1, %2) is outside the bounds %3 can show")
               .arg(lower, upper, QString::fromUtf8(target))
               .toUtf8();
}

bool onObjectThread(const QObject& object)
{
    return object.thread() == QThread::currentThread();
}
} // namespace qcp
