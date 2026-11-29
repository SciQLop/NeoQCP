#ifndef QCP_RETIRE_H
#define QCP_RETIRE_H

#include "global.h"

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

/*! Frees \a object now when nothing may queue it, and retires it otherwise.

  Two cases free at once. \a plot is null: the object belongs to no plot (a group created outside
  one, an element whose plot is gone), so no destructor will ever drain a pending free. Or \a plot
  is already being destroyed: its last drain has run, and anything queued after it would outlive
  the list that remembers it. Every other case is retire()'s.
*/
QCP_LIB_DECL void retireOrDelete(std::unique_ptr<QObject> object, QCustomPlot* plot);

/*! Marks \a object retired before its leave path runs, without blocking its signals or queueing its
  free: a removal calls this first, because the leave path runs slots (a destroyed() listener on
  something the object owns) and they must find it gone from its owner, not unlisted but live.
  retire() completes the job afterwards and may be called after this.
*/
QCP_LIB_DECL void markRetired(QObject& object);
} // namespace qcp::detail

#endif // QCP_RETIRE_H
