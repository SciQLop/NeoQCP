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
    //! The plottable this row stands for, held as the base class it is: reading it back through a
    //! handle on the derived class would downcast an object a base destructor already tore down.
    [[nodiscard]] QCPTeardown* representedRaw() const override
    {
        return mRepresented.isNull() ? nullptr : static_cast<QCPTeardown*>(mRepresented.data());
    }
    void draw(QCPPainter* painter) override;

private:
    [[nodiscard]] QFont effectiveFont() const;
    QCPHandle<QCPIntervals> mIntervals;
    QPointer<QCPPlottable> mRepresented;
};
