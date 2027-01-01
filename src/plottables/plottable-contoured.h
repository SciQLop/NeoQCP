#pragma once
#include "../painting/contour-overlay.h"
#include "plottable-colormapped.h"

/*!
  A colour-mapped plottable with contours: lines at levels of its values, the level written on them, and the areas
  between them filled.
*/
class QCP_LIB_DECL QCPContoured : public QCPColorMapped
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPContoured)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QVector<double> contourLevels READ contourLevels WRITE setContourLevels NOTIFY
                   contourLevelsChanged)
    Q_PROPERTY(QCP::ContourFill contourFill READ contourFill WRITE setContourFill NOTIFY contourFillChanged)
    Q_PROPERTY(QPen contourPen READ contourPen WRITE setContourPen NOTIFY contourPenChanged)
    Q_PROPERTY(QVector<QCPContourStyle> contourStyles READ contourStyles WRITE setContourStyles
                   NOTIFY contourStylesChanged)
    Q_PROPERTY(QCPContourLabelFormat contourLabelFormat READ contourLabelFormat WRITE
                   setContourLabelFormat NOTIFY contourLabelFormatChanged)
    Q_PROPERTY(bool contourLabelEnabled READ contourLabelEnabled WRITE setContourLabelEnabled NOTIFY
                   contourLabelEnabledChanged)
    /// \endcond

public:
    // See QCPColorMapped: the Python bindings need the declaration here.
    void draw(QCPDrawContext& context) const override = 0;

    void setContourLevels(const QVector<double>& levels);
    [[nodiscard]] QVector<double> contourLevels() const { return mContours.levels(); }

    void setAutoContourLevels(int count);
    [[nodiscard]] int autoContourLevelCount() const { return mContours.autoLevelCount(); }

    //! Fills the areas between the levels, each in the colour of its middle, in place of the picture.
    void setContourFill(QCP::ContourFill fill);
    [[nodiscard]] QCP::ContourFill contourFill() const { return mContours.fill(); }
    //! The levels the filled areas lie between, automatic ones included; none when nothing is filled.
    [[nodiscard]] QVector<double> contourFillLevels() const { return mContours.bands().levels; }

    void setContourPen(const QPen& pen);
    [[nodiscard]] QPen contourPen() const { return mContours.pen(); }

    //! Per-level pens and label texts; a level not listed uses contourPen() and the formatted level.
    void setContourStyles(const QVector<QCPContourStyle>& styles);
    [[nodiscard]] QVector<QCPContourStyle> contourStyles() const { return mContours.styles(); }

    //! How labels write levels: printf-style format letter and precision.
    void setContourLabelFormat(const QCPContourLabelFormat& format);
    [[nodiscard]] QCPContourLabelFormat contourLabelFormat() const { return mContours.labelFormat(); }

    //! Writes each contour's label on it, along the line, in the contour pen's colour.
    void setContourLabelEnabled(bool enabled);
    [[nodiscard]] bool contourLabelEnabled() const { return mContours.labelsEnabled(); }

    // Exposed for tests: the levels the last draw showed, and the labels it placed.
    using ContourLabel = QCPContourOverlay::Label;
    static constexpr double kContourLabelSpacing = QCPContourOverlay::kLabelSpacing;
    static constexpr double kContourLabelClearance = QCPContourOverlay::kLabelClearance;
    [[nodiscard]] QVector<double> lastContourLevels() const { return mContours.lastLevels(); }
    [[nodiscard]] const QVector<ContourLabel>& lastContourLabels() const { return mContours.lastLabels(); }

    //! On the "maps" layer by default: a line added before the map stays over it.
    [[nodiscard]] QString defaultLayerName() const override { return QStringLiteral("maps"); }

signals:
    void contourLevelsChanged(const QVector<double>& contourLevels);
    void contourFillChanged(QCP::ContourFill contourFill);
    void contourPenChanged(const QPen& contourPen);
    void contourStylesChanged();
    void contourLabelFormatChanged();
    void contourLabelEnabledChanged(bool contourLabelEnabled);

