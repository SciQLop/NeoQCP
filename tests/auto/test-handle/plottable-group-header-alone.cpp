// The plottable group header alone must name the handle of its members: this translation unit
// includes nothing else, and the declaration of QCPPlottableGroup::members() builds on handle-fwd.h.
#include "plottables/plottable-group.h"

#include <type_traits>
#include <utility>

static_assert(std::is_same_v<decltype(std::declval<const QCPPlottableGroup&>().members()),
                             QList<QCPPlottableOps<QCPPlottable>>>);
