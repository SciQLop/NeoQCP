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
/*! \file */
#ifndef QCP_PLOTTABLE_CURVE_H
#define QCP_PLOTTABLE_CURVE_H

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../drawable.h"
#include "../global.h"
#include "plottable-line.h"
#include "plottable1d.h"
#include "row-boxes.h"
#include <optional>

class QCPPainter;
class QCPAxis;

class QCP_LIB_DECL QCPCurveData
{
public:
    QCPCurveData();
    QCPCurveData(double t, double key, double value);

    [[nodiscard]] inline double sortKey() const { return t; }

    inline static QCPCurveData fromSortKey(double sortKey) { return QCPCurveData(sortKey, 0, 0); }

    [[nodiscard]] inline static bool sortKeyIsMainKey() { return false; }

    [[nodiscard]] inline double mainKey() const { return key; }

    [[nodiscard]] inline double mainValue() const { return value; }

    [[nodiscard]] inline QCPRange valueRange() const { return QCPRange(value, value); }

    double t, key, value;
};

Q_DECLARE_TYPEINFO(QCPCurveData, Q_PRIMITIVE_TYPE);


/*!
  A parametric curve: its points are ordered by \a t, which is not necessarily the key axis, so the
  line may double back and cross itself.

  The curve is one line component on \ref QCPLine: the whole curve is recorded once in data
  space as one polyline, so a pan translates the recording instead of walking the data again. The
  fill is one polygon of data positions (the replay rasterises it, which is what a self-crossing
  curve needs), and colour by scalar rides the shared coloured polyline.
*/
class QCP_LIB_DECL QCPCurve : public QCPPlottable1D<QCPCurveData, QCPLine>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPCurve)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCPScatterStyle scatterStyle READ scatterStyle WRITE setScatterStyle NOTIFY
                   scatterStyleChanged)
    Q_PROPERTY(int scatterSkip READ scatterSkip WRITE setScatterSkip NOTIFY scatterSkipChanged)
    Q_PROPERTY(
        QCPCurve::LineStyle lineStyle READ lineStyle WRITE setLineStyle NOTIFY lineStyleChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPCurveOps<T>;

    //! The shared line styles, so 2.x code naming QCPCurve::lsLine keeps compiling. A curve draws
    //! \ref lsLine or \ref lsNone; a step or an impulse style is refused through the misuse tier.
    using LineStyle = QCPLine::LineStyle;

    QCPCurve();
    //! T, keys and values, as setData() takes them.
    template <QCPNumbersOnly T, QCPNumberRange K, QCPNumbersOnly V>
    QCPCurve(T&& t, K&& keys, V&& values, bool alreadySorted = false) : QCPCurve()
    {
        setData(std::forward<T>(t), std::forward<K>(keys), std::forward<V>(values), alreadySorted);
    }
    //! Keys and values, as setData() takes them: a curve whose points follow the keys.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPCurve(K&& keys, V&& values) : QCPCurve()
    {
        setData(std::forward<K>(keys), std::forward<V>(values));
    }
    ~QCPCurve() override;

    //! What a worker thread sends data through (see QCPRowsFeed). Called on the plot's thread. It is not
    //! connected when the plottable is already removed.
    [[nodiscard]] QCPRowsFeed<QCPCurve> feed();

    // getters:
    [[nodiscard]] QCPScatterStyle scatterStyle() const { return component(0).scatterStyle; }

    // setters:
    using QCPPlottable1D<QCPCurveData, QCPLine>::setData;
    void setData(std::vector<double> t, std::vector<double> keys,
                 std::vector<double> values, bool alreadySorted = false);
    void setData(std::vector<double> keys, std::vector<double> values);
    //! The range forms of the two setData() calls above: a std::vector, a span or a view, read once.
    template <QCPNumbersOnly T = qcp::Doubles, QCPNumberRange K = qcp::Doubles,
              QCPNumbersOnly V = qcp::Doubles>
    void setData(T&& t, K&& keys, V&& values, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(std::forward<T>(t)),
                qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)), alreadySorted);
    }
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void setData(K&& keys, V&& values)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)));
    }
    //! An equal pen leaves the recording alone: the curve has one component.
    void setPen(const QPen& pen) override;

    // non-property methods:
    using QCPPlottable1D<QCPCurveData, QCPLine>::addData;
    void addData(std::vector<double> t, std::vector<double> keys, std::vector<double> values,
                 bool alreadySorted = false);

    template <QCPNumbersOnly T = qcp::Doubles, QCPNumberRange K = qcp::Doubles,
              QCPNumbersOnly V = qcp::Doubles>
    void addData(T&& t, K&& keys, V&& values, bool alreadySorted = false)
    {
        addData(qcp::toDoubles(std::forward<T>(t)),
                qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)), alreadySorted);
    }
    void addData(std::vector<double> keys, std::vector<double> values);
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void addData(K&& keys, V&& values)
    {
        addData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)));
    }
    void addData(double t, double key, double value);
    void addData(double key, double value);

    // reimplemented virtual methods:
    [[nodiscard]] int followedColumns() const override { return 1; }
    [[nodiscard]] std::optional<QCP::Data> followedPoint(double key, int column,
                                                         bool interpolating) const override;
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;

    [[nodiscard]] virtual QCPRange getKeyRange(bool& foundRange,
                                 QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] virtual QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                   const QCPRange& inKeyRange = QCPRange()) const override;