protected:
    explicit QCPContoured(bool transparentNan);

    //! The areas, and the lines over them.
    void drawContours(QCPDrawContext& context) const;
    //! For the destructor of a subclass: freeing the data may run code that asks the plottable something.
    void freeContours() { mContours.freeSource(); }

    //! Labels are turned for the directions the axes point in.
    [[nodiscard]] quint64 dependencyRevision() const override
    {
        return qHashMulti(0, QCPColorMapped::dependencyRevision(), mContours.directionsOfLabels());
    }
    //! No colour of its own to take from the cycle: it draws its own palette or its own black.
    [[nodiscard]] int cycleSlots() const override { return 0; }
    bool pipelineBusy() const override { return mContours.pipeline().isBusy(); }
    //! Turns a job still in flight into a no-op once this plottable has left the plot.
    void retireParts() override;
    void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) override
    {
        setSchedulerOf(mContours.pipeline(), scheduler);
    }
    //! Outside a plot the transforms wait, they never block.
    static void setSchedulerOf(QCPAsyncPipelineBase& pipeline, QCPPipelineScheduler* scheduler)
    {
        scheduler ? pipeline.setScheduler(scheduler) : pipeline.deferJobs();
    }

    QCPContourOverlay mContours;

private:
    [[nodiscard]] QCPColorBands colorBands() const override { return mContours.bands(); }

    //! Runs \a edit on the overlay, which returns whether the property changed. With \a AlwaysRedraw it
    //! repaints even when it did not.
    template <bool AlwaysRedraw = false, typename... SignalArgs, typename... Args>
    void editContours(auto&& edit, void (QCPContoured::*signal)(SignalArgs...), const Args&... args)
    {
        const QCPEmissionScope scope;
        const bool changed = edit();
        if (changed || AlwaysRedraw)
            update();
        if (!changed)
            return;
        colorBandsChanged();
        qcpEmit(this, mParentPlot, signal, args...);
    }
};

//! The setters of a contoured plottable; the handle class of each kind derives from it.
template <typename T, typename Return>
class QCPContouredOps : public QCPPlottableOps<T, Return>
{
    using Base = QCPPlottableOps<T, Return>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setContourLevels(const QVector<double>& levels)
    {
        return this->apply([&](T& p) { p.setContourLevels(levels); });
    }
    Ret setAutoContourLevels(int count)
    {
        return this->apply([&](T& p) { p.setAutoContourLevels(count); });
    }
    Ret setContourFill(QCP::ContourFill fill)
    {
        return this->apply([&](T& p) { p.setContourFill(fill); });
    }
    Ret setContourPen(const QPen& pen)
    {
        return this->apply([&](T& p) { p.setContourPen(pen); });
    }
    Ret setContourStyles(const QVector<QCPContourStyle>& styles)
    {
        return this->apply([&](T& p) { p.setContourStyles(styles); });
    }
    Ret setContourLabelFormat(const QCPContourLabelFormat& format)
    {
        return this->apply([&](T& p) { p.setContourLabelFormat(format); });
    }
    Ret setContourLabelEnabled(bool enabled)
    {
        return this->apply([&](T& p) { p.setContourLabelEnabled(enabled); });
    }
    Ret setGradient(const QCPColorGradient& gradient)
    {
        return this->apply([&](T& p) { p.setGradient(gradient); });
    }
    Ret setDataRange(const QCPRange& range)
    {
        return this->apply([&](T& p) { p.setDataRange(range); });
    }
    Ret setDataScale(const QCPScale& scale)
    {
        return this->apply([&](T& p) { p.setDataScale(scale); });
    }

    // The scale the map follows; an empty or dead handle detaches it.
    Ret setColorScale(const QCPHandle<QCPColorScale>& scale)
    {
        return this->apply([&](T& p) { p.setColorScale(scale); });
    }
};
