#ifndef QCP_FIT_OPTIONS_H
#define QCP_FIT_OPTIONS_H

#include <optional>

/*!
  What QCPAxisBase::rescale(), QCustomPlot::rescaleAxes() and QCPPolarArea::rescale() fit an axis to.
  \c rescale({ .margin = 0.1 }) leaves a tenth of the span on each side.
*/
struct QCPRescaleOptions
{
    //! Whether the hidden plottables are left out, as in the fit every replot makes.
    bool onlyVisible = true;
    //! The fraction of the span left blank on each side, for this call. Unset takes the axis' own
    //! rescaleMargin().
    std::optional<double> margin = std::nullopt;
};

//! How QCPPlottable::rescaleAxes() and rescaleKeyAxis() fit the axes to one plottable.
struct QCPFitOptions
{
    //! Whether the ranges may only grow, which keeps in view what they show already.
    bool onlyEnlarge = false;
};

//! How QCPPlottable::rescaleValueAxis() fits the value axis to one plottable.
struct QCPValueFitOptions
{
    //! Whether the range may only grow, which keeps in view what it shows already.
    bool onlyEnlarge = false;
    //! Whether only the data in the range of the key axis count.
    bool inKeyRange = false;
};

//! Which plottables QCPColorScale::rescaleDataRange() fits the colours to.
struct QCPColorFitOptions
{
    //! Whether the hidden ones are left out.
    bool onlyVisible = true;
};

#endif // QCP_FIT_OPTIONS_H
