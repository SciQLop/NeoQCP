#pragma once

#include "../datasource/row-summary.h"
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

} // namespace qcp
