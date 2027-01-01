#pragma once
#include "layoutelement-legend.h"
#include "../plottables/plottable1d.h"
#include "../plottables/plottable-graph.h"
#include "../handle.h"
#include <QPointer>

class QCPGraph;

//! A graph's legend row: a plottable's row (itemWithPlottable finds it) that draws one segment per
//! shown component and expands to one row each.
class QCP_LIB_DECL QCPGroupLegendItem : public QCPPlottableLegendItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPGroupLegendItem)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(bool expanded READ expanded WRITE setExpanded NOTIFY expandedChanged)
    Q_PROPERTY(int selectedComponent READ selectedComponent WRITE setSelectedComponent NOTIFY
                   selectedComponentChanged)
    /// \endcond

public:
    QCPGroupLegendItem(QCPLegend* parent, QCPGraph* graph);

    //! The graph this row shows.
    [[nodiscard]] qcp::HandleFor<QCPGraph> graph() const;
    [[nodiscard]] bool expanded() const { return mExpanded; }
    void setExpanded(bool expanded);
    [[nodiscard]] int selectedComponent() const { return mSelectedComponent; }

    void setSelectedComponent(int index);

    [[nodiscard]] QSize minimumOuterSizeHint() const override;
    [[nodiscard]] double selectTest(const QPointF& pos, bool onlySelectable, QVariant* details = nullptr) const override;

    // The title shown for the group (collapsed header / expanded header row).
    [[nodiscard]] QString headerName() const;

    // Full text of the header row: expander marker, optional busy symbol, then
    // headerName(). draw() and minimumOuterSizeHint() must build it the same
    // way or the row is laid out too narrow and drawText clips it.
    [[nodiscard]] QString headerRowText(bool includeBusySymbol) const;

signals:
    void componentClicked(int componentIndex);
    void expandedChanged(bool expanded);
    void selectedComponentChanged(int selectedComponent);

protected:
    void draw(QCPPainter* painter) override;
    //! The line whose row is at \a pos, or the whole graph at the header.
    void toggleAt(const QPointF& pos) override;
    void selectEvent(QMouseEvent* event, bool additive, const QVariant& details, bool* selectionStateChanged) override;

private:
    friend class TestGraph;
    [[nodiscard]] bool shownExpanded() const;
    [[nodiscard]] QFont rowFont() const;
    [[nodiscard]] int rowHeight() const;
    [[nodiscard]] int rowHeight(const QFont& font, int headerHeight) const;
    //! The base's plottable: this row is only ever made for a graph.
    [[nodiscard]] QCPGraph* graphRaw() const;
    bool mExpanded = false;
    int mSelectedComponent = -1;
};
