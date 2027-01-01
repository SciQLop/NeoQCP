#pragma once
#include "../global.h"
#include <optional>
#include <vector>

namespace qcp::stats
{
//! A density on a grid; z holds the values of one x after the other. Empty when there is none.
struct Density2D
{
    std::vector<double> x, y, z;
};

/*!
  Gaussian kernel density of the finite points (\a x, \a y), on \a cells places each way that reach three widths of
  the Gaussian past the points. The Gaussian has the covariance of the points times \a bandwidth squared, as in
  scipy's gaussian_kde; unset is Scott's rule.
*/
[[nodiscard]] QCP_LIB_DECL Density2D density2D(const std::vector<double>& x, const std::vector<double>& y,
                                               std::optional<double> bandwidth, int cells);
} // namespace qcp::stats
