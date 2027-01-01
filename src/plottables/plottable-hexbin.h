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
#include "../axis/scale.h"
#include "../data-adapters.h"
#include "../datasource/async-pipeline.h"
#include "../datasource/keeper.h"
#include "../datasource/soa-datasource.h"
#include "../global.h"
#include "../handle-ops.h"
#include "../painting/colormap-renderer.h"
#include "plottable-colormapped.h"
#include "../datasource/datasource-ops.h"
#include "../datasource/rows-feed.h"

#include <QPolygonF>
#include <QString>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

class QCPHexbin;
class QCPHexbinFeed;

/*!
  How QCPAxisRect::hexbin() styles the bins it makes: the number of hexagon columns across the key
  extent of the data, the smallest count a bin shows, an optional third column whose mean colours
  each bin, another number than that mean, the name and the axes.
*/
struct QCP_LIB_DECL QCPHexbinOptions
{
    int columns = 40;
    int minimumCount = 1;
    std::optional<std::vector<double>> values = std::nullopt;
    QCP::Reduce reduce = QCP::Reduce::Mean;
    std::optional<QCPColorGradient> gradient = std::nullopt;
    QString name = { };
    QCPHandle<QCPAxis> keyAxis = { };
    QCPHandle<QCPAxis> valueAxis = { };
};

//! One occupied hexagon of a QCPHexbin: its vertices in data coordinates, its centre and its value.
struct QCP_LIB_DECL QCPHexbinCell
{
    QPolygonF polygon;
    QPointF centre;
    double value = 0;
    double count = 0;
};

//! The result of one hexbin pass: the occupied cells.
struct QCP_LIB_DECL QCPHexbinGrid
{
    std::vector<QCPHexbinCell> cells;
};

using QCPHexbinPipeline = QCPAsyncPipeline<QCPDataSource, QCPHexbinGrid>;

/*!
  Hexagonal bins of scattered (key, value) samples, binned on a pipeline. `columns` hexagons span the
  key extent of the data in the axis' scale space, and the hexagon height follows the ratio of the
  rect's pixels to the ranges the axes have when showing all the data; hexagons are regular once the
  axes show all the data, and fixed in data coordinates afterwards. On a log axis they are regular
  in the axis' own space. Colour is the count of a bin, or the \ref reduce of an optional third column, its mean by default,
  through the rect's colour scale.
*/
class QCP_LIB_DECL QCPHexbin : public QCPColorMapped
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPHexbin)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY columnsChanged)
    Q_PROPERTY(int minimumCount READ minimumCount WRITE setMinimumCount NOTIFY minimumCountChanged)
    Q_PROPERTY(QCP::Reduce reduce READ reduce WRITE setReduce NOTIFY reduceChanged)
    /// \endcond
    friend class TestHexbin;

public:
    template <typename T>
    using OpsFor = QCPHexbinOps<T>;

    QCPHexbin();
    ~QCPHexbin() override;
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPHexbin(K&& keys, V&& values) : QCPHexbin()
    {
        setData(std::forward<K>(keys), std::forward<V>(values));
    }

    [[nodiscard]] QCPHexbinFeed feed();
    void setData(std::vector<double> keys, std::vector<double> values);
    void setData(std::vector<double> keys, std::vector<double> values,
                 std::vector<double> third);
    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    void setData(K&& keys, V&& values)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)));
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly T = qcp::Doubles>
    void setData(K&& keys, V&& values, T&& third)
    {
        setData(qcp::toDoubles(std::forward<K>(keys)),
                qcp::toDoubles(std::forward<V>(values)),
                qcp::toDoubles(std::forward<T>(third)));
    }

    void setDataSource(std::unique_ptr<QCPDataSource> source);
    void setDataSource(std::shared_ptr<QCPDataSource> source);
    [[nodiscard]] QCPDataSourceOps<QCPHexbin, const QCPDataSource> dataSource() const;

    [[nodiscard]] int columns() const { return mColumns; }
    [[nodiscard]] int minimumCount() const { return mMinimumCount; }
    void setColumns(int columns);
    void setMinimumCount(int minimumCount);
    //! The number that the third column gives in each bin.
    [[nodiscard]] QCP::Reduce reduce() const { return mReduce; }
    void setReduce(QCP::Reduce reduce);

    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;
    void rescaleDataRange() override;
    [[nodiscard]] QCPHexbinPipeline& pipeline() { return mPipeline; }
    [[nodiscard]] const QCPHexbinPipeline& pipeline() const { return mPipeline; }
    [[nodiscard]] const void* dataSourceIdentity() const override { return mDataSource.get(); }
    [[nodiscard]] bool resolvesForTheExport() const override { return true; }

    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                                       QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange,
                                         QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override
    {
        return stickyDataRange(side);
    }
    //! On the "maps" layer by default: a line added before the map stays over it.
    [[nodiscard]] QString defaultLayerName() const override { return QStringLiteral("maps"); }

signals:
    void columnsChanged(int columns);
    void minimumCountChanged(int minimumCount);
    void reduceChanged(QCP::Reduce reduce);
    void histogramReady();

public Q_SLOTS:
    //! Captures the current axes ranges and scales and bins again.
    void refreshBinning();

