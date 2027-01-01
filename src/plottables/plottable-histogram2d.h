#pragma once
#include "../handle-fwd.h"
#include "../misuse.h"
#include "plottable-colormapped.h"
#include <axis/axis.h>
#include <datasource/async-pipeline.h>
#include <datasource/datasource-ops.h>
#include <datasource/keeper.h>
#include <datasource/soa-datasource.h>
#include <drawable.h>
#include <painting/colormap-renderer.h>
#include <painting/contour-overlay.h>
#include <memory>
#include <span>

class QCPColorScale;
class QCPColorMapData;
class QCPHistogram2DFeed;
class TestColorMap;
class TestPipeline;

//! A 2-D density histogram of scattered (key, value) samples, binned in the background.
//! Bins follow the axis scales, also those of an axis given later with setKeyAxis or
//! setValueAxis.

class QCP_LIB_DECL QCPHistogram2D : public QCPColorMapped
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPHistogram2D)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCP::HistogramNormalization normalization READ normalization WRITE setNormalization
                   NOTIFY normalizationChanged)
    Q_PROPERTY(bool columnNormalized READ columnNormalized WRITE setColumnNormalized NOTIFY
                   columnNormalizedChanged)
    Q_PROPERTY(QVector<double> contourLevels READ contourLevels WRITE setContourLevels NOTIFY
                   contourLevelsChanged)
    Q_PROPERTY(QCP::ContourFill contourFill READ contourFill WRITE setContourFill NOTIFY contourFillChanged)
    Q_PROPERTY(QPen contourPen READ contourPen WRITE setContourPen NOTIFY contourPenChanged)
    Q_PROPERTY(QVector<QCPContourStyle> contourStyles READ contourStyles WRITE setContourStyles
                   NOTIFY contourStylesChanged)
    Q_PROPERTY(QCPContourLabelFormat contourLabelFormat READ contourLabelFormat WRITE
                   setContourLabelFormat NOTIFY contourLabelFormatChanged)
    Q_PROPERTY(bool contourLabelEnabled READ contourLabelEnabled WRITE setContourLabelEnabled NOTIFY
                   contourLabelEnabledChanged)
    /// \endcond
    friend class TestColorMap;
    friend class TestContourLabels;
    friend class TestPipeline;
public:
    template <typename T>
    using OpsFor = QCPHistogram2DOps<T>;

    QCPHistogram2D();
    ~QCPHistogram2D() override;
    //! Keys and values, as setData() takes them: one sample per index.
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    QCPHistogram2D(KC&& keys, VC&& values) : QCPHistogram2D()
    {
        setData(std::forward<KC>(keys), std::forward<VC>(values));
    }

    // Data
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    void setData(KC&& keys, VC&& values)
    {
        setDataSource(std::make_shared<QCPSoADataSource<std::decay_t<KC>, std::decay_t<VC>>>(
            std::forward<KC>(keys), std::forward<VC>(values)));
    }
    template <typename K, typename V>
    void viewData(const K* keys, const V* values, qsizetype count, qcp::Keeper keeper)
    {
        if (count < 0)
        {
            qcp::reportMisuse(Q_FUNC_INFO, "viewData: size must not be negative");
            return;
        }
        setDataSource(std::make_shared<QCPSoADataSource<std::span<const K>, std::span<const V>>>(
            std::span<const K>(keys, static_cast<std::size_t>(count)),
            std::span<const V>(values, static_cast<std::size_t>(count)), std::move(keeper)));
    }
    template <typename K, typename V>
    void viewData(std::span<const K> keys, std::span<const V> values, qcp::Keeper keeper)
    {
        setDataSource(std::make_shared<QCPSoADataSource<std::span<const K>, std::span<const V>>>(
            keys, values, std::move(keeper)));
    }

    void setDataSource(std::shared_ptr<QCPDataSource> source);
    void setDataSource(std::unique_ptr<QCPDataSource> source);
    [[nodiscard]] QCPDataSourceOps<QCPHistogram2D, const QCPDataSource> dataSource() const;

    //! What a worker thread sends this histogram's data through (see QCPHistogram2DFeed). Called
    //! on the plot's thread. It is not connected when the histogram is already removed.
    [[nodiscard]] QCPHistogram2DFeed feed();

    // Binning. Bins follow the axis scales: a logarithmic axis bins in log10 (dropping
    // non-positive samples), so the grid re-distributes when an axis scale is toggled.
    void setBins(QCP::GridSize bins);
    [[nodiscard]] int keyBins() const { return mKeyBins; }
    [[nodiscard]] int valueBins() const { return mValueBins; }

    // Normalization
    void setNormalization(QCP::HistogramNormalization norm);
    QCP::HistogramNormalization normalization() const { return mNormalization; }
    //! Scale every key column to sum to one; overrides the normalization while on.
    void setColumnNormalized(bool normalized);
    [[nodiscard]] bool columnNormalized() const { return mColumnNormalized; }

    // Re-read the key/value axis scale type and re-bin. Wired to the axes'
    // scaleChanged, but also callable directly for callers that change the
    // scale with that signal blocked (e.g. SciQLop's axis wrapper).
    Q_SLOT void refreshBinning();

