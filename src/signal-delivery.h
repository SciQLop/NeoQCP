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

// The emissions held back while a scope is open: one queue per thread, holding the signals of every
// sender, plotted or not, in the order they were made, so a slot never hears a later emission before
// an earlier one and a nested scope cannot deliver what its caller is still holding. The queue
// outlives the plots whose emissions it holds: one of a plot that died meanwhile is dropped.
class QCP_LIB_DECL QCPEmissionQueue
{
public:
    // \a plot is the plot the operation belongs to, null when it names none: the outermost scope
    // decides it for every nested one, since an inner scope may know less than its caller.
    void open(QCustomPlot* plot)
    {
        if (mDepth++ == 0)
            mOperationPlot = plot;
    }
    // True when the outermost scope closed.
    bool close()
    {
        if (--mDepth > 0)
            return false;
        mOperationPlot.clear();
        return true;
    }
    [[nodiscard]] bool isOpen() const { return mDepth > 0; }
    //! The plot the operation open right now belongs to, null when it names none.
    [[nodiscard]] QCustomPlot* operationPlot() const { return mOperationPlot.data(); }
    //! Whether a slot a flush is running may be on the stack right now. A delete then is the
    //! library's, not the caller's: the operation that emitted is closed before the slot runs.
    [[nodiscard]] bool delivering() const { return mDelivering > 0; }
    [[nodiscard]] std::size_t size() const { return mPending.size(); }
    // \a plot is the plot the emission belongs to, null when it names none. A plot that is gone, or
    // on its way out, by the time the queue is flushed delivers nothing; an emission that names no
    // plot waits for no plot. Only QCustomPlot::deliver passes a plot: its lambda captures it, while
    // every qcpEmit* lambda captures its sender and is decided by that. Holding the plot costs a
    // QPointer, one atomic step on its weak refcount, per entry.
    void push(QCustomPlot* plot, QObject* sender, std::function<void()> emission)
    {
        mPending.push_back(
            {QPointer<QObject>(sender), QPointer<QCustomPlot>(plot), plot != nullptr,
             std::move(emission)});
    }
    // Runs the emissions queued since \a mark whose sender is still there and not retired, then
    // those their slots queue while it runs: what a slot queues is delivered after the emissions
    // already due. May delete anything, this queue included, which is never freed (see
    // threadEmissions()).
    void flushFrom(std::size_t mark);

private:
    struct Pending
    {
        QPointer<QObject> sender;
        QPointer<QCustomPlot> plot; // null when the emission names no plot
        bool namesAPlot = false;
        std::function<void()> emission;
    };

    int mDepth = 0;
    QPointer<QCustomPlot> mOperationPlot;
    // The flushes on the stack: a slot one runs is outside every scope, even the event scope that
    // flushed while an outer method scope was still open.
    int mDelivering = 0;
    std::vector<Pending> mPending;
};

// The one queue of the thread. Every scope opens it, so a plot's own emissions and those of a
// sender with no plot wait together, and the outermost scope delivers them.
namespace qcp::detail
{
// One queue per thread, never freed. A static build keeps the whole path inline. The documented
// shared-library mode cannot: an inline variable would be a copy per module, and MSVC cannot export
// a thread_local (C2492). There the accessor is one exported function whose function-local
// thread_local lives in the library's one image, so a qcpEmit instantiated in user code opens the
// same queue as the library.
#if defined(QCP_SHARED_LIBRARY)
[[nodiscard]] QCP_LIB_DECL QCPEmissionQueue& threadEmissions();
#else
// simplify: one queue per thread, never freed. A thread_local object would be destroyed at thread
// exit, before the static objects that may still emit through it (a static plot, a theme), and the
// order between them is not ours to rely on; a depth counter and a vector cost a page per thread.
inline thread_local QCPEmissionQueue* qcpEmissionQueue = nullptr;

// Inline: an emit with no scope open pays one thread-local access (a plain load, or a
// __tls_get_addr/TLSDESC call when NeoQCP is linked into a PIC shared object such as SciQLopPlots'
// extension module) and two compares: the lazy allocation and the depth.
[[nodiscard]] inline QCPEmissionQueue& threadEmissions()
{
    QCPEmissionQueue*& queue = qcpEmissionQueue;
    if (!queue)
        queue = new QCPEmissionQueue;
    return *queue;
}
#endif
} // namespace qcp::detail

// Holds back every sender's signals on the thread while it is open. The outermost scope delivers
// them as it closes, in the order they were made. An Event or WidgetEvent scope delivers what it
// queued as it closes, even nested, and leaves what an outer scope queued to that scope. A slot the
// flush runs is outside every scope, so what it emits arrives at once; a scope it opens holds its
// own emissions until it closes. Safe when a delivered slot deletes any object.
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
    [[nodiscard]] static QCustomPlot* enterWidgetEvent(QCustomPlot* plot);

    QPointer<QCustomPlot> mPlot; // set for a WidgetEvent only, whose plot counts its depth
    Kind mKind;
    std::size_t mMark;
};

#endif // QCP_SIGNAL_DELIVERY_H