protected:
    void draw(QCPDrawContext& context) const override;
    [[nodiscard]] int cycleSlots() const override { return 0; }
    void drawLegendIcon(QCPDrawContext& icon) const override;
    void colorMappingChanged() override;
    bool pipelineBusy() const override { return mPipeline.isBusy(); }
    void retireParts() override;
    void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) override
    {
        if (scheduler)
            mPipeline.setScheduler(scheduler);
        else
            mPipeline.deferJobs();
    }
    [[nodiscard]] bool canProduceContent() const override;
    void systemDidChange() override;
    void didLeavePlot() override;
    void didJoinRectScale() override;

private:
    struct Layout
    {
        QCPScale keyScale;
        QCPScale valueScale;
        double keyPixels = 0;
        double valuePixels = 0;
        double keyFallbackSpan = 0;
        double valueFallbackSpan = 0;
        int columns = 0;
        QCP::Reduce reduce = QCP::Reduce::Mean;
        bool valid = false;
    };

    [[nodiscard]] Layout captureLayout() const;
    static bool latticeIndex(double value, long long& index);
    static std::shared_ptr<QCPHexbinGrid> binHexagons(const QCPDataSource& source,
                                                      const Layout& layout);
    void installTransform();
    void followAxisScales();
    [[nodiscard]] bool prepareExport() override;
    [[nodiscard]] bool hasTheShapeOf(const Layout& layout) const;
    void settleShape();
    void queueSettleShape();
    [[nodiscard]] bool rangeWasSetSince(const QCPRange& range) const;
    void fitRequestedRange();

    std::shared_ptr<QCPDataSource> mDataSource;
    int mColumns = 40;
    int mMinimumCount = 1;
    QCP::Reduce mReduce = QCP::Reduce::Mean;
    QCPHexbinPipeline mPipeline;
    uint64_t mDataGeneration = 0;
    bool mDataAnnounced = false;
    Layout mBinnedLayout; //!< what the bins were asked for
    bool mShapeSettled = false; //!< drawn since the data came
    bool mSettleQueued = false;
    mutable bool mPainted = false; //!< there were hexagons on the screen
    std::optional<QCPRange> mRangeToReplace; //!< the range when a fit was asked for
    std::optional<QCPRange> mFittedRange; //!< the range the last fit gave
    QCPColormapRenderer mRenderer;
    QMetaObject::Connection mKeyScaleLink;
    QMetaObject::Connection mValueScaleLink;

    struct BoundsCache
    {
        bool valid = false;
        bool found = false;
        QCPRange keys;
        QCPRange values;
    };
    mutable BoundsCache mBoundsCache[2][2];
    void invalidateBoundsCache() const;
    [[nodiscard]] bool cachedBounds(QCPRange& keys, QCPRange& values, bool keyPositiveOnly,
                                    bool valuePositiveOnly) const;
};

class QCP_LIB_DECL QCPHexbinFeed : public QCPDataFeed
{
public:
    QCPHexbinFeed() = default;

    template <IndexableNumericRange KC, IndexableNumericRange VC>
    void setData(KC&& keys, VC&& values) const
    {
        qcp::detail::post<QCPHexbin>(
            *this,
            [keys = qcp::detail::owned(std::forward<KC>(keys)),
             values = qcp::detail::owned(std::forward<VC>(values))](QCPHexbin& hexbin) mutable
            { hexbin.setData(std::move(keys), std::move(values)); },
            std::source_location::current());
    }
    template <IndexableNumericRange KC, IndexableNumericRange VC, IndexableNumericRange TC>
    void setData(KC&& keys, VC&& values, TC&& third) const
    {
        qcp::detail::post<QCPHexbin>(
            *this,
            [keys = qcp::detail::owned(std::forward<KC>(keys)),
             values = qcp::detail::owned(std::forward<VC>(values)),
             third = qcp::detail::owned(std::forward<TC>(third))](QCPHexbin& hexbin) mutable
            { hexbin.setData(std::move(keys), std::move(values), std::move(third)); },
            std::source_location::current());
    }

    void setDataSource(std::shared_ptr<QCPDataSource> source) const;

private:
    friend class QCPHexbin;
    QCPHexbinFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPHexbin* hexbin);
};

template <typename T, typename Self>
class QCPHexbinOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPHexbinOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPHexbinOps<T>>>;

public:
    using Base::Base;
    using typename Base::Ret;

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles>
    Ret setData(K&& keys, V&& values)
    {
        return this->apply([&](T& p)
                           { p.setData(std::forward<K>(keys), std::forward<V>(values)); });
    }

    template <QCPNumberRange K = qcp::Doubles, QCPNumbersOnly V = qcp::Doubles,
              QCPNumbersOnly C = qcp::Doubles>
    Ret setData(K&& keys, V&& values, C&& third)
    {
        return this->apply(
            [&](T& p)
            { p.setData(std::forward<K>(keys), std::forward<V>(values), std::forward<C>(third)); });
    }
    Ret setColumns(int columns)
    {
        return this->apply([&](T& p) { p.setColumns(columns); });
    }
    Ret setMinimumCount(int minimumCount)
    {
        return this->apply([&](T& p) { p.setMinimumCount(minimumCount); });
    }
    Ret setReduce(QCP::Reduce reduce)
    {
        return this->apply([&](T& p) { p.setReduce(reduce); });
    }
    Ret setGradient(const QCPColorGradient& gradient)
    {
        return this->apply([&](T& p) { p.setGradient(gradient); });
    }
    Ret setDataRange(const QCPRange& range)
    {
        return this->apply([&](T& p) { p.setDataRange(range); });
    }
    Ret setDataScale(const QCPScale& scale)
    {
        return this->apply([&](T& p) { p.setDataScale(scale); });
    }
};
