#include "misuse.h"
#include <QDebug>
#include <QObject>
#include <QThread>
#include <atomic>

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

bool onObjectThread(const QObject& object)
{
    return object.thread() == QThread::currentThread();
}
} // namespace qcp
