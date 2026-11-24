// The tracer header alone must name the fluent handle of its graph: this translation unit includes
// nothing else, and the declaration of QCPItemTracer::graph() builds on handle-fwd.h.
#include "items/item-tracer.h"

#include <type_traits>
#include <utility>

static_assert(std::is_same_v<decltype(std::declval<const QCPItemTracer&>().graph()),
                             QCPGraphOps<QCPGraph>>);
