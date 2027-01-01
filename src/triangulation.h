#pragma once
#include "global.h"
#include <QPointF>
#include <array>
#include <span>
#include <vector>

/*!
  The Delaunay triangulation of \a points: three indices for each triangle, all turning the same way. A point at
  the place of an earlier one is in no triangle, and neither is one that is not finite. Points that all lie on one
  line give no triangle.
*/
[[nodiscard]] QCP_LIB_DECL std::vector<std::array<int, 3>> qcpDelaunay(std::span<const QPointF> points);
