#ifndef QCP_RETIRE_H
#define QCP_RETIRE_H

#include "global.h"

#include <QPointer>

#include <functional>
#include <memory>

class QObject;
class QCustomPlot;

namespace qcp::detail
{
/*! Takes \a object out of \a plot for good and hands it to Qt to free later.

  Removal is two steps under the Qt model. The caller has already taken the object out of the
  lists that reach it (the take side: take(), takeAt(), the remove members), so nothing can find it
  again: its handle reads GoingAway. This call adds the second step. The object stops emitting at
  once, \a plot remembers it only so its destructor can free one still pending, and deleteLater()
  runs at the next turn of the event loop. The caller never frees \a object inside an operation: a
  slot or a paint that is still using it finishes first.

  A null \a object is a no-op, and a plain QObject is retired like a QCPTeardown one; only the
  teardown part, when there is one, is marked so handles read GoingAway.
*/
QCP_LIB_DECL void retire(std::unique_ptr<QObject> object, QCustomPlot* plot);

/*! Marks \a object retired before its leave path runs, without blocking its signals or queueing its
  free: a removal calls this first, because the leave path runs slots (a destroyed() listener on
  something the object owns) and they must find it gone from its owner, not unlisted but live.
  retire() completes the job afterwards and may be called after this.
*/
QCP_LIB_DECL void markRetired(QObject& object);

/*! Removes \a object from \a plot through \a take: the take/leave rule of every removal in one
  place. The take runs here, inside \a plot's emission scope: a slot any of it runs is delivered
  when this returns, and \a take must unlist and unparent its object before the first of them; \a
  plot is guarded here, because such a slot may delete it.

  A removal asked for from inside a draw, hit test or layout pass runs exactly as one asked for
  outside: the object leaves every list at once, and is freed later. That is out of contract (the
  pass may still be walking those lists), so it is reported, once, and every pass walks a snapshot
  and skips what left. \a ownerTeardown is the object's own owner freeing it: the plain-delete
  report already covers that deletion, so no removal report is made for it.
*/
QCP_LIB_DECL void takeAndRetire(QObject* object,
                                std::function<std::unique_ptr<QObject>()> take, QCustomPlot* plot,
                                bool ownerTeardown = false);

/*! Reports a removal of \a object asked for while \a plot is inside a draw, hit test or layout
  pass, once: the caller's own removal, not what it frees on its way (a legend row, an axis's
  bookkeeping, the graphs of an axis rect). Those run inside the same qcp::detail::LibraryFree
  bracket the removal opened, and a destructor's cascade under one of its own, which is what keeps
  them quiet. Called by the removal entry points, before the object is marked retired.
*/
QCP_LIB_DECL void reportARemovalInsideAPass(const QObject& object, const QCustomPlot* plot);

/*! Marks the library's own freeing of a part for as long as it lives: the take a removal runs, the
  element a refusing door deletes. The plain-delete report asks it (and the chain of parts dying on
  this thread) and stays quiet while one is on the stack, because those deletes are the library's,
  not the caller's.
*/
class QCP_LIB_DECL LibraryFree
{
public:
    LibraryFree();
    ~LibraryFree();
    LibraryFree(const LibraryFree&) = delete;
    LibraryFree& operator=(const LibraryFree&) = delete;
};

/*! Marks \a plot as being inside a draw, hit test or layout pass for as long as it lives: a part
  removed from it meanwhile is reported, and leaves its lists at once all the same (see
  takeAndRetire). No removal frees during the pass either, since it is retired: a list the pass
  walks may change under it, but the entry it held is still readable.

  A plot deleted during the pass is out of contract, and reported by ~QCustomPlot: the frames the
  pass holds (a layer's draw, a layout element's virtual, a selectTest) return into objects that went
  with the plot. The passes keep the cheap guards that let a frame return quietly when it can (a
  guarded pointer asked after a user virtual, a snapshot that keeps its own buffer alive), and no
  promise beyond that. Every pass entry point opens one, and the count nests, since a pass may open
  another (an export's draw from inside a layout pass).
*/
class QCP_LIB_DECL PassScope
{
public:
    explicit PassScope(const QCustomPlot* plot);
    ~PassScope();
    PassScope(const PassScope&) = delete;
    PassScope& operator=(const PassScope&) = delete;

private:
    //! The plot as a guarded QObject: it may be deleted by a slot the pass runs (an afterLayout
    //! slot, a layout element's virtual), and the count is then nobody's to write.
    QPointer<QObject> mPlot;
};
} // namespace qcp::detail

#endif // QCP_RETIRE_H
