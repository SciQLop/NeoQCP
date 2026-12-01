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

/*! Retires what \a take hands back, inside \a plot's emission scope: the take/leave rule of every
  removal in one place. The scope is opened before \a take runs, so a slot any of it runs is
  delivered when this returns, and \a take must unlist and unparent its object before the first of
  them; \a plot is guarded here, because such a slot may delete it.
*/
QCP_LIB_DECL void takeAndRetire(std::function<std::unique_ptr<QObject>()> take, QCustomPlot* plot,
                                bool ownerTeardown = false);

/*! Marks \a plot as being inside a draw, hit test or layout pass for as long as it lives: a part
  removed from it meanwhile is reported, because the pass may still be using what the removal took.
  A plot deleted during the pass is answered by the guarded pointer: nothing is written to it
  afterwards. Every pass entry point opens one, and the count nests, since a pass may open another
  (an export's draw from inside a layout pass).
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