protected:
    // reimplemented virtual methods:
    //! One value per data point, in the order of the rows: the curve has no key window to colour.
    [[nodiscard]] std::optional<qsizetype> colorValueCount() const override;
    //! A plain line or none: a step or an impulse needs vertices the curve does not have.
    [[nodiscard]] bool acceptsLineStyle(LineStyle style) const override;
    [[nodiscard]] QString componentDefaultName(int index) const override;
    virtual void draw(QCPDrawContext& context) const override;
    virtual void drawLegendIcon(QCPDrawContext& icon) const override;

    // non-virtual methods:
    void recordFill(QCPDrawContext& context) const;
    void recordSegments(QCPDrawContext& context, const QList<QCPDataRange>& segments, bool selected,
                        bool coloured) const;
    void recordLine(QCPDrawContext& context, const QCPDataRange& range, const QPen& pen,
                    bool coloured) const;
    void recordMarkers(QCPDrawContext& context, const QCPDataRange& range,
                       const QCPScatterStyle& style, bool coloured) const;
    //! \a closest is set to the nearest data point.
    [[nodiscard]] double pointDistance(const QPointF& pixelPoint, qsizetype& closest) const;
    [[nodiscard]] qcp::NearestRow nearestRow(const QPointF& click) const;
    [[nodiscard]] qcp::NearestRow nearestMappedRow(const QPointF& click) const;
    //! The boxes of the rows as they are, made again after a change.
    [[nodiscard]] const qcp::RowBoxes& rowBoxes() const;
    //! The graph's rule: data of another size clears the colour values and leaves the rect's scale.
    void rowsChanged() override;

    friend class QCustomPlot;
    friend class QCPLegend;

private:
    struct BoxesOfRows
    {
        quint64 revision; //!< of the rows they were made of
        qcp::RowBoxes boxes;
    };
    mutable std::optional<BoxesOfRows> mRowBoxes;

    [[nodiscard]] bool showsColorScale() const override;
    [[nodiscard]] double nextT() const;
};

//! Sends data to a \ref QCPCurve from any thread.
using QCPCurveFeed = QCPRowsFeed<QCPCurve>;
Q_DECLARE_METATYPE(QCPCurve::LineStyle)

// The fluent handle of a curve; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPCurveOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPCurveOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPCurveOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;



    //! The range forms of the two setData() calls above: a std::vector, a span or a view, read once.
    template <QCPNumbersOnly T0 = qcp::Doubles, QCPNumberRange K = qcp::Doubles,
              QCPNumbersOnly V = qcp::Doubles>
    Ret setData(T0&& t, K&& keys, V&& values, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& p)
            {
                p.setData(std::forward<T0>(t), std::forward<K>(keys), std::forward<V>(values),
                          alreadySorted);
            });
    }
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    Ret setData(K&& keys, V&& values)
    {
        return this->apply([&](T& p)
                           { p.setData(std::forward<K>(keys), std::forward<V>(values)); });
    }

    Ret setScatterStyle(const QCPScatterStyle& style)
    {
        return this->apply([&](T& p) { p.setScatterStyle(style); });
    }

    Ret setScatterSkip(int skip)
    {
        return this->apply([&](T& p) { p.setScatterSkip(skip); });
    }

    Ret setLineStyle(QCPCurve::LineStyle style)
    {
        return this->apply([&](T& p) { p.setLineStyle(style); });
    }
};

#endif // QCP_PLOTTABLE_CURVE_H
