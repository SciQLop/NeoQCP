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
#ifndef QCP_PLOTTABLE_ERRORBAR_H
#define QCP_PLOTTABLE_ERRORBAR_H

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../global.h"
#include "../painting/painter.h"
#include "plottable1d.h"

class QCPPainter;
class QCPAxis;

class QCP_LIB_DECL QCPErrorBarsData
{
public:
    QCPErrorBarsData();
    explicit QCPErrorBarsData(double error);
    QCPErrorBarsData(double errorMinus, double errorPlus);

    double errorMinus, errorPlus;
};

Q_DECLARE_TYPEINFO(QCPErrorBarsData, Q_PRIMITIVE_TYPE);


/*! \typedef QCPErrorBarsDataContainer

  Container for storing \ref QCPErrorBarsData points. It is a typedef for <tt>QVector<\ref
  QCPErrorBarsData></tt>.

  This is the container in which \ref QCPErrorBars holds its data. Unlike most other data
  containers for plottables, it is not based on \ref QCPDataContainer. This is because the error
  bars plottable is special in that it doesn't store its own key and value coordinate per error
  bar. It adopts the key and value from the plottable to which the error bars shall be applied
  (\ref QCPErrorBars::setDataPlottable). So the stored \ref QCPErrorBarsData doesn't need a
  sortable key, but merely an index (as \c QVector provides), which maps one-to-one to the indices
  of the other plottable's data.

  \see QCPErrorBarsData, QCPErrorBars::setData
*/
using QCPErrorBarsDataContainer = QVector<QCPErrorBarsData>;

class QCP_LIB_DECL QCPErrorBars : public QCPPlottable, public QCPPlottableInterface1D
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPErrorBars)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCPPlottable* dataPlottable READ dataPlottable WRITE setDataPlottableRaw NOTIFY
                   dataPlottableChanged)
    Q_PROPERTY(ErrorType errorType READ errorType WRITE setErrorType NOTIFY errorTypeChanged)
    Q_PROPERTY(
        double whiskerWidth READ whiskerWidth WRITE setWhiskerWidth NOTIFY whiskerWidthChanged)
    Q_PROPERTY(double symbolGap READ symbolGap WRITE setSymbolGap NOTIFY symbolGapChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPErrorBarsOps<T>;

    /*!
      Defines in which orientation the error bars shall appear. If your data needs both error
      dimensions, create two \ref QCPErrorBars with different \ref ErrorType.

      \see setErrorType
    */
    enum ErrorType
    {
        etKeyError ///< The errors are for the key dimension (bars appear parallel to the key axis)
        ,
        etValueError ///< The errors are for the value dimension (bars appear parallel to the value
                     ///< axis)
    };
    Q_ENUM(ErrorType)

    QCPErrorBars();
    //! The same error on both sides, as setData() takes it.
    template <QCPNumbersOnly E>
    explicit QCPErrorBars(const E& error) : QCPErrorBars()
    {
        setData(error);
    }
    //! One error per side, as setData() takes them.
    template <QCPNumbersOnly EM, QCPNumbersOnly EP>
    QCPErrorBars(const EM& errorMinus, const EP& errorPlus) : QCPErrorBars()
    {
        setData(errorMinus, errorPlus);
    }
    virtual ~QCPErrorBars() override;

    // getters:
    //! The data container. Handing it out gives the caller a mutable container, which it may edit
    //! in place: assume it did, as QCPDataContainer does for a mutable iterator, so the next
    //! recording is remade.
    [[nodiscard]] QSharedPointer<QCPErrorBarsDataContainer> data() const
    {
        ++mDataAccess;
        return mDataContainer;
    }

    [[nodiscard]] qcp::HandleFor<QCPPlottable> dataPlottable() const
    {
        return qcp::makeHandle<qcp::HandleFor<QCPPlottable>>(mDataPlottable);
    }

    [[nodiscard]] ErrorType errorType() const { return mErrorType; }

    [[nodiscard]] double whiskerWidth() const { return mWhiskerWidth; }

    [[nodiscard]] double symbolGap() const { return mSymbolGap; }

    // setters:
    void setData(QSharedPointer<QCPErrorBarsDataContainer> data);
    void setData(const QVector<double>& error);
    void setData(const QVector<double>& errorMinus, const QVector<double>& errorPlus);
    //! The range forms of the two setData() calls above: a std::vector, a span or a view, read once.
    template <QCPNumbersOnly E>
    void setData(const E& error)
    {
        setData(qcp::detail::toContainer<QVector<double>>(error));
    }
    template <QCPNumbersOnly EM, QCPNumbersOnly EP>
    void setData(const EM& errorMinus, const EP& errorPlus)
    {
        setData(qcp::detail::toContainer<QVector<double>>(errorMinus),
                qcp::detail::toContainer<QVector<double>>(errorPlus));
    }
    void setDataPlottable(const QCPHandle<QCPPlottable>& plottable);
    void setErrorType(ErrorType type);
    void setWhiskerWidth(double pixels);
    void setSymbolGap(double pixels);

    // non-property methods:
    void addData(const QVector<double>& error);
    void addData(const QVector<double>& errorMinus, const QVector<double>& errorPlus);
    void addData(double error);
    void addData(double errorMinus, double errorPlus);

    // virtual methods of 1d plottable interface:
    [[nodiscard]] virtual qsizetype dataCount() const override;
    [[nodiscard]] virtual double dataMainKey(qsizetype index) const override;
    [[nodiscard]] virtual double dataSortKey(qsizetype index) const override;
    [[nodiscard]] virtual double dataMainValue(qsizetype index) const override;
    [[nodiscard]] virtual QCPRange dataValueRange(qsizetype index) const override;
    [[nodiscard]] virtual QPointF dataPixelPosition(qsizetype index) const override;
    [[nodiscard]] virtual bool sortKeyIsMainKey() const override;
    [[nodiscard]] virtual QCPDataSelection selectTestRect(const QRectF& rect,
                                            bool onlySelectable) const override;
    [[nodiscard]] virtual qsizetype findBegin(double sortKey, bool expandedRange = true) const override;
    [[nodiscard]] virtual qsizetype findEnd(double sortKey, bool expandedRange = true) const override;

    // reimplemented virtual methods:
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;

    //! The error bars' own data: the container they are read from.
    [[nodiscard]] const void* dataSourceIdentity() const override;

    //! The bars depend on the plottable they are attached to: its identity, its data and its axes.
    [[nodiscard]] quint64 dependencyRevision() const override;

signals:
    void dataPlottableChanged(QCPPlottable* dataPlottable);
    void errorTypeChanged(QCPErrorBars::ErrorType errorType);
    void whiskerWidthChanged(double whiskerWidth);
    void symbolGapChanged(double symbolGap);

protected:
    virtual QCPPlottableInterface1D* doInterface1D() override { return this; }

    // property members:
    QSharedPointer<QCPErrorBarsDataContainer> mDataContainer;
    //! No colour of its own to take from the cycle: it draws its own palette or its own black.
    [[nodiscard]] int cycleSlots() const override { return 0; }

    //! How often data() handed the container out: a caller may have changed it in place.
    mutable quint64 mDataAccess = 0;
    //! What the Q_PROPERTY WRITE names: Qt's property system hands a pointer, the public setter
    //! takes a handle and refuses a dead one.
    void setDataPlottableRaw(QCPPlottable* plottable)
    {
        setDataPlottable(QCPHandle<QCPPlottable>(plottable));
    }

    QCPHandle<QCPPlottable> mDataPlottable;
    ErrorType mErrorType;
    double mWhiskerWidth;
    double mSymbolGap;

    //! The data plottable belongs to the plot it is leaving: add() cannot be a way round
    //! setDataPlottable()'s same-area check.
    void didLeavePlot() override { detachDataPlottable(); }

    // reimplemented virtual methods:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    void paintLegendIcon(QCPPainter* painter, const QRectF& rect) const;
    [[nodiscard]] virtual QCPRange getKeyRange(bool& foundRange,
                                 QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] virtual QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                   const QCPRange& inKeyRange = QCPRange()) const override;

    // non-virtual methods:
    //! Drops the data plottable and the dependents registration that came with it.
    void detachDataPlottable();
    void getErrorBarLines(QCPErrorBarsDataContainer::const_iterator it, QVector<QLineF>& backbones,
                          QVector<QLineF>& whiskers) const;
    void getVisibleDataBounds(QCPErrorBarsDataContainer::const_iterator& begin,
                              QCPErrorBarsDataContainer::const_iterator& end,
                              const QCPDataRange& rangeRestriction) const;
    [[nodiscard]] double pointDistance(const QPointF& pixelPoint,
                         QCPErrorBarsDataContainer::const_iterator& closestData) const;
    // helpers:
    void getDataSegments(QList<QCPDataRange>& selectedSegments,
                         QList<QCPDataRange>& unselectedSegments) const;
    void recordSegments(QCPDrawContext& context, const QList<QCPDataRange>& segments,
                        bool selected) const;
    void recordSegment(QCPDrawContext& context, const QCPDataRange& segment, const QPen& pen) const;
    [[nodiscard]] bool errorBarVisible(qsizetype index) const;
    [[nodiscard]] bool rectIntersectsLine(const QRectF& pixelRect, const QLineF& line) const;

    friend class QCustomPlot;
    friend class QCPLegend;
};

