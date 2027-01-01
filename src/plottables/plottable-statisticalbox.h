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
#ifndef QCP_PLOTTABLE_STATISTICALBOX_H
#define QCP_PLOTTABLE_STATISTICALBOX_H

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../global.h"
#include "../painting/painter.h"
#include "../plottables/graph-data.h"
#include "../plottables/plottable1d.h"
#include <memory>
#include <vector>

class QCPPainter;
class QCPAxis;

class QCP_LIB_DECL QCPStatisticalBoxData
{
public:
    [[nodiscard]] inline double sortKey() const { return key; }

    [[nodiscard]] inline static QCPStatisticalBoxData fromSortKey(double sortKey)
    {
        return QCPStatisticalBoxData { .key = sortKey };
    }

    [[nodiscard]] inline static bool sortKeyIsMainKey() { return true; }

    [[nodiscard]] inline double mainKey() const { return key; }

    [[nodiscard]] inline double mainValue() const { return median; }

    [[nodiscard]] inline QCPRange valueRange() const { return QCPRange(minimum, maximum); }

    double key = 0, minimum = 0, lowerQuartile = 0, median = 0, upperQuartile = 0, maximum = 0;
};

Q_DECLARE_TYPEINFO(QCPStatisticalBoxData, Q_PRIMITIVE_TYPE);

