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
#ifndef QCP_PLOTTABLE_BARS_H
#define QCP_PLOTTABLE_BARS_H

#include "../teardown.h"
#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../datacontainer.h"
#include "../drawable.h"
#include "../global.h"
#include "../plottables/plottable1d.h"

class QCPPainter;
class QCPAxis;
class QCPBars;

class QCP_LIB_DECL QCPBarsGroup : public QObject, public QCPTeardown
{
    Q_OBJECT
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(
        SpacingType spacingType READ spacingType WRITE setSpacingType NOTIFY spacingTypeChanged)
    Q_PROPERTY(double spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPBarsGroupOps<T>;

    /*!
      Defines the ways the spacing between bars in the group can be specified. Thus it defines what
      the number passed to \ref setSpacing actually means.

      \see setSpacingType, setSpacing
    */
    enum SpacingType
    {
        stAbsolute ///< Bar spacing is in absolute pixels
        ,
        stAxisRectRatio ///< Bar spacing is given by a fraction of the axis rect size
        ,
        stPlotCoords ///< Bar spacing is in key coordinates and thus scales with the key axis range
    };
    Q_ENUM(SpacingType)

    explicit QCPBarsGroup(QCustomPlot* parentPlot);
    virtual ~QCPBarsGroup();

    // getters:
    //! The plot this group belongs to, for the report beginTeardown makes.
    [[nodiscard]] QCustomPlot* teardownPlot() const override { return mParentPlot; }

    [[nodiscard]] SpacingType spacingType() const { return mSpacingType; }

    [[nodiscard]] double spacing() const { return mSpacing; }

    // setters:
    void setSpacingType(SpacingType spacingType);
    void setSpacing(double spacing);

    // non-virtual methods:
    //! Out of line: QCPBars is only forward-declared above this class.
    [[nodiscard]] QList<QCPBarsOps<QCPBars>> bars() const;

    [[nodiscard]] QCPBarsOps<QCPBars> bars(int index) const;

    [[nodiscard]] int size() const { return mBars.size(); }

    [[nodiscard]] bool isEmpty() const { return mBars.isEmpty(); }

    void clear();

    //! False for a dead handle: a member that is gone is in no group.
    [[nodiscard]] bool contains(const QCPHandle<QCPBars>& bars) const
    {
        return mBars.contains(bars.get());
    }

    /*!
      Bumped by every change to the group's composition or spacing, and by a member's width: a
      member's recording is stale when the group moves it.
    */
    [[nodiscard]] quint64 revision() const { return mRevision; }

    //! Bumps \ref revision(): a member changed something the others are positioned by.
    void bumpRevision() { ++mRevision; }

    void append(const QCPHandle<QCPBars>& bars);
    void insert(int i, const QCPHandle<QCPBars>& bars);
    void remove(const QCPHandle<QCPBars>& bars);

signals:
    void spacingTypeChanged(QCPBarsGroup::SpacingType spacingType);
    void spacingChanged(double spacing);

protected:
    // non-property members:
    QCustomPlot* mParentPlot;
    SpacingType mSpacingType;
    double mSpacing;
    QList<QCPBars*> mBars;
    quint64 mRevision = 0;

    // non-virtual methods:
    void registerBars(QCPBars* bars);
    void unregisterBars(QCPBars* bars);

    // virtual methods:
    [[nodiscard]] double keyPixelOffset(const QCPBars* bars, double keyCoord);
    [[nodiscard]] double getPixelSpacing(const QCPBars* bars, double keyCoord);

private:
    Q_DISABLE_COPY_MOVE(QCPBarsGroup)

    //! Takes the group out of its plot without freeing it: retired, emptied, out of the plot's
    //! parent. removeObject() retires the result.
    [[nodiscard]] std::unique_ptr<QCPBarsGroup> takeGroup();

    friend class QCPBars;
    friend void qcp::detail::removeObject(QCPBarsGroup& group); // takeGroup()
};

class QCP_LIB_DECL QCPBarsData
{
public:
    QCPBarsData();
    QCPBarsData(double key, double value);

    [[nodiscard]] inline double sortKey() const { return key; }

    inline static QCPBarsData fromSortKey(double sortKey) { return QCPBarsData(sortKey, 0); }

    inline static bool sortKeyIsMainKey() { return true; }

    [[nodiscard]] inline double mainKey() const { return key; }

    [[nodiscard]] inline double mainValue() const { return value; }

    [[nodiscard]] inline QCPRange valueRange() const
    {
        return QCPRange(value, value);
    } // note that bar base value isn't held in each QCPBarsData and thus can't/shouldn't be
      // returned here