Q_SIGNALS:
    //! Emitted when a re-bin lands.
    void histogramReady();

public:

    //! The range of the binned (normalized) counts; \a found is false before the first binning.
    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;

    // Contours, as on QCPColorMap, over the values shown: the normalized cells.
    void setContourLevels(const QVector<double>& levels);
    [[nodiscard]] QVector<double> contourLevels() const { return mContours.levels(); }
    void setAutoContourLevels(int count);
    [[nodiscard]] int autoContourLevelCount() const { return mContours.autoLevelCount(); }
    //! Fills the areas between the levels, each in the colour of its middle, in place of the picture.
    void setContourFill(QCP::ContourFill fill);
    [[nodiscard]] QCP::ContourFill contourFill() const { return mContours.fill(); }
    //! The levels the filled areas lie between, automatic ones included; none when nothing is filled.
    [[nodiscard]] QVector<double> contourFillLevels() const { return mContours.bands().levels; }
    void setContourPen(const QPen& pen);
    [[nodiscard]] QPen contourPen() const { return mContours.pen(); }
    void setContourStyles(const QVector<QCPContourStyle>& styles);
    [[nodiscard]] QVector<QCPContourStyle> contourStyles() const { return mContours.styles(); }
    void setContourLabelFormat(const QCPContourLabelFormat& format);
    [[nodiscard]] QCPContourLabelFormat contourLabelFormat() const { return mContours.labelFormat(); }
    void setContourLabelEnabled(bool enabled);
    [[nodiscard]] bool contourLabelEnabled() const { return mContours.labelsEnabled(); }
    // Exposed for tests: see QCPColorMap.
    [[nodiscard]] QVector<double> lastContourLevels() const { return mContours.lastLevels(); }
    [[nodiscard]] const QVector<QCPContourOverlay::Label>& lastContourLabels() const
    {
        return mContours.lastLabels();
    }

    // Pipeline access
    [[nodiscard]] QCPHistogramPipeline& pipeline() { return mPipeline; }
    [[nodiscard]] const QCPHistogramPipeline& pipeline() const { return mPipeline; }

    //! The recording is the data: new data makes it stale, a pan does not.
    [[nodiscard]] const void* dataSourceIdentity() const override { return mDataSource.get(); }
    //! An export bins synchronously, so the screen and export recordings differ.
    [[nodiscard]] bool resolvesForTheExport() const override { return true; }
    //! On the "maps" layer by default: a line added before the map stays over it.
    [[nodiscard]] QString defaultLayerName() const override { return QStringLiteral("maps"); }
    using QCPColorMapped::drawLegendIcon;
public Q_SLOTS:
    [[nodiscard]] double selectTest(const QPointF& pos, bool onlySelectable, QVariant* details = nullptr) const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                           const QCPRange& inKeyRange = QCPRange()) const override;
    //! A histogram image's four edges are sticky, as a colour map's are.
    [[nodiscard]] QVector<double> stickyValues(QCPDrawnSide side) const override
    {
        return stickyDataRange(side);
    }

signals:
    void normalizationChanged(QCP::HistogramNormalization normalization);
    void columnNormalizedChanged(bool columnNormalized);
    void contourLevelsChanged(const QVector<double>& contourLevels);
    void contourFillChanged(QCP::ContourFill contourFill);
    void contourPenChanged(const QPen& contourPen);
    void contourStylesChanged();
    void contourLabelFormatChanged();
    void contourLabelEnabledChanged(bool contourLabelEnabled);

protected:
    void draw(QCPDrawContext& context) const override;
    //! Labels are turned for the directions the axes point in.
    [[nodiscard]] quint64 dependencyRevision() const override
    {
        return qHashMulti(0, QCPColorMapped::dependencyRevision(), mContours.directionsOfLabels());
    }
    //! No colour of its own to take from the cycle: it draws its own palette or its own black.
    [[nodiscard]] int cycleSlots() const override { return 0; }

    void drawLegendIcon(QCPDrawContext& icon) const override;
    void colorMappingChanged() override;

    void systemDidChange() override
    {
        followAxisScales();
        mContours.followAxes(keyAxisRaw(), valueAxisRaw());
    }
    void didLeavePlot() override
    {
        disconnect(mKeyScaleLink);
        disconnect(mValueScaleLink);
        mContours.followAxes(nullptr, nullptr);
    }
    bool pipelineBusy() const override { return mPipeline.isBusy() || mContours.pipeline().isBusy(); }
    //! Turns a binning still in flight into a no-op once this plottable has left the plot.
    void retireParts() override;
    void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) override
    {
        // Outside a plot the transforms wait, they never block.
        for (QCPAsyncPipelineBase* pipeline : std::initializer_list<QCPAsyncPipelineBase*> { &mPipeline, &mContours.pipeline() })
            scheduler ? pipeline->setScheduler(scheduler) : pipeline->deferJobs();
    }
    [[nodiscard]] bool canProduceContent() const override;

