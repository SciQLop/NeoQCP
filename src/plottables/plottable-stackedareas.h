#pragma once

#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../data-adapters.h"
#include "../datasource/growable-datasource.h"
#include "../global.h"
#include "../layoutelements/layoutelement-legend.h"
#include "plottable.h"
#include "plottable1d.h"
#include "../datasource/rows-feed.h"

#include <QPointer>
#include <QStringList>
#include <memory>
#include <vector>

class QCPStackedAreas;
class QCPStackedAreasLegendItem;

/*!
  Stacked filled areas: one row source with N columns, one area per column stacked on a baseline.

  Baseline::Zero stacks positive values up from zero and negative values down from zero;
  Baseline::Centered centres every key's stack on zero. A NaN column value counts as nothing: it
  adds no height and leaves the stack where it was. Each column has a legend row and a colour from
  the area's cycle. The rows are the keys: a click or a rectangle selects a row, and the row's
  data value and value range are the raw values of its columns, not their sums.
*/
class QCP_LIB_DECL QCPStackedAreas : public QCPPlottable, public QCPPlottableInterface1D
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPStackedAreas)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QStringList names READ names WRITE setNames NOTIFY namesChanged)
    Q_PROPERTY(Baseline baseline READ baseline WRITE setBaseline NOTIFY baselineChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPStackedAreasOps<T>;

    enum class Baseline
    {
        Zero,
        Centered
    };
    Q_ENUM(Baseline)

    QCPStackedAreas();
    template <QCPNumberRange K, QCPColumns C>
    QCPStackedAreas(const K& keys, const C& columns, bool alreadySorted = false) : QCPStackedAreas()
    {
        setData(keys, columns, alreadySorted);
    }
    ~QCPStackedAreas() override;

    [[nodiscard]] QCPRowsFeed<QCPStackedAreas> feed();

    // data:
    void setData(const QVector<double>& keys, const std::vector<QVector<double>>& columns,
                 bool alreadySorted = false);
    void setData(std::vector<double> keys, std::vector<std::vector<double>> columns,
                 bool alreadySorted = false);
    template <QCPNumberRange K, QCPColumns C>
    void setData(const K& keys, const C& columns, bool alreadySorted = false)
    {
        setData(qcp::toDoubles(keys), qcp::detail::toColumnsOfDoubles(columns), alreadySorted);
    }
    void addData(const QVector<double>& keys, const std::vector<QVector<double>>& columns,
                 bool alreadySorted = false);
    void addData(std::vector<double> keys, std::vector<std::vector<double>> columns,
                 bool alreadySorted = false);
    template <QCPNumberRange K, QCPColumns C>
    void addData(const K& keys, const C& columns, bool alreadySorted = false)
    {
        addData(qcp::toDoubles(keys), qcp::detail::toColumnsOfDoubles(columns), alreadySorted);
    }
    void removeDataBefore(double sortKey);
    void removeDataAfter(double sortKey);
    void removeData(double from, double to);
    void setDataSource(std::shared_ptr<QCPDataSource> source);

    // getters:
    [[nodiscard]] int columnCount() const;
    [[nodiscard]] qsizetype rowCount() const;
    [[nodiscard]] qsizetype dataCount() const override;
    [[nodiscard]] double keyAt(qsizetype row) const;
    [[nodiscard]] double valueAt(qsizetype row, int column) const;
    [[nodiscard]] QCPRange columnValueRange(int column, bool& found,
                                            QCP::SignDomain inSignDomain = QCP::sdBoth,
                                            const QCPRange& inKeyRange = QCPRange()) const;
    [[nodiscard]] QStringList names() const { return mNames; }
    [[nodiscard]] QString columnName(int column) const;
    [[nodiscard]] QColor columnColor(int column) const;
    [[nodiscard]] Baseline baseline() const { return mBaseline; }

    // setters:
    void setNames(const QStringList& names);
    void setBaseline(Baseline baseline);

    // QCPPlottableInterface1D:
    [[nodiscard]] double dataMainKey(qsizetype index) const override;
    [[nodiscard]] double dataSortKey(qsizetype index) const override;
    [[nodiscard]] double dataMainValue(qsizetype index) const override;
    [[nodiscard]] QCPRange dataValueRange(qsizetype index) const override;
    [[nodiscard]] QPointF dataPixelPosition(qsizetype index) const override;
    [[nodiscard]] bool sortKeyIsMainKey() const override { return true; }
    [[nodiscard]] QCPDataSelection selectTestRect(const QRectF& rect,
                                                  bool onlySelectable) const override;
    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const override;
    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const override;

    [[nodiscard]] const void* dataSourceIdentity() const override { return mSource.get(); }
    [[nodiscard]] quint64 dependencyRevision() const override { return mRevision; }
    [[nodiscard]] std::optional<double> hitTest(QCP::Pixels at, QVariant* details) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                                       QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;

signals:
    void namesChanged(const QStringList& names);
    void baselineChanged(QCPStackedAreas::Baseline baseline);

protected:
    [[nodiscard]] QCPPlottableInterface1D* doInterface1D() override { return this; }
    [[nodiscard]] int cycleSlots() const override;
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override;

    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    void doAddToLegend(QCPLegend* legend) override;
    void doRemoveFromLegend(QCPLegend* legend) const override;
    void cycleColorsChanged() override;

private:
    friend class TestStackedAreas;
    void announceDataChange();
    void refreshLegendRows();
    void drawPixelColumns(QCPDrawContext& context, double pixelsPerScale, qsizetype begin, qsizetype end) const;
    void drawRuns(QCPDrawContext& context, qsizetype begin, qsizetype end) const;
    [[nodiscard]] QList<QCPStackedAreasLegendItem*> legendRowsIn(QCPLegend* legend) const;
    [[nodiscard]] int legendRowCount() const;
    [[nodiscard]] double alongTheEdge(qsizetype row, QCP::Pixels at) const;
    void removeLegendRows(QCPLegend* legend) const;
    [[nodiscard]] bool validShape(const std::vector<double>& keys,
                                  const std::vector<std::vector<double>>& columns) const;
    [[nodiscard]] std::shared_ptr<QCPGrowableDataSource> ownedSource() const;

    std::shared_ptr<QCPDataSource> mSource;
    std::shared_ptr<QCPGrowableDataSource> mOwned;
    quint64 mRevision = 0;
    QStringList mNames;
    Baseline mBaseline = Baseline::Zero;
};

