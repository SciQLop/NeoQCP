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
#ifndef QCP_PLOTTABLE_FINANCIAL_H
#define QCP_PLOTTABLE_FINANCIAL_H

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../coords.h"
#include "../global.h"
#include "../painting/painter.h"
#include "../plottables/plottable1d.h"

class QCPPainter;
class QCPAxis;

class QCP_LIB_DECL QCPFinancialData
{
public:
    [[nodiscard]] inline double sortKey() const { return key; }

    [[nodiscard]] inline static QCPFinancialData fromSortKey(double sortKey)
    {
        return QCPFinancialData { .key = sortKey };
    }

    [[nodiscard]] inline static bool sortKeyIsMainKey() { return true; }

    [[nodiscard]] inline double mainKey() const { return key; }

    [[nodiscard]] inline double mainValue() const { return open; }

    [[nodiscard]] inline QCPRange valueRange() const
    {
        return QCPRange(low, high);
    } // open and close must lie between low and high, so we don't need to check them

    double key = 0, open = 0, high = 0, low = 0, close = 0;
};

Q_DECLARE_TYPEINFO(QCPFinancialData, Q_PRIMITIVE_TYPE);

class QCP_LIB_DECL QCPFinancial : public QCPPlottable1D<QCPFinancialData>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPFinancial)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(ChartStyle chartStyle READ chartStyle WRITE setChartStyle NOTIFY chartStyleChanged)
    Q_PROPERTY(QCP::Length width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(bool twoColored READ twoColored WRITE setTwoColored NOTIFY twoColoredChanged)
    Q_PROPERTY(
        QBrush brushPositive READ brushPositive WRITE setBrushPositive NOTIFY brushPositiveChanged)
    Q_PROPERTY(
        QBrush brushNegative READ brushNegative WRITE setBrushNegative NOTIFY brushNegativeChanged)
    Q_PROPERTY(QPen penPositive READ penPositive WRITE setPenPositive NOTIFY penPositiveChanged)
    Q_PROPERTY(QPen penNegative READ penNegative WRITE setPenNegative NOTIFY penNegativeChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPFinancialOps<T>;

    /*!
      Defines the possible representations of OHLC data in the plot.

      \see setChartStyle
    */
    enum ChartStyle
    {
        csOhlc ///< Open-High-Low-Close bar representation
        ,
        csCandlestick ///< Candlestick representation
    };
    Q_ENUM(ChartStyle)

    QCPFinancial();
    //! Keys, open, high, low and close, as setData() takes them: one candle per key.
    template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L,
              QCPNumbersOnly C>
    QCPFinancial(const K& keys, const O& open, const H& high, const L& low, const C& close,
                 bool alreadySorted = false)
        : QCPFinancial()
    {
        setData(keys, open, high, low, close, alreadySorted);
    }
    virtual ~QCPFinancial() override;

    //! What a worker thread sends data through (see QCPRowsFeed). Called on the plot's thread. It is not
    //! connected when the plottable is already removed.
    [[nodiscard]] QCPRowsFeed<QCPFinancial> feed();

    // getters:
    [[nodiscard]] ChartStyle chartStyle() const { return mChartStyle; }

    [[nodiscard]] QCP::Length width() const;

    [[nodiscard]] bool twoColored() const { return mTwoColored; }

    [[nodiscard]] QBrush brushPositive() const { return mBrushPositive; }

    [[nodiscard]] QBrush brushNegative() const { return mBrushNegative; }

    [[nodiscard]] QPen penPositive() const { return mPenPositive; }

    [[nodiscard]] QPen penNegative() const { return mPenNegative; }

    // setters:
    using QCPPlottable1D<QCPFinancialData>::setData;
    void setData(const QVector<double>& keys, const QVector<double>& open,
                 const QVector<double>& high, const QVector<double>& low,
                 const QVector<double>& close, bool alreadySorted = false);
    //! The range form of setData(): std::vectors, spans or views, read once.
    template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L,
              QCPNumbersOnly C>
    void setData(const K& keys, const O& open, const H& high, const L& low, const C& close,
                 bool alreadySorted = false)
    {
        setData(qcp::detail::toContainer<QVector<double>>(keys),
                qcp::detail::toContainer<QVector<double>>(open),
                qcp::detail::toContainer<QVector<double>>(high),
                qcp::detail::toContainer<QVector<double>>(low),
                qcp::detail::toContainer<QVector<double>>(close), alreadySorted);
    }
    void setChartStyle(ChartStyle style);
    void setWidth(const QCP::Length& width);
    void setTwoColored(bool twoColored);
    void setBrushPositive(const QBrush& brush);
    void setBrushNegative(const QBrush& brush);
    void setPenPositive(const QPen& pen);
    void setPenNegative(const QPen& pen);

    // non-property methods:
    using QCPPlottable1D<QCPFinancialData>::addData;
    void addData(const QVector<double>& keys, const QVector<double>& open,
                 const QVector<double>& high, const QVector<double>& low,
                 const QVector<double>& close, bool alreadySorted = false);
    template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L,
              QCPNumbersOnly C>
    void addData(const K& keys, const O& open, const H& high, const L& low, const C& close,
                 bool alreadySorted = false)
    {
        addData(qcp::detail::toContainer<QVector<double>>(keys),
                qcp::detail::toContainer<QVector<double>>(open),
                qcp::detail::toContainer<QVector<double>>(high),
                qcp::detail::toContainer<QVector<double>>(low),
                qcp::detail::toContainer<QVector<double>>(close), alreadySorted);
    }
    void addData(const QCPFinancialData& data);

    // reimplemented virtual methods:
    [[nodiscard]] virtual QCPDataSelection selectTestRect(const QRectF& rect,
                                            bool onlySelectable) const override;
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;
    [[nodiscard]] virtual QCPRange getKeyRange(bool& foundRange,
                                 QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] virtual QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                   const QCPRange& inKeyRange = QCPRange()) const override;

    // static methods:
    [[nodiscard]] static QVector<QCPFinancialData> timeSeriesToOhlc(const QVector<double>& time,
                                                      const QVector<double>& value,
                                                      double timeBinSize, double timeBinOffset = 0);

signals:
    void chartStyleChanged(QCPFinancial::ChartStyle chartStyle);
    void widthChanged(QCP::Length width);
    void twoColoredChanged(bool twoColored);
    void brushPositiveChanged(const QBrush& brushPositive);
    void brushNegativeChanged(const QBrush& brushNegative);
    void penPositiveChanged(const QPen& penPositive);
    void penNegativeChanged(const QPen& penNegative);

protected:
    // property members:
    ChartStyle mChartStyle;
    //! No colour of its own to take from the cycle: it draws its own palette or its own black.
    [[nodiscard]] int cycleSlots() const override { return 0; }

    enum class WidthKind
    {
        Absolute,
        AxisRectRatio,
        PlotCoords
    };
    double mWidth;
    WidthKind mWidthKind;
    bool mTwoColored;
    QBrush mBrushPositive, mBrushNegative;
    QPen mPenPositive, mPenNegative;

    // reimplemented virtual methods:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    [[nodiscard]] bool legendIconAntialiased() const override { return false; }

    // non-virtual methods:
    void recordSegment(QCPDrawContext& context, const QCPDataRange& segment, bool selected) const;
    [[nodiscard]] double getPixelWidth(double key, double keyPixel) const;
    //! Both test the rows \a visible, and set \a closest to the nearest one.
    [[nodiscard]] double ohlcSelectTest(const QPointF& pos, const Rows& rows,
                                        const QCPDataRange& visible, qsizetype& closest) const;
    [[nodiscard]] double candlestickSelectTest(const QPointF& pos, const Rows& rows,
                                               const QCPDataRange& visible, qsizetype& closest) const;
    [[nodiscard]] QCPDataRange visibleRows(const Rows& rows) const;
    //! The rows whose shape reaches into \a keys.
    [[nodiscard]] QCPDataRange rowsReaching(const Rows& rows, const QCPRange& keys) const;
    [[nodiscard]] QRectF selectionHitBox(const QCPFinancialData& candle) const;

    friend class QCustomPlot;
    friend class QCPLegend;

private:
    void followTheme(const QCPTheme& theme) override;
};

