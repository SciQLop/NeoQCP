#ifndef QCP_RETIRE_H
#define QCP_RETIRE_H

#include "global.h"

#include <QPointer>

#include <functional>
#include <memory>
#include <vector>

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
  place. Inside a pass (a draw, a hit test, a layout) the unlisting is parked instead of run: \a
  object is marked retired and stops emitting at once, but it leaves no list the pass walks until
  the outermost pass closes (see PassScope). Outside a pass the take runs here, inside \a plot's
  emission scope: a slot any of it runs is delivered when this returns, and \a take must unlist and
  unparent its object before the first of them; \a plot is guarded here, because such a slot may
  delete it. A removal inside a pass is reported, once, for the object the caller asked about.
*/
QCP_LIB_DECL void takeAndRetire(QObject* object,
                                std::function<std::unique_ptr<QObject>()> take, QCustomPlot* plot,
                                bool ownerTeardown = false);

/*! Parks \a removal when \a plot is inside a pass, and reports it once: the object is marked
  retired and stops emitting at once, but its removal (the unlisting take, or the whole removal for
  a plottable or an item) runs when the outermost pass closes, so no list the pass walks changes
  under it. Returns false when no pass is open, and the caller runs \a removal itself.
*/
[[nodiscard]] QCP_LIB_DECL bool parkRemoval(QObject& object, QCustomPlot* plot,
                                            std::function<void()> removal);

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

/*! Whether the library is freeing a part on this thread right now: another part's destructor, or a
  bracket LibraryFree (see reportAPlainDeleteInsideAnOperation).

  simplify: one thread-local count for both, because both mean the same thing to the report. It is
  the whole story for the destructor chain; a delete the library runs outside one (the take inside
  a removal, a refusing door) is bracketed by hand. Known ceiling: a part freed by Qt's ~QObject
  child pass, after the part's own ~QCPTeardown left the chain, is not covered; it is a library
  free too, but nothing raises the count then.
*/
QCP_LIB_DECL [[nodiscard]] bool aPartIsDying();

/*! Marks \a plot as being inside a draw, hit test or layout pass for as long as it lives: a part
  removed from it meanwhile is reported, and its unlisting waits for the pass to close, so no list
  the pass walks changes under it. A plot deleted during the pass is answered by the guarded
  pointer: nothing is written to it afterwards, and the takes it still held are dropped with it.
  Every pass entry point opens one, and the count nests, since a pass may open another (an
  export's draw from inside a layout pass).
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
