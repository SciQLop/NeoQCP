// The axis header alone must name the rect's fluent handle: this translation unit includes nothing
// else, and the declaration of QCPAxis::axisRect() builds on handle-fwd.h.
#include "axis/axis.h"

#include <type_traits>
#include <utility>

static_assert(std::is_same_v<decltype(std::declval<const QCPAxis&>().axisRect()),
                             QCPAxisRectOps<QCPAxisRect>>);
