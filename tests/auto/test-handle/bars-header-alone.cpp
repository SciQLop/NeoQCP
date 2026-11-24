// The bars header alone must name the fluent handle of its group: this translation unit includes
// nothing else, and the declaration of QCPBars::barsGroup() builds on handle-fwd.h.
#include "plottables/plottable-bars.h"

#include <type_traits>
#include <utility>

static_assert(std::is_same_v<decltype(std::declval<const QCPBars&>().barsGroup()),
                             QCPBarsGroupOps<QCPBarsGroup>>);
