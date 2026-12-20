#include "multi-datasource.h"
#include "algorithms.h"
#include <vector>

namespace {

// Copies [begin, end) of one column so the templated algorithms can run on any source.
struct ColumnWindow {
    std::vector<double> keys;
    std::vector<double> values;
    ColumnWindow(const QCPMultiDataSource& src, int column, qsizetype begin, qsizetype end)
    {
        keys.reserve(static_cast<std::size_t>(end - begin));
        values.reserve(static_cast<std::size_t>(end - begin));
        for (qsizetype i = begin; i < end; ++i)
        {
            keys.push_back(src.keyAt(i));
            values.push_back(src.valueAt(column, i));
        }
    }
};

inline void shiftIndices(QVector<qsizetype>& indices, qsizetype begin)
{
    for (qsizetype& i : indices)
        if (i >= 0) i += begin;
}

inline void shiftIndices(std::vector<qsizetype>& indices, qsizetype begin)
{
    for (qsizetype& i : indices)
        if (i >= 0) i += begin;
}

} // namespace

std::vector<QPointF> QCPMultiDataSource::linesInData(
    int column, qsizetype begin, qsizetype end, double pixelsPerKey,
    std::vector<qsizetype>* sourceIndices, const QCPScale& keyScale, bool /*cacheGaps*/) const
{
    if (end <= begin) { if (sourceIndices) sourceIndices->clear(); return {}; }
    ColumnWindow w(*this, column, begin, end);
    const auto gaps = qcp::algo::detectKeyGaps(w.keys, 0, end - begin, gapThreshold(), keyScale);
    auto pts = qcp::algo::linesInData(w.keys, w.values, 0, end - begin, pixelsPerKey,
                                      sourceIndices, gapThreshold(), &gaps, keyScale);
    if (sourceIndices) shiftIndices(*sourceIndices, begin);
    return pts;
}