//! Sends data to a \ref QCPFinancial from any thread.
using QCPFinancialFeed = QCPRowsFeed<QCPFinancial>;

// The fluent handle of a financial plottable; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPFinancialOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPFinancialOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPFinancialOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setData(const QVector<double>& keys, const QVector<double>& open, const QVector<double>& high,
            const QVector<double>& low, const QVector<double>& close, bool alreadySorted = false)
    {
        return this->apply([&](T& p) { p.setData(keys, open, high, low, close, alreadySorted); });
    }
    //! The range form of setData(): std::vectors, spans or views, read once.
    template <QCPNumberRange K, QCPNumbersOnly O, QCPNumbersOnly H, QCPNumbersOnly L,
              QCPNumbersOnly C>
    Ret setData(const K& keys, const O& open, const H& high, const L& low, const C& close,
                bool alreadySorted = false)
    {
        return this->apply([&](T& p) { p.setData(keys, open, high, low, close, alreadySorted); });
    }
    Ret setChartStyle(QCPFinancial::ChartStyle style)
    {
        return this->apply([&](T& p) { p.setChartStyle(style); });
    }
    Ret setWidth(const QCP::Length& width)
    {
        return this->apply([&](T& p) { p.setWidth(width); });
    }
    Ret setTwoColored(bool twoColored)
    {
        return this->apply([&](T& p) { p.setTwoColored(twoColored); });
    }
    Ret setBrushPositive(const QBrush& brush)
    {
        return this->apply([&](T& p) { p.setBrushPositive(brush); });
    }
    Ret setBrushNegative(const QBrush& brush)
    {
        return this->apply([&](T& p) { p.setBrushNegative(brush); });
    }
    Ret setPenPositive(const QPen& pen)
    {
        return this->apply([&](T& p) { p.setPenPositive(pen); });
    }
    Ret setPenNegative(const QPen& pen)
    {
        return this->apply([&](T& p) { p.setPenNegative(pen); });
    }
};

#endif // QCP_PLOTTABLE_FINANCIAL_H
