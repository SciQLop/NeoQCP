#pragma once
#include "../plottables/plottable-intervals.h"
#include "layoutelement-legend.h"
#include <QPointer>

class QCPIntervals;

//! One legend row per category an interval plottable uses: a colour swatch and the name.
class QCP_LIB_DECL QCPIntervalsLegendItem : public QCPLegendItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPIntervalsLegendItem)
public:
    QCPIntervalsLegendItem(QCPLegend* parent, QCPIntervals* intervals);

    [[nodiscard]] qcp::HandleFor<QCPIntervals> intervals() const;
    [[nodiscard]] QSize minimumOuterSizeHint() const override;

protected:
    [[nodiscard]] QCPTeardown* representedRaw() const override { return mIntervals.get(); }
    void draw(QCPPainter* painter) override;

private:
    [[nodiscard]] QFont effectiveFont() const;
    QCPHandle<QCPIntervals> mIntervals;
};