class QCP_LIB_DECL QCPStatisticalBox : public QCPPlottable1D<QCPStatisticalBoxData>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPStatisticalBox)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(double width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(
        double whiskerWidth READ whiskerWidth WRITE setWhiskerWidth NOTIFY whiskerWidthChanged)
    Q_PROPERTY(QPen whiskerPen READ whiskerPen WRITE setWhiskerPen NOTIFY whiskerPenChanged)
    Q_PROPERTY(
        QPen whiskerBarPen READ whiskerBarPen WRITE setWhiskerBarPen NOTIFY whiskerBarPenChanged)
    Q_PROPERTY(bool whiskerAntialiased READ whiskerAntialiased WRITE setWhiskerAntialiased NOTIFY
                   whiskerAntialiasedChanged)
    Q_PROPERTY(QPen medianPen READ medianPen WRITE setMedianPen NOTIFY medianPenChanged)
    Q_PROPERTY(QCPScatterStyle outlierStyle READ outlierStyle WRITE setOutlierStyle NOTIFY
                   outlierStyleChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPStatisticalBoxOps<T>;

    QCPStatisticalBox();
    //! Keys and the five statistics, as setData() takes them: one box per key.
    template <QCPNumberRange K, QCPNumbersOnly MN, QCPNumbersOnly LQ, QCPNumbersOnly MD,
              QCPNumbersOnly UQ, QCPNumbersOnly MX>
    QCPStatisticalBox(K&& keys, MN&& minimum, LQ&& lowerQuartile,
                      MD&& median, UQ&& upperQuartile, MX&& maximum,
                      bool alreadySorted = false)
        : QCPStatisticalBox()
    {
        setData(std::forward<K>(keys), std::forward<MN>(minimum), std::forward<LQ>(lowerQuartile),
                std::forward<MD>(median), std::forward<UQ>(upperQuartile),
                std::forward<MX>(maximum), alreadySorted);
    }

    virtual ~QCPStatisticalBox() override;

    //! What a worker thread sends data through (see QCPRowsFeed). Called on the plot's thread. It is not
    //! connected when the plottable is already removed.
    [[nodiscard]] QCPRowsFeed<QCPStatisticalBox> feed();

    // getters:
    //! The outliers of the box at \a key, in the order they were given.
    [[nodiscard]] QVector<double> outliers(double key) const;
    //! Half the height of the notch of the box at \a key; 0 without one.
    [[nodiscard]] double notch(double key) const;
    //! The box at \a index with its whiskers and its outliers.
    [[nodiscard]] QCPRange dataValueRange(qsizetype index) const override;

    [[nodiscard]] double width() const { return mWidth; }

    [[nodiscard]] double whiskerWidth() const { return mWhiskerWidth; }

    [[nodiscard]] QPen whiskerPen() const { return mWhiskerPen; }

    [[nodiscard]] QPen whiskerBarPen() const { return mWhiskerBarPen; }

    [[nodiscard]] bool whiskerAntialiased() const { return mWhiskerAntialiased; }

    [[nodiscard]] QPen medianPen() const { return mMedianPen; }

    [[nodiscard]] QCPScatterStyle outlierStyle() const { return mOutlierStyle; }

    // setters:
    using QCPPlottable1D<QCPStatisticalBoxData>::setData;
    void setData(std::vector<double> keys, std::vector<double> minimum,
                 std::vector<double> lowerQuartile, std::vector<double> median,
                 std::vector<double> upperQuartile, std::vector<double> maximum,
                 bool alreadySorted = false);
    //! The range form of setData(): std::vectors, spans or views, read once.
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly MN = qcp::Doubles,
              QCPNumbersOnly LQ = qcp::Doubles, QCPNumbersOnly MD = qcp::Doubles,
              QCPNumbersOnly UQ = qcp::Doubles, QCPNumbersOnly MX = qcp::Doubles>
    void setData(K&& keys, MN&& minimum, LQ&& lowerQuartile, MD&& median, UQ&& upperQuartile,
                 MX&& maximum, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<MN>(minimum)),
                qcp::toDoubles(std::forward<LQ>(lowerQuartile)),
                qcp::toDoubles(std::forward<MD>(median)),
                qcp::toDoubles(std::forward<UQ>(upperQuartile)),
                qcp::toDoubles(std::forward<MX>(maximum)), alreadySorted);
    }
    //! Replaces the outliers of all boxes: points drawn with \ref outlierStyle. Each belongs to the box
    //! at its key; without that box it is not drawn. Replacing the boxes removes them, and so does
    //! removing their box.
    void setOutliers(std::vector<double> keys, std::vector<double> values);
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void setOutliers(K&& keys, V&& values)
    {
        setOutliers(qcp::toDoubles(std::forward<K>(keys)),
                    qcp::toDoubles(std::forward<V>(values)));
    }
    //! Replaces the notches of all boxes: a box narrows to half its width at its median, over \a halfHeights
    //! either side of it. Each belongs to the box at its key, and goes when that box or all boxes are replaced.
    void setNotches(std::vector<double> keys, std::vector<double> halfHeights);
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void setNotches(K&& keys, V&& halfHeights)
    {
        setNotches(qcp::toDoubles(std::forward<K>(keys)), qcp::toDoubles(std::forward<V>(halfHeights)));
    }
    void setWidth(double width);
    void setWhiskerWidth(double width);
    void setWhiskerPen(const QPen& pen);
    void setWhiskerBarPen(const QPen& pen);
    void setWhiskerAntialiased(bool enabled);
    void setMedianPen(const QPen& pen);
    void setOutlierStyle(const QCPScatterStyle& style);

    // non-property methods:
    using QCPPlottable1D<QCPStatisticalBoxData>::addData;
    void addData(std::vector<double> keys, std::vector<double> minimum,
                 std::vector<double> lowerQuartile, std::vector<double> median,
                 std::vector<double> upperQuartile, std::vector<double> maximum,
                 bool alreadySorted = false);

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly MN = qcp::Doubles,
              QCPNumbersOnly LQ = qcp::Doubles, QCPNumbersOnly MD = qcp::Doubles,
              QCPNumbersOnly UQ = qcp::Doubles, QCPNumbersOnly MX = qcp::Doubles>
    void addData(K&& keys, MN&& minimum, LQ&& lowerQuartile, MD&& median, UQ&& upperQuartile,
                 MX&& maximum, bool alreadySorted = false)
    {
        addData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<MN>(minimum)),
                qcp::toDoubles(std::forward<LQ>(lowerQuartile)),
                qcp::toDoubles(std::forward<MD>(median)),
                qcp::toDoubles(std::forward<UQ>(upperQuartile)),
                qcp::toDoubles(std::forward<MX>(maximum)), alreadySorted);
    }
    void addData(const QCPStatisticalBoxData& data, std::vector<double> outliers);
    template <QCPNumbersOnly O>
    void addData(const QCPStatisticalBoxData& data, O&& outliers)
    {
        addData(data, qcp::toDoubles(std::forward<O>(outliers)));
    }

    // reimplemented virtual methods:
    [[nodiscard]] virtual QCPDataSelection selectTestRect(const QRectF& rect,
                                            bool onlySelectable) const override;
    [[nodiscard]] virtual double selectTest(const QPointF& pos, bool onlySelectable,
                              QVariant* details = nullptr) const override;
    [[nodiscard]] virtual QCPRange getKeyRange(bool& foundRange,
                                 QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] virtual QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                   const QCPRange& inKeyRange = QCPRange()) const override;

