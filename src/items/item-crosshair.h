#pragma once
#include "../global.h"
#include "../plottables/plottable.h"
#include "item.h"

#include <optional>

class QCustomPlot;

/*!
  \brief Two lines through the point under the mouse, and the coordinates beside them.

  QCPAxisRect::crosshair() makes one. With a plottable the lines go through the point QCPDataLocator finds: the
  nearest point of a graph or a curve, the cell of a colour map, whose value is written too. Without one they follow
  the mouse. They hide when the mouse leaves the axis rect.

  \see QCPAxisRect::crosshair, QCPDataLocator
*/
class QCP_LIB_DECL QCPItemCrosshair : public QCPItem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPItemCrosshair)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QPen pen READ pen WRITE setPen NOTIFY penChanged)
    Q_PROPERTY(bool labelVisible READ labelVisible WRITE setLabelVisible NOTIFY labelVisibleChanged)
    /// \endcond

public:
    QCPItemCrosshair();
    ~QCPItemCrosshair() override;

    [[nodiscard]] QPen pen() const { return mPen; }
    void setPen(const QPen& pen);
    [[nodiscard]] bool labelVisible() const { return mLabelVisible; }
    void setLabelVisible(bool visible);
    //! What the lines snap to, empty when they follow the mouse.
    [[nodiscard]] QCPHandle<QCPPlottable> plottable() const { return mPlottable; }
    void setPlottable(const QCPHandle<QCPPlottable>& plottable);

    //! Where the lines cross, none while they are hidden.
    [[nodiscard]] std::optional<QCP::Data> at() const { return mAt; }
    //! What is written beside the lines: the two coordinates as their axes write them, and the value of a colour map.
    [[nodiscard]] QString label() const;
    //! Puts the lines where a mouse at \a pixel would: outside the axis rect they hide.
    void moveTo(QPointF pixel);

    void draw(QCPDrawContext& context) const override;

signals:
    void penChanged(const QPen& pen);
    void labelVisibleChanged(bool visible);
    void plottableChanged(const QCPHandle<QCPPlottable>& plottable);
    //! The lines cross elsewhere, or show or hide: see \ref at.
    void moved();

protected:
    void parentPlotInitialized(QCustomPlot* plot) override;
    void didLeavePlot() override;

private:
    void followTheme(const QCPTheme& theme) override;

    QPen mPen;
    bool mLabelVisible = true;
    QCPHandle<QCPPlottable> mPlottable;
    std::optional<QCP::Data> mAt;
    std::optional<double> mCellValue;
    Qt::Alignment mLabelSide = Qt::AlignLeft | Qt::AlignBottom;
    QMetaObject::Connection mMouse;
};
