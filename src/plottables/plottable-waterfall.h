#pragma once
#include "../handle-fwd.h"
#include "plottable-graph.h"
#include <memory>

// Immutable snapshot: built whole, never mutated. Async resample jobs hold a
// shared_ptr to one generation while the graph swaps in the next — like the
// SoA sources, the adapter co-owns its inner source so an in-flight job can
// never observe a parameter change, a source swap, or a freed source. The graph
// gives it a snapshot of a source that is edited in place, so an edit never
// reaches it either.
class QCPWaterfallDataAdapter : public QCPMultiDataSource {
public:
    QCPWaterfallDataAdapter(std::shared_ptr<const QCPMultiDataSource> source,
                            QVector<double> offsets, QVector<double> normFactors,
                            double gain);

    [[nodiscard]] const QCPMultiDataSource* source() const { return mSource.get(); }

    [[nodiscard]] int columnCount() const override;
    [[nodiscard]] qsizetype size() const override;
    [[nodiscard]] double keyAt(qsizetype i) const override;
    [[nodiscard]] QCPRange keyRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const override;
    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const override;
    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const override;

    [[nodiscard]] double valueAt(int column, qsizetype i) const override;
    [[nodiscard]] QCPRange valueRange(int column, bool& found, QCP::SignDomain sd = QCP::sdBoth,
                        const QCPRange& inKeyRange = QCPRange()) const override;
    [[nodiscard]] std::vector<QPointF> linesInData(int column, qsizetype begin, qsizetype end,
                                     double pixelsPerKey,
                                     std::vector<qsizetype>* sourceIndices = nullptr,
                                     const QCPScale& keyScale = QCPScale(),
                                     bool cacheGaps = true) const override;

private:
    struct TransformedWindow
    {
        std::vector<double> keys;
        std::vector<double> values;
    };

    // Keys and transformed values of one column, so every line algorithm sees the same
    // shifted/scaled data.
    [[nodiscard]] TransformedWindow transformedWindow(int column, qsizetype begin,
                                                      qsizetype end) const;

    const std::shared_ptr<const QCPMultiDataSource> mSource;
    const QVector<double> mOffsets;
    const QVector<double> mNormFactors;
    const double mGain;

    [[nodiscard]] double transform(int column, double rawValue) const;
};

