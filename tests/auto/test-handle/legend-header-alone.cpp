// The legend header alone must name the handles of its rows: this translation unit includes nothing
// else, and the declaration of QCPLegend::selectedItems() builds on handle-fwd.h.
#include "layoutelements/layoutelement-legend.h"

#include <type_traits>
#include <utility>

static_assert(std::is_same_v<decltype(std::declval<const QCPLegend&>().selectedItems()),
                             QList<QCPHandle<QCPLegendItem>>>);