using QCPStackedAreasFeed = QCPRowsFeed<QCPStackedAreas>;

template <typename T, typename Self>
class QCPStackedAreasOps
        : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPStackedAreasOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPStackedAreasOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    template <QCPNumberRange K, QCPColumns C>
    Ret setData(const K& keys, const C& columns, bool alreadySorted = false)
    {
        return this->apply([&](T& o) { o.setData(keys, columns, alreadySorted); });
    }
    Ret setNames(const QStringList& names)
    {
        return this->apply([&](T& o) { o.setNames(names); });
    }
    Ret setBaseline(QCPStackedAreas::Baseline baseline)
    {
        return this->apply([&](T& o) { o.setBaseline(baseline); });
    }
};

//! One legend row of a QCPStackedAreas: a swatch in the column's cycle colour and its name.
class QCP_LIB_DECL QCPStackedAreasLegendItem : public QCPLegendItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPStackedAreasLegendItem)

public:
    QCPStackedAreasLegendItem(QCPLegend* parent, QCPStackedAreas* areas, int column);

    [[nodiscard]] qcp::HandleFor<QCPStackedAreas> stackedAreas() const;
    [[nodiscard]] int column() const { return mColumn; }
    [[nodiscard]] QSize minimumOuterSizeHint() const override;

protected:
    [[nodiscard]] QCPTeardown* representedRaw() const override
    {
        return mRepresented.isNull() ? nullptr : static_cast<QCPTeardown*>(mRepresented.data());
    }
    void draw(QCPPainter* painter) override;

private:
    [[nodiscard]] QFont effectiveFont() const;

    QCPHandle<QCPStackedAreas> mAreas;
    QPointer<QCPPlottable> mRepresented;
    int mColumn;
};