signals:
    void widthChanged(double width);
    void whiskerWidthChanged(double whiskerWidth);
    void whiskerPenChanged(const QPen& whiskerPen);
    void whiskerBarPenChanged(const QPen& whiskerBarPen);
    void whiskerAntialiasedChanged(bool whiskerAntialiased);
    void medianPenChanged(const QPen& medianPen);
    void outlierStyleChanged(const QCPScatterStyle& outlierStyle);

protected:
    // property members:
    double mWidth;
    //! No colour of its own to take from the cycle: it draws its own palette or its own black.
    [[nodiscard]] int cycleSlots() const override { return 0; }

    double mWhiskerWidth;
    QPen mWhiskerPen, mWhiskerBarPen;
    bool mWhiskerAntialiased;
    QPen mMedianPen;
    QCPScatterStyle mOutlierStyle;

    // reimplemented virtual methods:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;

    // non-virtual methods:
    void recordSegment(QCPDrawContext& context, const QCPDataRange& segment, bool selected) const;
    [[nodiscard]] QCPDataRange visibleRows(const Rows& rows) const;
    //! The rows whose shape reaches into \a keys.
    [[nodiscard]] QCPDataRange rowsReaching(const Rows& rows, const QCPRange& keys) const;
    [[nodiscard]] QRectF getQuartileBox(const QCPStatisticalBoxData& box) const;
    [[nodiscard]] QVector<QLineF> getWhiskerBackboneLines(const QCPStatisticalBoxData& box) const;
    void rowsRemoved(double from, double to) override;

    friend class QCustomPlot;
    friend class QCPLegend;

private:
    void followTheme(const QCPTheme& theme) override;

    using Outliers = qcp::Rows<QCPGraphData>;

    [[nodiscard]] Outliers outlierRows() const { return Outliers(mOutliers); }

    std::shared_ptr<QCPGrowableDataSource> mOutliers
        = std::make_shared<QCPGrowableDataSource>(); // (box key, value) points
    std::shared_ptr<QCPGrowableDataSource> mNotches
        = std::make_shared<QCPGrowableDataSource>(); // (box key, half height) points
};

//! Sends data to a \ref QCPStatisticalBox from any thread.
using QCPStatisticalBoxFeed = QCPRowsFeed<QCPStatisticalBox>;

// The fluent handle of a QCPStatisticalBox; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPStatisticalBoxOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPStatisticalBoxOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPStatisticalBoxOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    //! The range form of setData(): std::vectors, spans or views, read once.
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly MN = qcp::Doubles,
              QCPNumbersOnly LQ = qcp::Doubles, QCPNumbersOnly MD = qcp::Doubles,
              QCPNumbersOnly UQ = qcp::Doubles, QCPNumbersOnly MX = qcp::Doubles>
    Ret setData(K&& keys, MN&& minimum, LQ&& lowerQuartile, MD&& median, UQ&& upperQuartile,
                MX&& maximum, bool alreadySorted = false)
    {
        return this->apply(
            [&](T& o)
            {
                o.setData(std::forward<K>(keys), std::forward<MN>(minimum),
                          std::forward<LQ>(lowerQuartile), std::forward<MD>(median),
                          std::forward<UQ>(upperQuartile), std::forward<MX>(maximum),
                          alreadySorted);
            });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    Ret setOutliers(K&& keys, V&& values)
    {
        return this->apply([&](T& o)
                           { o.setOutliers(std::forward<K>(keys), std::forward<V>(values)); });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    Ret setNotches(K&& keys, V&& halfHeights)
    {
        return this->apply([&](T& o) { o.setNotches(std::forward<K>(keys), std::forward<V>(halfHeights)); });
    }

    Ret setWidth(double width)
    {
        return this->apply([&](T& o) { o.setWidth(width); });
    }

    Ret setWhiskerWidth(double width)
    {
        return this->apply([&](T& o) { o.setWhiskerWidth(width); });
    }

    Ret setWhiskerPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setWhiskerPen(pen); });
    }

    Ret setWhiskerBarPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setWhiskerBarPen(pen); });
    }

    Ret setWhiskerAntialiased(bool enabled)
    {
        return this->apply([&](T& o) { o.setWhiskerAntialiased(enabled); });
    }

    Ret setMedianPen(const QPen& pen)
    {
        return this->apply([&](T& o) { o.setMedianPen(pen); });
    }

    Ret setOutlierStyle(const QCPScatterStyle& style)
    {
        return this->apply([&](T& o) { o.setOutlierStyle(style); });
    }
};

#endif // QCP_PLOTTABLE_STATISTICALBOX_H
