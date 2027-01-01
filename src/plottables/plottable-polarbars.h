/***************************************************************************
**                                                                        **
**  NeoQCP                                                                **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
****************************************************************************/

#pragma once

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../data-adapters.h"
#include "../global.h"
#include "../handle-ops.h"
#include "../plottables/plottable1d.h"

#include <QBrush>
#include <QPen>
#include <QPolygonF>
#include <QString>
#include <optional>
#include <utility>
#include <vector>

class QCPPolarArea;
class QCPPolarAxisAngular;
class QCPPolarAxisRadial;

class QCP_LIB_DECL QCPPolarBarsData
{
public:
    QCPPolarBarsData();
    QCPPolarBarsData(double angle, double radius, double width, double base);

    [[nodiscard]] inline double sortKey() const { return angle; }
    [[nodiscard]] inline static QCPPolarBarsData fromSortKey(double sortKey)
    {
        return QCPPolarBarsData(sortKey, 0, 0, 0);
    }
    [[nodiscard]] inline static bool sortKeyIsMainKey() { return true; }
    [[nodiscard]] inline double mainKey() const { return angle; }
    [[nodiscard]] inline double mainValue() const { return radius; }
    [[nodiscard]] inline QCPRange valueRange() const
    {
        return QCPRange(qMin(radius, base), qMax(radius, base));
    }

    double angle, radius, width, base;
};

Q_DECLARE_TYPEINFO(QCPPolarBarsData, Q_PRIMITIVE_TYPE);

/*!
  How a polar area makes bars: the angular width of every wedge, in angular axis units, its radial
  base, an optional pen and brush, and the name shown in the legend.
*/
struct QCP_LIB_DECL QCPPolarBarOptions
{
    double width = 0.3;
    double base = 0.0;
    QString name = { };
    std::optional<QPen> pen = std::nullopt;
    std::optional<QBrush> brush = std::nullopt;
};

/*!
  Bars in a polar area: one wedge per row, between its radial \c base and \c radius and across
  \c width angular axis units around \c angle. A wedge whose width covers the whole turn is a ring.
  The arcs are recorded as polygons in data coordinates, with a vertex at least every two degrees,
  so the polar transform bends them and a pan or a rotation keeps the recording.
*/
class QCP_LIB_DECL QCPPolarBars : public QCPPlottable1D<QCPPolarBarsData>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPPolarBars)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(double explode READ explode WRITE setExplode NOTIFY explodeChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPPolarBarsOps<T>;

    QCPPolarBars();
    ~QCPPolarBars() override;

    [[nodiscard]] QCPRowsFeed<QCPPolarBars> feed();

    //! How far each wedge is moved outward, along its own angle, in units of the radial axis. A full ring stays.
    [[nodiscard]] double explode() const { return mExplode; }
    void setExplode(double distance);
    [[nodiscard]] QCPHandle<QCPPolarAxisAngular> angularAxis() const;
    [[nodiscard]] QCPHandle<QCPPolarAxisRadial> radialAxis() const;

    using QCPPlottable1D<QCPPolarBarsData>::setData;
    using QCPPlottable1D<QCPPolarBarsData>::addData;
    void setData(std::vector<double> angles, std::vector<double> radii, std::vector<double> widths,
                 std::vector<double> bases, bool alreadySorted = false);

    template <QCPNumberRange A = qcp::Doubles, QCPNumbersOnly R = qcp::Doubles,
              QCPNumbersOnly W = qcp::Doubles, QCPNumbersOnly B = qcp::Doubles>
    void setData(A&& angles, R&& radii, W&& widths, B&& bases, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(std::forward<A>(angles)),
                qcp::toDoubles(std::forward<R>(radii)),
                qcp::toDoubles(std::forward<W>(widths)),
                qcp::toDoubles(std::forward<B>(bases)), alreadySorted);
    }
    void addData(std::vector<double> angles, std::vector<double> radii, std::vector<double> widths,
                 std::vector<double> bases, bool alreadySorted = false);

    template <QCPNumberRange A = qcp::Doubles, QCPNumbersOnly R = qcp::Doubles,
              QCPNumbersOnly W = qcp::Doubles, QCPNumbersOnly B = qcp::Doubles>
    void addData(A&& angles, R&& radii, W&& widths, B&& bases, bool alreadySorted = false)
    {
        addData(qcp::toDoubles(std::forward<A>(angles)),
                qcp::toDoubles(std::forward<R>(radii)),
                qcp::toDoubles(std::forward<W>(widths)),
                qcp::toDoubles(std::forward<B>(bases)), alreadySorted);
    }
    void addData(double angle, double radius, double width, double base);

    [[nodiscard]] QCPDataSelection selectTestRect(const QRectF& rect,
                                                  bool onlySelectable) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                                       QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange,
                                         QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;

signals:
    void explodeChanged(double distance);

protected:
    [[nodiscard]] quint64 dependencyRevision() const override;
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;

private:
    friend class TestPolarBars;
    double mExplode = 0.0;
};

using QCPPolarBarsFeed = QCPRowsFeed<QCPPolarBars>;

template <typename T, typename Self>
class QCPPolarBarsOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPPolarBarsOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPPolarBarsOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    Ret setExplode(double distance)
    {
        return this->apply([&](T& p) { p.setExplode(distance); });
    }

    template <QCPNumberRange A = qcp::Doubles, QCPNumbersOnly R = qcp::Doubles,
              QCPNumbersOnly W = qcp::Doubles, QCPNumbersOnly B = qcp::Doubles>
    Ret setData(A&& angles, R&& radii, W&& widths, B&& bases, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& p)
            {
                p.setData(std::forward<A>(angles), std::forward<R>(radii), std::forward<W>(widths),
                          std::forward<B>(bases), alreadySorted);
            });
    }
};
