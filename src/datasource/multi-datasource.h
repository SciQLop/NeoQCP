#pragma once
#include "datasource.h"
#include "algorithms.h"
#include <atomic>

class QCPMultiDataSource {
public:
    virtual ~QCPMultiDataSource() = default;

    [[nodiscard]] virtual int columnCount() const = 0;
    [[nodiscard]] virtual qsizetype size() const = 0;
    [[nodiscard]] virtual bool empty() const { return size() == 0; }

    [[nodiscard]] virtual double keyAt(qsizetype i) const = 0;
    [[nodiscard]] virtual QCPRange keyRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const = 0;
    [[nodiscard]] virtual qsizetype findBegin(double sortKey, bool expandedRange = true) const = 0;
    [[nodiscard]] virtual qsizetype findEnd(double sortKey, bool expandedRange = true) const = 0;

    [[nodiscard]] virtual double valueAt(int column, qsizetype i) const = 0;
    [[nodiscard]] virtual QCPRange valueRange(int column, bool& found,
                                QCP::SignDomain sd = QCP::sdBoth,
                                const QCPRange& inKeyRange = QCPRange()) const = 0;

    // The line of one column in (key, value) units, with a NaN marker wherever a key gap
    // (gapsBefore) or a NaN hole breaks it. pixelsPerKey <= 0 returns every point; otherwise the
    // line is reduced to a min/max envelope, one bucket per key pixel. A source that is already a resampled level never thins again.
    // sourceIndices, when given, receives each point's source row (-1 for a marker). The buckets
    // follow \a keyScale: equal key spans when linear, equal decades when logarithmic (pixelsPerKey
    // then counts pixels per decade), equal scale spans otherwise.
    [[nodiscard]] virtual std::vector<QPointF> linesInData(int column, qsizetype begin, qsizetype end, double pixelsPerKey,
                                            std::vector<qsizetype>* sourceIndices = nullptr,
                                            const QCPScale& keyScale = QCPScale(),
                                            bool cacheGaps = true) const;

    // Element i is set when the step into row begin + i is a key gap under
    // gapThreshold(), exactly what linesInData breaks on. Generic and slow here. cacheGaps = false
    // computes the gaps for this call only: what a reader a worker may run beside uses.
    [[nodiscard]] virtual qcp::algo::GapVector gapsBefore(qsizetype begin, qsizetype end, [[maybe_unused]] bool cacheGaps = true,
                                            const QCPScale& keyScale = QCPScale()) const
    {
        std::vector<double> keys(static_cast<std::size_t>(std::max(qsizetype{0}, end - begin)));
        for (qsizetype i = begin; i < end; ++i)
            keys[static_cast<std::size_t>(i - begin)] = keyAt(i);
        return qcp::algo::detectKeyGaps(keys, 0, static_cast<qsizetype>(keys.size()),
                                        gapThreshold(), keyScale);
    }

    [[nodiscard]] virtual const double* rawKeyData() const { return nullptr; }
    [[nodiscard]] virtual QCPRawColumn rawColumn(int /*column*/) const { return {}; }

    // A key step larger than gapThreshold() times the smaller neighbouring step
    // breaks the lines. 0 turns gap detection off. The draw sets it on the installed source and
    // its readers may run on the pipeline thread: the field is atomic.
    void setGapThreshold(double threshold) { mGapThreshold.store(threshold, std::memory_order_relaxed); }
    [[nodiscard]] double gapThreshold() const
    {
        return mGapThreshold.load(std::memory_order_relaxed);
    }

private:
    friend class QCPGraph;

    // linesInData() on any source, from a copy of the rows: \a deciding, a part of [begin, end),
    // says whether to thin and where the buckets start.
    [[nodiscard]] std::vector<QPointF> linesDecidedBy(qcp::algo::IndexRange deciding, int column,
                                                      qsizetype begin, qsizetype end,
                                                      double pixelsPerKey,
                                                      std::vector<qsizetype>* sourceIndices,
                                                      const QCPScale& keyScale) const;

    std::atomic<double> mGapThreshold { qcp::algo::kDefaultGapThreshold };
};