// The fluent handle of a QCPErrorBars; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPErrorBarsOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPErrorBarsOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPErrorBarsOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setData(QSharedPointer<QCPErrorBarsDataContainer> data)
    {
        return this->apply([&](T& o) { o.setData(std::move(data)); });
    }
    Ret setData(const QVector<double>& error)
    {
        return this->apply([&](T& o) { o.setData(error); });
    }
    Ret setData(const QVector<double>& errorMinus, const QVector<double>& errorPlus)
    {
        return this->apply([&](T& o) { o.setData(errorMinus, errorPlus); });
    }
    //! The range forms of the two setData() calls above: a std::vector, a span or a view, read once.
    template <QCPNumbersOnly E>
    Ret setData(const E& error)
    {
        return this->apply([&](T& o) { o.setData(error); });
    }
    template <QCPNumbersOnly EM, QCPNumbersOnly EP>
    Ret setData(const EM& errorMinus, const EP& errorPlus)
    {
        return this->apply([&](T& o) { o.setData(errorMinus, errorPlus); });
    }

    // The plottable whose points the bars belong to; a dead handle is refused with one misuse.
    template <typename P>
    Ret setDataPlottable(const QCPHandle<P>& plottable)
    {
        return this->apply(
            [&](T& o) { o.setDataPlottable(plottable); });
    }

    Ret setErrorType(QCPErrorBars::ErrorType type)
    {
        return this->apply([&](T& o) { o.setErrorType(type); });
    }

    Ret setWhiskerWidth(double pixels)
    {
        return this->apply([&](T& o) { o.setWhiskerWidth(pixels); });
    }

    Ret setSymbolGap(double pixels)
    {
        return this->apply([&](T& o) { o.setSymbolGap(pixels); });
    }
};

#endif // QCP_PLOTTABLE_ERRORBAR_H