    double key, value;
};

Q_DECLARE_TYPEINFO(QCPBarsData, Q_PRIMITIVE_TYPE);


/*! \typedef QCPBarsDataContainer

  Container for storing \ref QCPBarsData points. The data is stored sorted by \a key.

  This template instantiation is the container in which QCPBars holds its data. For details about
  the generic container, see the documentation of the class template \ref QCPDataContainer.

  \see QCPBarsData, QCPBars::setData
*/
using QCPBarsDataContainer = QCPDataContainer<QCPBarsData>;

class QCP_LIB_DECL QCPBars : public QCPPlottable1D<QCPBarsData>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPBars)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(double width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(WidthType widthType READ widthType WRITE setWidthType NOTIFY widthTypeChanged)
    Q_PROPERTY(QCPBarsGroup* barsGroup READ barsGroup WRITE setBarsGroupRaw NOTIFY
                   barsGroupChanged)
    Q_PROPERTY(double baseValue READ baseValue WRITE setBaseValue NOTIFY baseValueChanged)
    Q_PROPERTY(double stackingGap READ stackingGap WRITE setStackingGap NOTIFY stackingGapChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPBarsOps<T>;

    /*!
      Defines the ways the width of the bar can be specified. Thus it defines what the number passed
      to \ref setWidth actually means.

      \see setWidthType, setWidth
    */
    enum WidthType
    {
        wtAbsolute ///< Bar width is in absolute pixels
        ,
        wtAxisRectRatio ///< Bar width is given by a fraction of the axis rect size
        ,
        wtPlotCoords ///< Bar width is in key coordinates and thus scales with the key axis range
    };
    Q_ENUM(WidthType)

    QCPBars();
    //! Keys and values, as setData() takes them: one bar per pair.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPBars(const K& keys, const V& values, bool alreadySorted = false) : QCPBars()
    {
        setData(keys, values, alreadySorted);
    }
    virtual ~QCPBars() override;

    // getters:
    [[nodiscard]] double width() const { return mWidth; }

    [[nodiscard]] WidthType widthType() const { return mWidthType; }

    [[nodiscard]] QCPBarsGroupOps<QCPBarsGroup> barsGroup() const;

    [[nodiscard]] double baseValue() const { return mBaseValue; }

    [[nodiscard]] double stackingGap() const { return mStackingGap; }

    [[nodiscard]] QCPBarsOps<QCPBars> barBelow() const;

    [[nodiscard]] QCPBarsOps<QCPBars> barAbove() const;

    [[nodiscard]] QSharedPointer<QCPBarsDataContainer> data() const { return mDataContainer; }

    // setters:
    void setData(QSharedPointer<QCPBarsDataContainer> data);
    void setData(const QVector<double>& keys, const QVector<double>& values,
                 bool alreadySorted = false);
    //! The range form of setData(): a std::vector, a span or a view, read once.
    template <QCPNumberRange K, QCPNumbersOnly V>
    void setData(const K& keys, const V& values, bool alreadySorted = false)
    {
        setData(qcp::detail::toContainer<QVector<double>>(keys),
                qcp::detail::toContainer<QVector<double>>(values), alreadySorted);
    }
    void setWidth(double width);
    void setWidthType(WidthType widthType);
    //! A dead group handle is one misuse report and no change; a null one leaves the group.
    void setBarsGroup(const QCPHandle<QCPBarsGroup>& barsGroup);
    void setBaseValue(double baseValue);
    void setStackingGap(double pixels);

    // non-property methods:
    void addData(const QVector<double>& keys, const QVector<double>& values,
                 bool alreadySorted = false);
    void addData(double key, double value);
    void moveBelow(const QCPHandle<QCPBars>& bars);
    void moveAbove(const QCPHandle<QCPBars>& bars);

    // reimplemented virtual methods:
    [[nodiscard]] virtual QCPDataSelection selectTestRect(const QRectF& rect,
                                            bool onlySelectable) const override;
    [[nodiscard]] virtual QCPRange getKeyRange(bool& foundRange,
                                 QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] virtual QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                   const QCPRange& inKeyRange = QCPRange()) const override;
    //! Bars stand on their base value: no margin below a positive chart, none above a negative one.
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override
    {
        return side == QCPDrawnSide::Value ? QVector<double>{mBaseValue} : QVector<double>{};
    }
    [[nodiscard]] virtual QPointF dataPixelPosition(int index) const override;

    //! The recording's key: this bar's data, the bar it is stacked on, and its group.
    [[nodiscard]] quint64 dependencyRevision() const override;

signals:
    void widthChanged(double width);
    void widthTypeChanged(QCPBars::WidthType widthType);
    void barsGroupChanged(QCPBarsGroup* barsGroup);
    void baseValueChanged(double baseValue);
    void stackingGapChanged(double stackingGap);

protected:
    // property members:
    double mWidth;
    WidthType mWidthType;
    QCPBarsGroup* mBarsGroup;
    double mBaseValue;
    double mStackingGap;
    QPointer<QCPBars> mBarBelow, mBarAbove;

    // reimplemented virtual methods:
    void systemWillChange(QCPCoordinateSystem* next) override;
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;

    // non-virtual methods:
    void moveRelativeTo(QCPBars* bars, bool above);
    void recordSegments(QCPDrawContext& context, const QList<QCPDataRange>& segments,
                        bool selected) const;
    void recordBar(QCPDrawContext& context, double key, double value, const QPen& pen,
                   const QBrush& brush) const;
    //! Whether this bar's geometry is only expressible in pixels, and so reads the transform.
    [[nodiscard]] bool hasPixelGeometry() const;
    void getVisibleDataBounds(QCPBarsDataContainer::const_iterator& begin,
                              QCPBarsDataContainer::const_iterator& end) const;
    [[nodiscard]] QRectF getBarRect(double key, double value) const;
    void getPixelWidth(double key, double& lower, double& upper) const;
    [[nodiscard]] double getStackedBaseValue(double key, bool positive) const;
    static void connectBars(QCPBars* lower, QCPBars* upper);
    //! Tells the group a member moved something the others are positioned by.
    void notifyGroupRevision();

private:
    // K8: the per-bar paths inside a group and the error bars read the stack raw.
    [[nodiscard]] QCPBarsGroup* barsGroupRaw() const { return mBarsGroup; }
    //! What the Q_PROPERTY WRITE names: Qt's property system hands a pointer, the public setter
    //! takes a handle and refuses a dead one.
    void setBarsGroupRaw(QCPBarsGroup* barsGroup)
    {
        setBarsGroup(QCPHandle<QCPBarsGroup>(barsGroup));
    }
    [[nodiscard]] QCPBars* barBelowRaw() const { return mBarBelow.data(); }
    [[nodiscard]] QCPBars* barAboveRaw() const { return mBarAbove.data(); }

    friend class QCPErrorBars;
    friend class QCustomPlot;
    friend class QCPLegend;
    friend class QCPBarsGroup;
};

