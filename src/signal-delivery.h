#ifndef QCP_SIGNAL_DELIVERY_H
#define QCP_SIGNAL_DELIVERY_H

#include "global.h"
#include <QList>
#include <QMetaMethod>
#include <QObject>
#include <QPointer>
#include <functional>
#include <cstddef>
#include <utility>
#include <vector>

class QCustomPlot;

namespace qcp
{
// A snapshot to walk while slots may delete objects or edit the list it was taken from.
template <typename T>
QList<QPointer<T>> guarded(const QList<T*>& objects)
{
    return QList<QPointer<T>>(objects.cbegin(), objects.cend());
}

// The one pattern for a list a slot can change: every entry is unlisted first, then each still-live
// entry is deleted through its guarded pointer. A slot that deleted an entry, or the owner holding
// the rest, is answered by the null pointers: the walk never reads the list it was taken from again.
// A delete in the unlist pass is the caller's to avoid: a destroyed() reaches a slot at once, with no
// scope to hold it back, so what an entry owns is deleted in the delete pass, not while unlisting.
template <typename T, typename Unlist, typename Remove>
void drain(const QList<QPointer<T>>& entries, Unlist&& unlist, Remove&& remove)
{
    for (const QPointer<T>& entry : entries)
        if (entry)
            unlist(entry.data());
    for (const QPointer<T>& entry : entries)
        if (entry)
            remove(entry.data());
}

//! The same pattern over the list itself: the snapshot is guarded before anything is unlisted.
template <typename T, typename Unlist, typename Remove>
void drain(const QList<T*>& list, Unlist&& unlist, Remove&& remove)
{
    drain(guarded(list), std::forward<Unlist>(unlist), std::forward<Remove>(remove));
}

namespace detail
{
// QObject::isSignalConnected is protected; a member pointer formed through a derived class is the
// standard way to call it on any object.
struct SignalProbe : QObject
{
    [[nodiscard]] static bool connected(const QObject* sender, const QMetaMethod& signal)
    {
        return (sender->*&SignalProbe::isSignalConnected)(signal);
    }
};
} // namespace detail

// Whether anything receives \a signal of \a sender. A QBindable(obj, "x") adaptor and a QSignalSpy
// count: both are connections.
template <typename Sender, typename... SignalArgs>
bool hasReceivers(const Sender* sender, void (Sender::*signal)(SignalArgs...))
{
    return detail::SignalProbe::connected(sender, QMetaMethod::fromSignal(signal));
}
} // namespace qcp

// The emissions held back while a scope is open. A plot owns one, so what it queued dies with it;
// the thread owns the fallback for senders with no plot of their own, which outlives every plot.
class QCP_LIB_DECL QCPEmissionQueue
{
public:
    void open() { ++mDepth; }
    // True when the outermost scope closed.
    bool close() { return --mDepth == 0; }
    [[nodiscard]] bool isOpen() const { return mDepth > 0; }
    // True while flushFrom runs the emissions: a slot it runs reaches its own plot's signals at
    // once, as before the fallback queue existed, since the scope that held them back is over.
    [[nodiscard]] bool isFlushing() const;
    [[nodiscard]] std::size_t size() const { return mPending.size(); }
    void enterWidgetEvent() { ++mWidgetEventDepth; }
    void leaveWidgetEvent() { --mWidgetEventDepth; }
    // At any nesting depth: a widget event can open under a method scope (processEvents() from a
    // rangeChanged slot).
    [[nodiscard]] bool insideWidgetEvent() const { return mWidgetEventDepth > 0; }
    void push(QObject* sender, std::function<void()> emission)
    {
        mPending.push_back({QPointer<QObject>(sender), std::move(emission)});
    }
    void discard() { mPending.clear(); }
    // Runs the emissions queued since \a mark whose sender is alive. May delete the plot holding
    // this queue: it touches nothing of the queue after the first emission.
    void flushFrom(std::size_t mark);

private:
    struct Pending
    {
        QPointer<QObject> sender;
        std::function<void()> emission;
    };

    int mDepth = 0;
    int mWidgetEventDepth = 0;
    std::vector<Pending> mPending;
};

// The queue of the senders that have no open queue of their own: every scope opens it, on every
// thread, so a plotless setter called inside a layout change is deferred like a plotted one. The
// outermost scope on the thread flushes it.
namespace qcp::detail
{
QCP_LIB_DECL QCPEmissionQueue& threadEmissions();
} // namespace qcp::detail

// Holds back the signals of every sender in the thread's call: the plot's own deferred ones, and
// through threadEmissions() those of senders with no plot. The outermost scope delivers them as it
// closes; a scope on a plot being destroyed is no longer inert, since the plotless ones still wait
// for it. Safe when a delivered slot deletes the plot.
class QCP_LIB_DECL QCPEmissionScope
{
public:
    enum class Kind
    {
        Method,
        // A Qt event: delivers what it queued as it closes, even nested, since its slots get the
        // event itself, which dies when the event returns.
        Event,
        // An event after which Qt keeps using the widget (resize, show, paint): deleting the plot
        // before its signals are delivered is reported as misuse.
        WidgetEvent
    };

    explicit QCPEmissionScope(QCustomPlot* plot, Kind kind = Kind::Method);
    ~QCPEmissionScope();
    QCPEmissionScope(const QCPEmissionScope&) = delete;
    QCPEmissionScope& operator=(const QCPEmissionScope&) = delete;

private:
    [[nodiscard]] static QCustomPlot* openOn(QCustomPlot* plot, Kind kind);

    QPointer<QCustomPlot> mPlot;
    Kind mKind;
    std::size_t mMark;
    std::size_t mFallbackMark;
};

#endif // QCP_SIGNAL_DELIVERY_H
