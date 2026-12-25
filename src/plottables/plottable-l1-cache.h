#pragma once

#include "../datasource/growable-multi-datasource.h"
#include "../datasource/row-summary.h"
#include <algorithm>
#include <any>
#include <memory>
#include <utility>

namespace qcp {

/// Moves the summary of the rows (L1) out of a pipeline's cache; null when there is none.
[[nodiscard]] inline std::shared_ptr<algo::RowSummary> takeSummary(std::any& pipelineCache)
{
    auto* summary = std::any_cast<algo::RowSummary>(&pipelineCache);
    if (!summary || summary->rowCount == 0)
        return nullptr;
    auto taken = std::make_shared<algo::RowSummary>(std::move(*summary));
    pipelineCache.reset();
    return taken;
}

//! What a graph draws from after rows were appended, or removed at the front.
struct StreamedSummary
{
    std::shared_ptr<algo::RowSummary> summary; //!< null: it has no row, the raw ones are drawn
    bool wantsJob = false; //!< a new one would have more rows, smaller slots or the row numbers
};

//! More values than this are not read on the GUI thread: a job reads them.
constexpr qsizetype kMostValuesToRead = 250'000; // about 10 ms

//! Reads the rows \a source got since \a summary was made or updated, and takes out the ones that
//! left. A block with too many values to read on the GUI thread is left out, with the rows after it.
//! Only appends and removals at the front may have edited the source since.
inline void catchUp(algo::RowSummary& summary, const QCPGrowableMultiDataSource& source)
{
    const auto removed = static_cast<qsizetype>(source.firstRowNumber() - summary.firstRow);
    const qsizetype missed = source.size() - summary.rowCount + removed;
    const qsizetype missedBefore = std::max<qsizetype>(missed - source.lastEdit().added, 0);
    const auto canRead = [&](qsizetype added)
    { return algo::valuesToRead(summary, source, removed, added) <= kMostValuesToRead; };
    algo::updateSummary(summary, source, removed,
                        canRead(missed) ? missed : canRead(missedBefore) ? missedBefore : 0);
}

//! Reads the rows of \a source that \a summary has not and \a other has, however many: \a other has followed
//! them in small parts. Both have the same first row, as after catchUp().
inline void catchUpWith(const algo::RowSummary& other, algo::RowSummary& summary,
                        const QCPGrowableMultiDataSource& source)
{
    algo::updateSummary(summary, source, 0, std::max<qsizetype>(other.rowCount - summary.rowCount, 0));
}

//! Catches up with \a source and says whether a job should make a new summary.
[[nodiscard]] inline StreamedSummary followStream(std::shared_ptr<algo::RowSummary> summary,
                                                  const QCPGrowableMultiDataSource& source,
                                                  bool wantsRowNumbers)
{
    bool hasKeys = false;
    const QCPRange keys = source.keyRange(hasKeys);
    if (!hasKeys || keys.size() <= 0) // buildL1Cache() makes no summary of them either
        return {};
    catchUp(*summary, source);
    const qsizetype newSlotSize = algo::slotSizeFor(source.firstRowNumber(), source.size());
    const bool wantsJob = summary->rowCount < source.size()
        || summary->slotSize >= 8 * newSlotSize
        || (wantsRowNumbers && !summary->hasRowNumbers);
    if (summary->rowCount == 0)
        summary.reset();
    return { std::move(summary), wantsJob };
}

//! The one of two summaries of a stream that knows the newer rows, \a made when both do.
[[nodiscard]] inline std::shared_ptr<algo::RowSummary>
newerSummary(std::shared_ptr<algo::RowSummary> made, std::shared_ptr<algo::RowSummary> present)
{
    const auto end = [](const algo::RowSummary& summary) { return summary.firstRow + summary.rowCount; };
    return present && end(*present) > end(*made) ? present : made;
}

} // namespace qcp