// The fluent handle of a bar plottable; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPBarsOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPBarsOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPBarsOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setData(QSharedPointer<QCPBarsDataContainer> data)
    {
        return this->apply([&](T& p) { p.setData(std::move(data)); });
    }
    Ret setData(const QVector<double>& keys, const QVector<double>& values, bool alreadySorted = false)
    {
        return this->apply([&](T& p) { p.setData(keys, values, alreadySorted); });
    }
    //! The range form of setData(): a std::vector, a span or a view, read once.
    template <QCPNumberRange K, QCPNumbersOnly V>
    Ret setData(const K& keys, const V& values, bool alreadySorted = false)
    {
        return this->apply([&](T& p) { p.setData(keys, values, alreadySorted); });
    }
    Ret setWidth(double width)
    {
        return this->apply([&](T& p) { p.setWidth(width); });
    }
    Ret setWidthType(QCPBars::WidthType type)
    {
        return this->apply([&](T& p) { p.setWidthType(type); });
    }
    Ret setBaseValue(double baseValue)
    {
        return this->apply([&](T& p) { p.setBaseValue(baseValue); });
    }
    Ret setStackingGap(double pixels)
    {
        return this->apply([&](T& p) { p.setStackingGap(pixels); });
    }
    //! Chains \ref QCPBars::moveAbove.
    Ret moveAbove(const QCPHandle<QCPBars>& bars)
    {
        return this->apply([&](T& p) { p.moveAbove(bars); });
    }
    //! Chains \ref QCPBars::moveBelow.
    Ret moveBelow(const QCPHandle<QCPBars>& bars)
    {
        return this->apply([&](T& p) { p.moveBelow(bars); });
    }

    // A dead group handle is refused with one misuse; use with() and a null group to ungroup.
    Ret setBarsGroup(const QCPHandle<QCPBarsGroup>& group)
    {
        return this->apply([&](T& p) { p.setBarsGroup(group); });
    }
};

// The handle of a bars group: created by QCustomPlot::add<QCPBarsGroup>(), owned by the plot.
template <typename T, typename Self>
class QCPBarsGroupOps : public QCPObjectOps<T, qcp::OpsRet<Self, QCPBarsGroupOps<T>>>
{
    using Base = QCPObjectOps<T, qcp::OpsRet<Self, QCPBarsGroupOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setSpacingType(QCPBarsGroup::SpacingType type)
    {
        return this->apply([&](T& p) { p.setSpacingType(type); });
    }
    Ret setSpacing(double spacing)
    {
        return this->apply([&](T& p) { p.setSpacing(spacing); });
    }
};

#endif // QCP_PLOTTABLE_BARS_H