private:
    void followAxisScales();

    std::shared_ptr<QCPDataSource> mDataSource;
    int mKeyBins = 100;
    int mValueBins = 100;
    QCP::HistogramNormalization mNormalization = QCP::HistogramNormalization::Count;
    bool mColumnNormalized = false;
    QCPHistogramPipeline mPipeline;
    uint64_t mDataGeneration = 0;
    bool mDataAnnounced = false;
    QCPColormapRenderer mRenderer;
    [[nodiscard]] QCPColorBands colorBands() const override { return mContours.bands(); }
    QCPContourOverlay mContours;
    //! The binned counts as shown, after the normalization, with the colour bounds of the
    //! non-empty cells. Rebuilt lazily after the bins or the normalization change.
    struct Shown
    {
        std::shared_ptr<QCPColorMapData> normalized;
        QCPRange bounds;
        bool found = false;
        bool stale = true;
    };
    mutable Shown mShown;
    //! The axis scales the binning was made for: a new axis or a blocked scaleChanged
    //! leaves them behind, and draw() catches up.
    QCPScale mBinnedKeyScale;
    QCPScale mBinnedValueScale;
    bool mRebinQueued = false;
    QMetaObject::Connection mKeyScaleLink;
    QMetaObject::Connection mValueScaleLink;

    // finitePointBounds is an O(N) scan over the raw scatter; selectTest
    // calls it per mouse event and getKeyRange per rescale. The bounds only
    // change with the data — memoize per (keyPositiveOnly, valuePositiveOnly),
    // invalidated by setDataSource.
    struct BoundsCache
    {
        bool valid = false;
        bool found = false;
        QCPRange key;
        QCPRange value;
    };
    mutable BoundsCache mBoundsCache[2][2];
    void invalidateBoundsCache() const;
    [[nodiscard]] bool cachedFiniteBounds(QCPRange& keyOut, QCPRange& valueOut,
                            bool keyPositiveOnly, bool valuePositiveOnly) const;

    void installTransform();
    [[nodiscard]] bool binnedForTheAxisScales() const;
    //! The binned cells, or nullptr when there are none (yet).
    [[nodiscard]] const QCPColorMapData* binned() const;
    //! The cells as drawn: binned(), or theirs after the normalization.
    [[nodiscard]] const QCPColorMapData* shown() const;
    void invalidateShown();
    void queueRefreshBinning();
    //! False when the data gives no cells to draw.
    [[nodiscard]] bool binForExport();
};

// The fluent handle of a 2D histogram; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPHistogram2DOps : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPHistogram2DOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPHistogram2DOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    // Same arguments as QCPHistogram2D::setData: two numeric ranges (keys, values), one point per index.
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    Ret setData(KC&& keys, VC&& values)
    {
        return this->apply([&](T& p) { p.setData(std::forward<KC>(keys), std::forward<VC>(values)); });
    }
    Ret setDataSource(std::shared_ptr<QCPDataSource> source)
    {
        return this->apply([&](T& p) { p.setDataSource(std::move(source)); });
    }
    Ret setDataSource(std::unique_ptr<QCPDataSource> source)
    {
        return this->apply([&](T& p) { p.setDataSource(std::move(source)); });
    }
    Ret setBins(QCP::GridSize bins)
    {
        return this->apply([&](T& p) { p.setBins(bins); });
    }
    Ret setNormalization(QCP::HistogramNormalization norm)
    {
        return this->apply([&](T& p) { p.setNormalization(norm); });
    }
    Ret setColumnNormalized(bool normalized)
    {
        return this->apply([&](T& p) { p.setColumnNormalized(normalized); });
    }
    Ret setContourLevels(const QVector<double>& levels)
    {
        return this->apply([&](T& p) { p.setContourLevels(levels); });
    }
    Ret setAutoContourLevels(int count)
    {
        return this->apply([&](T& p) { p.setAutoContourLevels(count); });
    }
    Ret setContourFill(QCP::ContourFill fill)
    {
        return this->apply([&](T& p) { p.setContourFill(fill); });
    }
    Ret setContourPen(const QPen& pen)
    {
        return this->apply([&](T& p) { p.setContourPen(pen); });
    }
    Ret setContourStyles(const QVector<QCPContourStyle>& styles)
    {
        return this->apply([&](T& p) { p.setContourStyles(styles); });
    }
    Ret setContourLabelFormat(const QCPContourLabelFormat& format)
    {
        return this->apply([&](T& p) { p.setContourLabelFormat(format); });
    }
    Ret setContourLabelEnabled(bool enabled)
    {
        return this->apply([&](T& p) { p.setContourLabelEnabled(enabled); });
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

    // The scale the map follows; an empty or dead handle detaches it.
    Ret setColorScale(const QCPHandle<QCPColorScale>& scale)
    {
        return this->apply([&](T& p) { p.setColorScale(scale); });
    }
};
