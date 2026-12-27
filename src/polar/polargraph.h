/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                            **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
**  This program is distributed in the hope that it will be useful,       **
**  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
**  GNU General Public License for more details.                          **
**                                                                        **
**  You should have received a copy of the GNU General Public License     **
**  along with this program.  If not, see http://www.gnu.org/licenses/.   **
**                                                                        **
****************************************************************************
**           Author: Emanuel Eichhammer                                   **
**  Website/Contact: https://www.qcustomplot.com/                         **
**             Date: 06.11.22                                             **
**          Version: 2.1.1                                                **
****************************************************************************/

#ifndef QCP_POLARGRAPH_H
#define QCP_POLARGRAPH_H

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../global.h"
#include "../handle-ops.h"
#include "../plottables/graph-data.h"
#include "../plottables/plottable1d.h"
#include "../scatterstyle.h"
#include "../selection.h"
#include "../vector2d.h"
#include "angularaxis.h"
#include "radialaxis.h"
#include <memory>
#include <utility>

class QCPCoordinateSystem;
class QCPDrawContext;

/*!
  A graph in a polar area, drawn in the polar system its two axes build: a data point is an angular
  coordinate and a radial value.

  The drawing is recorded once, in data space, and replayed through the area's frame: a rotation of
  the angular axis moves the recording, it does not record it again. What the recording does depend
  on is the radial range - a radial zoom re-records - and, for a non-periodic graph (\ref
  setPeriodic), the angular range, whose keys window the recorded data.

  Beyond the radial range the recording is clamped outside the rim (\ref QCPPolarArea::radius) and
  densified there, so a run that leaves the disc is hidden along the rim instead of being drawn as
  a chord through it. Below the radial range a point lands on the centre.
*/
class QCP_LIB_DECL QCPPolarGraph : public QCPPlottable1D<QCPGraphData>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPPolarGraph)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(bool periodic READ periodic WRITE setPeriodic NOTIFY periodicChanged)
    Q_PROPERTY(LineStyle lineStyle READ lineStyle WRITE setLineStyle NOTIFY lineStyleChanged)
    Q_PROPERTY(QCPScatterStyle scatterStyle READ scatterStyle WRITE setScatterStyle NOTIFY
                   scatterStyleChanged)
    /// \endcond

