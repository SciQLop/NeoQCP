#ifndef QCP_INTERNALS_H
#define QCP_INTERNALS_H

#include "axis/axis-base.h"
#include "core.h"
#include "drawable.h"

namespace qcp
{
namespace detail
{
    /*!
      \internal

      The one door from the library's own code, and from its tests, to what the public classes keep
      private: the GPU layers behind a plot, the counters its recordings are keyed on, and what a
      recording holds. qcustomplot.h does not include it: any of this can change in any release.
    */
    struct Internals
    {
        [[nodiscard]] static QCPPlottableRhiLayer* plottableRhiLayer(QCustomPlot& plot,
                                                                     QCPLayer* layer)
        {
            return plot.plottableRhiLayer(layer);
        }

        [[nodiscard]] static QCPScatterRhiLayer* scatterRhiLayer(QCustomPlot& plot, QCPLayer* layer)
        {
            return plot.scatterRhiLayer(layer);
        }

        [[nodiscard]] static QCPGridRhiLayer* gridRhiLayer(QCustomPlot& plot)
        {
            return plot.gridRhiLayer();
        }

        [[nodiscard]] static QCPGridRhiLayer* gridRhiLayerIfExists(const QCustomPlot& plot)
        {
            return plot.gridRhiLayerIfExists();
        }

        [[nodiscard]] static bool gridLayerDraws(QCustomPlot& plot, const QCPAxis* axis)
        {
            return plot.gridLayerDraws(axis);
        }

        [[nodiscard]] static quint64 viewEpoch(const QCustomPlot& plot) { return plot.mViewEpoch; }

        [[nodiscard]] static quint64 itemsEpoch(const QCustomPlot& plot)
        {
            return plot.mItemsEpoch;
        }

        [[nodiscard]] static quint64 frameEpoch(const QCustomPlot& plot)
        {
            return plot.mFrameEpoch;
        }

        [[nodiscard]] static int fitCount(const QCPAxisBase& axis) { return axis.mFitCount; }

        [[nodiscard]] static int recordedCommandCount(const QCPDrawnCore& core)
        {
            return core.recordedCommandCount();
        }

        [[nodiscard]] static const QCPDrawList& recordedList(const QCPDrawnCore& core)
        {
            return core.recordedList();
        }

        [[nodiscard]] static const QCPDrawList& iconRecordedList(const QCPDrawnCore& core)
        {
            return core.iconRecordedList();
        }

        [[nodiscard]] static int recordedPolylinePointCount(const QCPDrawnCore& core)
        {
            return core.recordedPolylinePointCount();
        }

        [[nodiscard]] static int recordedPolylineNaNs(const QCPDrawnCore& core)
        {
            return core.recordedPolylineNaNs();
        }

        [[nodiscard]] static quint64 resolveRemapCount(const QCPDrawnCore& core)
        {
            return core.resolveRemapCount();
        }

        [[nodiscard]] static int rasterCount(const QCPDrawnCore& core) { return core.rasterCount(); }
    };
} // namespace detail
} // namespace qcp

#endif // QCP_INTERNALS_H
