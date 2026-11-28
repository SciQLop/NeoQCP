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
} // namespace qcp::detail

#endif // QCP_RETIRE_H