public:
    /*!
      Defines how the graph's line is represented visually in the plot. The line is drawn with the
      current pen of the graph (\ref setPen).
      \see setLineStyle
    */
    enum LineStyle
    {
        lsNone ///< data points are not connected with any lines (e.g. data only represented
               ///< with symbols according to the scatter style, see \ref setScatterStyle)
        ,
        lsLine ///< data points are connected by a straight line
    };
    Q_ENUM(LineStyle)

    template <typename T>
    using OpsFor = QCPPolarGraphOps<T>;

    explicit QCPPolarGraph(QCP::Capabilities required = QCP::Capabilities());
    //! Keys (angles) and values, as setData() takes them.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPPolarGraph(K&& keys, V&& values, bool alreadySorted = false)
        : QCPPolarGraph()
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)), alreadySorted);
    }

    //! What a worker thread sends data through (see QCPRowsFeed). Called on the plot's thread. It is not
    //! connected when the plottable is already removed.
    [[nodiscard]] QCPRowsFeed<QCPPolarGraph> feed();

    // getters:
    [[nodiscard]] bool periodic() const { return mPeriodic; }

    [[nodiscard]] qcp::HandleFor<QCPPolarAxisAngular> angularAxis() const;

    [[nodiscard]] qcp::HandleFor<QCPPolarAxisRadial> radialAxis() const;

    [[nodiscard]] LineStyle lineStyle() const { return mLineStyle; }

    [[nodiscard]] QCPScatterStyle scatterStyle() const { return mScatterStyle; }

    // setters:
    void setPeriodic(bool enabled);
    void setLineStyle(LineStyle ls);
    void setScatterStyle(const QCPScatterStyle& style);
    using QCPPlottable1D<QCPGraphData>::setData;
    void setData(std::vector<double> keys, std::vector<double> values,
                 bool alreadySorted = false);
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void setData(K&& keys, V&& values, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)), alreadySorted);
    }

    // non-property methods:
    using QCPPlottable1D<QCPGraphData>::addData;
    void addData(std::vector<double> keys, std::vector<double> values,
                 bool alreadySorted = false);
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void addData(K&& keys, V&& values, bool alreadySorted = false)
    {
        addData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)), alreadySorted);
    }
    void addData(double key, double value);
    void coordsToPixels(double key, double value, double& x, double& y) const;
    [[nodiscard]] const QPointF coordsToPixels(double key, double value) const;
    void pixelsToCoords(double x, double y, double& key, double& value) const;
    void pixelsToCoords(const QPointF& pixelPos, double& key, double& value) const;
    void rescaleAxes(const QCPFitOptions& options = { }) const;
    void rescaleKeyAxis(const QCPFitOptions& options = { }) const;
    void rescaleValueAxis(const QCPValueFitOptions& options = { }) const;

    [[nodiscard]] int followedColumns() const override { return 1; }
    [[nodiscard]] std::optional<QCP::Data> followedPoint(double key, int column,
                                                         bool interpolating) const override;
    [[nodiscard]] double selectTest(const QPointF& pos, bool onlySelectable,
                      QVariant* details = nullptr) const override;
    [[nodiscard]] QCPDataSelection selectTestRect(const QRectF& rect, bool onlySelectable) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                           const QCPRange& inKeyRange = QCPRange()) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;

    // introduced virtual methods:
    void draw(QCPDrawContext& context) const override;
    [[nodiscard]] quint64 dependencyRevision() const override;

signals:
    void periodicChanged(bool periodic);
    void lineStyleChanged(QCPPolarGraph::LineStyle lineStyle);
    void scatterStyleChanged(const QCPScatterStyle& scatterStyle);

protected:
    void doSetSystemRaw(QCPCoordinateSystem* system) override;
    // The rows the recording holds: 2.1's window (all of them for a periodic graph).
    [[nodiscard]] std::pair<Rows::const_iterator, Rows::const_iterator> window(const Rows& rows) const;
    [[nodiscard]] double visibleDistance(const QPointF& pos, const QCPTransform& frame) const;

    // property members:
    LineStyle mLineStyle;
    QCPScatterStyle mScatterStyle;
    bool mPeriodic;

    friend class TestPolar;
};

//! Sends data to a \ref QCPPolarGraph from any thread.
using QCPPolarGraphFeed = QCPRowsFeed<QCPPolarGraph>;

// The handle of QCPPolarGraph: what add<T>() returns for it.
template <typename T, typename Self>
class QCPPolarGraphOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPPolarGraphOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPPolarGraphOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    Ret setPeriodic(bool enabled)
    {
        return this->apply([&](T& o) { o.setPeriodic(enabled); });
    }

    Ret setLineStyle(QCPPolarGraph::LineStyle style)
    {
        return this->apply([&](T& o) { o.setLineStyle(style); });
    }

    Ret setScatterStyle(const QCPScatterStyle& style)
    {
        return this->apply([&](T& o) { o.setScatterStyle(style); });
    }

    Ret setAntialiasedFill(bool enabled)
    {
        return this->apply([&](T& o) { o.setAntialiasedFill(enabled); });
    }

    Ret setAntialiasedScatters(bool enabled)
    {
        return this->apply([&](T& o) { o.setAntialiasedScatters(enabled); });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    Ret setData(K&& keys, V&& values, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& o)
            { o.setData(std::forward<K>(keys), std::forward<V>(values), alreadySorted); });
    }
};

#endif // QCP_POLARGRAPH_H
