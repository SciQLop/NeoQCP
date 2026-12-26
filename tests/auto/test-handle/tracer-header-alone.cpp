// The tracer header alone must name the handle of its target: this translation unit includes
// nothing else, and the declaration of QCPItemTracer::target() builds on handle-fwd.h.
#include "items/item-tracer.h"

#include <type_traits>
#include <utility>

static_assert(std::is_same_v<decltype(std::declval<const QCPItemTracer&>().target()),
                             QCPHandle<QCPPlottable>>);