class QCP_LIB_DECL QCPWaterfallGraph : public QCPGraph {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPWaterfallGraph)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(OffsetMode offsetMode READ offsetMode WRITE setOffsetMode NOTIFY offsetModeChanged)
    Q_PROPERTY(double uniformSpacing READ uniformSpacing WRITE setUniformSpacing NOTIFY
                   uniformSpacingChanged)
    Q_PROPERTY(QVector<double> offsets READ offsets WRITE setOffsets NOTIFY offsetsChanged)
    Q_PROPERTY(bool normalize READ normalize WRITE setNormalize NOTIFY normalizeChanged)
    Q_PROPERTY(double gain READ gain WRITE setGain NOTIFY gainChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPWaterfallGraphOps<T>;

    enum OffsetMode { omUniform, omCustom };
    Q_ENUM(OffsetMode)

    QCPWaterfallGraph();
    //! One row per (key, value) pair, sorted by key.
    template <QCPNumberRange K, QCPNumbersOnly V>
    QCPWaterfallGraph(const K& keys, const V& values, bool alreadySorted = false)
        : QCPWaterfallGraph()
    {
        setData(qcp::toDoubles(keys), qcp::toDoubles(values), alreadySorted);
    }
    //! One component per value column: the 2D form of the data calls.
    template <QCPNumberRange K, QCPColumns C>
    QCPWaterfallGraph(const K& keys, const C& columns, bool alreadySorted = false)
        : QCPWaterfallGraph()
    {
        setData(keys, columns, alreadySorted);
    }
    //! Value columns of any numeric type: the constructor form of the multi-column setData().
    template <IndexableNumericRange KC, IndexableNumericRange VC>
    QCPWaterfallGraph(KC&& keys, std::vector<VC>&& valueColumns, bool alreadySorted = false)
        : QCPWaterfallGraph()
    {
        setData(std::forward<KC>(keys), std::forward<std::vector<VC>>(valueColumns), alreadySorted);
    }

    void setDataSource(std::shared_ptr<QCPMultiDataSource> source) override;

    [[nodiscard]] OffsetMode offsetMode() const { return mOffsetMode; }
    void setOffsetMode(OffsetMode mode);
    [[nodiscard]] double uniformSpacing() const { return mUniformSpacing; }
    void setUniformSpacing(double spacing);
    [[nodiscard]] QVector<double> offsets() const { return mUserOffsets; }
    void setOffsets(const QVector<double>& offsets);

    [[nodiscard]] bool normalize() const { return mNormalize; }
    void setNormalize(bool enabled);
    [[nodiscard]] double gain() const { return mGain; }
    void setGain(double gain);

    void invalidateNormalization();

signals:
    void offsetModeChanged(QCPWaterfallGraph::OffsetMode offsetMode);
    void uniformSpacingChanged(double uniformSpacing);
    void offsetsChanged(const QVector<double>& offsets);
    void normalizeChanged(bool normalize);
    void gainChanged(double gain);

protected:
    void dataChanged() override;
    //! No colour of its own to take from the cycle: it draws its own palette or its own black.
    [[nodiscard]] int cycleSlots() const override { return 0; }

    //! A waterfall's source is its adapter, never owned: addData() is refused.
    void setOwnedSource(std::shared_ptr<QCPGrowableMultiDataSource> source) override;
    [[nodiscard]] bool acceptsAppend() const override { return false; }
    [[nodiscard]] QCPRange getValueRange(bool& foundRange,
                           QCP::SignDomain inSignDomain = QCP::sdBoth,
                           const QCPRange& inKeyRange = QCPRange()) const override;

private:
    OffsetMode mOffsetMode = omUniform;
    double mUniformSpacing = 1.0;
    QVector<double> mUserOffsets;
    bool mNormalize = true;
    double mGain = 1.0;
    bool mNormDirty = true;
    QVector<double> mCachedNormFactors;

    std::shared_ptr<QCPMultiDataSource> mOriginalSource;
    std::shared_ptr<QCPWaterfallDataAdapter> mAdapter;

    double effectiveOffset(int component) const;
    // Builds a fresh immutable adapter and pushes it through
    // QCPGraph::setDataSource — every data/parameter change goes through
    // here, so line/L1/L2 caches are invalidated and what is drawn always
    // matches the current parameters.
    void rebuildAdapter();
    void recomputeNormFactors();

    friend class TestWaterfall;
};

// The fluent handle of a QCPWaterfallGraph; see QCPPlottableOps for the subclass contract.
template <typename T, typename Self>
class QCPWaterfallGraphOps : public QCPGraphOps<T, qcp::OpsRet<Self, QCPWaterfallGraphOps<T>>>
{
    using Base = QCPGraphOps<T, qcp::OpsRet<Self, QCPWaterfallGraphOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setOffsetMode(QCPWaterfallGraph::OffsetMode mode)
    {
        return this->apply([&](T& o) { o.setOffsetMode(mode); });
    }

    Ret setUniformSpacing(double spacing)
    {
        return this->apply([&](T& o) { o.setUniformSpacing(spacing); });
    }

    Ret setNormalize(bool enabled)
    {
        return this->apply([&](T& o) { o.setNormalize(enabled); });
    }

    Ret setGain(double gain)
    {
        return this->apply([&](T& o) { o.setGain(gain); });
    }
    Ret setOffsets(const QVector<double>& offsets)
    {
        return this->apply([&](T& p) { p.setOffsets(offsets); });
    }

};


