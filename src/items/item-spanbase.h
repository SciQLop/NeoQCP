#ifndef QCP_ITEM_SPANBASE_H
#define QCP_ITEM_SPANBASE_H

#include "../global.h"
#include "item.h"
#include <QScopedValueRollback>

class QCustomPlot;

//! What every span has: the pens, the brush and the movable flag, and the edge drag they share.
class QCP_LIB_DECL QCPSpanItem : public QCPItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPSpanItem)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QBrush brush READ brush WRITE setBrush NOTIFY brushChanged)
    Q_PROPERTY(
        QBrush selectedBrush READ selectedBrush WRITE setSelectedBrush NOTIFY selectedBrushChanged)
    Q_PROPERTY(QPen borderPen READ borderPen WRITE setBorderPen NOTIFY borderPenChanged)
    Q_PROPERTY(QPen selectedBorderPen READ selectedBorderPen WRITE setSelectedBorderPen NOTIFY
                   selectedBorderPenChanged)
    Q_PROPERTY(bool movable READ movable WRITE setMovable NOTIFY movableChanged)
    /// \endcond

public:
    using QCPItem::QCPItem;
    virtual ~QCPSpanItem() override;

    [[nodiscard]] QBrush brush() const { return mBrush; }

    [[nodiscard]] QBrush selectedBrush() const { return mSelectedBrush; }

    [[nodiscard]] QPen borderPen() const { return mBorderPen; }

    [[nodiscard]] QPen selectedBorderPen() const { return mSelectedBorderPen; }

    [[nodiscard]] bool movable() const { return mMovable; }

    // A span is drawn as a band (brush) and its edge lines (border pen).
    void setBrush(const QBrush& brush);
    void setSelectedBrush(const QBrush& brush);
    void setBorderPen(const QPen& pen);
    void setSelectedBorderPen(const QPen& pen);

    void setMovable(bool movable);

signals:
    void brushChanged(const QBrush& brush);
    void selectedBrushChanged(const QBrush& selectedBrush);
    void borderPenChanged(const QPen& borderPen);
    void selectedBorderPenChanged(const QPen& selectedBorderPen);
    void movableChanged(bool movable);

protected:
    QBrush mBrush, mSelectedBrush;
    QPen mBorderPen, mSelectedBorderPen;
    bool mMovable = true;
    // True while the span moves its own edges: the writer signals the range once, when it is done.
    bool mEdgesQuiet = false;
    //! The pixel-offset misuse was reported for this item: the handler hears it once, not per frame.
    mutable bool mRefusedAPixelOffset = false;

    //! Whether \a edge is a data point carrying a pixel offset, which a span cannot draw: the band
    //! spans the axis rect, so the offset would move the edge across it while the range the item
    //! reports and drags (rangePixel) moved the other way. The span draws nothing then.
    [[nodiscard]] bool refusesAPixelOffset(const QCPItemPosition* edge) const;

    //! The part a press at \a pos would drag, as the subclass's HitPart: what the press's own hit
    //! test answers, clip included. None when the span is not movable or the press misses it.
    [[nodiscard]] std::optional<int> draggedPartAt(const QPointF& pos) const;

    QBrush mainBrush() const { return mSelected ? mSelectedBrush : mBrush; }

    QPen mainBorderPen() const { return mSelected ? mSelectedBorderPen : mBorderPen; }

    // Moves one coordinate of an edge to a pixel position, whatever the edge's position type is;
    // the other coordinate is left untouched.
    static void setEdgePixel(QCPItemPosition* edge, Qt::Orientation orientation, double pixel);

private:
    void followTheme(const QCPTheme& theme) override;
};

#endif // QCP_ITEM_SPANBASE_H
