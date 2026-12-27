#pragma once
#include "plottable.h"
#include <axis/axis.h>
#include <colorgradient.h>
#include <core.h>
#include <layoutelements/layoutelement-colorscale.h>
#include <misuse.h>
#include <source_location>
#include <type_traits>
#include <utility>

class QCPColormapRenderer;

namespace qcp::detail
{
template <typename Signal>
struct ContourSignalSender;
template <typename Sender, typename... Args>
struct ContourSignalSender<void (Sender::*)(Args...)>
{
    using type = Sender;
};

// The colour part of a map's options, on a map that has its data: a range that is not given is
// fitted.
template <typename Map, typename Options>
void styleColors(Map& map, const Options& options)
{
    if (!options.colorBar)
        map.setColorScale(nullptr);
    map.setGradient(options.gradient);
    map.setDataScale(options.dataScale);
    map.setName(options.name);
    if (options.dataRange)
        map.setDataRange(*options.dataRange);
    else
        map.rescaleDataRange();
}
} // namespace qcp::detail

//! The colour mapping a plottable shares with a QCPColorScale: gradient, data range, data scale.
class QCP_LIB_DECL QCPColorMapped : public QCPPlottable
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPColorMapped)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(QCPRange dataRange READ dataRange WRITE setDataRange NOTIFY dataRangeChanged)
    Q_PROPERTY(QCPScale dataScale READ dataScale WRITE setDataScale NOTIFY dataScaleChanged)
    Q_PROPERTY(QCPColorGradient gradient READ gradient WRITE setGradient NOTIFY gradientChanged)
    Q_PROPERTY(
        QCPColorScale* colorScale READ colorScale WRITE setColorScaleRaw NOTIFY colorScaleChanged)
    /// \endcond

public:
    // Re-declared pure virtual (semantics unchanged): the Python bindings stub it via a
    // type-system removal, which can only match a declaration in this class's own scope.
    virtual void draw(QCPDrawContext& context) const override = 0;

    explicit QCPColorMapped(bool transparentNan = false,
                            QCP::Capabilities required = QCP::capRectangular
                                | QCP::capStraightKey | QCP::capColourScale);
    explicit QCPColorMapped(QCP::Capabilities required)
            : QCPColorMapped(false, required)
    {
    }
    ~QCPColorMapped() override;

    // getters:
    [[nodiscard]] QCPRange dataRange() const { return mDataRange; }

    [[nodiscard]] const QCPScale& dataScale() const { return mDataScale; }

    [[nodiscard]] QCPColorGradient gradient() const { return mGradient; }

    //! Empty when no scale drives this plottable, and again once its scale dies: the scale's
    //! destructor detaches this plottable.
    [[nodiscard]] qcp::HandleFor<QCPColorScale> colorScale() const
    {
        return qcp::makeHandle<qcp::HandleFor<QCPColorScale>>(mColorScale);
    }

    //! The scale this map names, whether it is still in the plot or on its way out: the map's own
    //! bookkeeping (its row in the scale's user list, a detach as the scale leaves) needs the
    //! object, and only the live question is get()'s.
    [[nodiscard]] QCPColorScale* namedColorScale() const
    {
        return static_cast<QCPColorScale*>(mColorScale.object());
    }

    // setters:
    Q_SLOT void setDataRange(const QCPRange& dataRange);
    Q_SLOT void setDataScale(const QCPScale& scale);
    Q_SLOT void setGradient(const QCPColorGradient& gradient);
    //! Joins \a colorScale, or none with null. The choice sticks: a plottable given null never
    //! joins its rect's scale on its own, and one given a scale keeps it through moves and new
    //! data. Until called, the plottable follows its key axis rect's scale. Virtual: a subclass
    //! with its own rule (a frame that has no rect scale to fall back to) refuses through a base
    //! pointer and the property.
    virtual void setColorScale(const QCPHandle<QCPColorScale>& colorScale);

    // non-property methods:
    //! Fits the data range to colorDataBounds(): to all the data, whatever part is on screen.
    virtual void rescaleDataRange();

    //! The range of the coloured values over all the data; \a found is false when there is none.
    [[nodiscard]] virtual QCPRange colorDataBounds(bool& found) const = 0;

    //! Whether being added to a plot makes this plottable join its new key axis rect's scale.
    //! A colour map always does; a line only once it has colour values.
    [[nodiscard]] virtual bool joinsOnArrival() const { return true; }

signals:
    void dataRangeChanged(const QCPRange& newRange);
    void dataScaleChanged(const QCPScale& scale);
    void gradientChanged(const QCPColorGradient& newGradient);
    void colorScaleChanged();

protected:
    //! A move to another rect's axes takes that rect's scale when this one followed its old rect's;
    //! a scale the user picked, or none, stays.
    void doSetSystemRaw(QCPCoordinateSystem* system) override;

    //! Called after the gradient, range or data scale changed: repaint, or hand it to a renderer.
    virtual void colorMappingChanged() { update(); }

    //! Pushes the gradient, data range and data scale into \a renderer, then repaints.
    void applyColorMapping(QCPColormapRenderer& renderer);

    //! Runs one contour edit under the emission scope: when \a edit reports a change, repaints once
    //! and emits \a signal with \a arg. With \a AlwaysRedraw the plottable repaints even when the
    //! overlay reports no change. A misuse inside \a edit names the setter \a where.
    template <bool AlwaysRedraw = false, typename Edit, typename Signal, typename Arg>
    void editContours(Edit&& edit, Signal signal, Arg&& arg,
                      std::source_location where = std::source_location::current())
    {
        using Sender = typename qcp::detail::ContourSignalSender<std::remove_cvref_t<Signal>>::type;
        editContoursThen<AlwaysRedraw>(
            std::forward<Edit>(edit),
            [&]
            {
                qcpEmit(static_cast<Sender*>(this), mParentPlot, signal,
                        std::forward<Arg>(arg));
            },
            where);
    }

    //! The same for a signal with no argument.
    template <bool AlwaysRedraw = false, typename Edit, typename Signal>
    void editContours(Edit&& edit, Signal signal,
                      std::source_location where = std::source_location::current())
    {
        using Sender = typename qcp::detail::ContourSignalSender<std::remove_cvref_t<Signal>>::type;
        editContoursThen<AlwaysRedraw>(
            std::forward<Edit>(edit),
            [&] { qcpEmit(static_cast<Sender*>(this), mParentPlot, signal); }, where);
    }

    //! Sets the data range to \a bounds; bounds of one value come to the middle of the range.
    void fitDataRange(const QCPRange& bounds);

    //! Takes the key axis rect's scale, if it has one, and hands its values to the renderer.
    //! Does nothing once setColorScale() was called. Called at the end of a subclass constructor,
    //! where colorMappingChanged() is the subclass's.
    void followKeyAxisRectScale();
    //! Leaves the rect's scale when this plottable follows it; a scale the user picked stays.
    //! For a plottable that stops colouring: a plain line shows no colour bar.
    void leaveRectScale();
    //! The rect's scale was joined, and filled in what the caller did not choose.
    virtual void didJoinRectScale() { }
    //! Tells the scale that showsColorScale() answers something else now.
    void scaleUseChanged();
    //! Whether the scale attached is one setColorScale() picked, not the rect's.
    [[nodiscard]] bool hasUserColorScale() const;

    //! What the Q_PROPERTY WRITE names: Qt's property system hands a pointer, the public setter
    //! takes a handle and refuses a dead one.
    void setColorScaleRaw(QCPColorScale* colorScale)
    {
        setColorScale(QCPHandle<QCPColorScale>(colorScale));
    }

    // property members:
    QCPRange mDataRange;
    QCPScale mDataScale;
    QCPColorGradient mGradient;
    //! Whether the caller set each one, and so whether a scale may still fill it when it is joined.
    bool mGradientChosen = false;
    bool mDataRangeChosen = false;
    bool mDataScaleChosen = false;

private:
    template <bool AlwaysRedraw, typename Edit, typename EmitSignal>
    void editContoursThen(Edit&& edit, EmitSignal&& emitSignal,
                          const std::source_location& where)
    {
        const qcp::MisuseSite site(where);
        const QCPEmissionScope scope;
        const bool changed = edit();
        if (changed || AlwaysRedraw)
            update();
        if (changed)
            emitSignal();
    }

    //! Which scale this plottable uses: its rect's (the default), the one setColorScale() picked,
    //! or none. Only setColorScale() changes it; dropping the scale on the way (no colour values
    //! left, the scale deleted, a take) keeps it.
    enum class ScaleChoice
    {
        Rect,
        User,
        None
    };

    friend class QCPColorScale;
    // adopt() joins the new rect's scale through followKeyAxisRectScale(); take() leaves the scale.
    friend class QCustomPlot;
    // Its bar shows while one of its users shows the scale.
    friend class QCPAxisRect;
    friend class QCPPolarArea;
    friend class QCPColorScaleHost;
    //! Whether this plottable maps anything through its scale now: a rect shows its own scale only
    //! while one of its users does. A curve whose values no longer match its data does not.
    [[nodiscard]] virtual bool showsColorScale() const { return true; }
    //! \a keepsChosenValues is for arriving in a rect whose scale already has one: the values a
    //! caller chose with setGradient() or setDataRange() are then not the scale's to overwrite.
    //! setColorScale(), which names a scale the caller picked, takes that scale's values whole.
    void attachColorScale(QCPColorScale* colorScale, bool keepsChosenValues = false);
    void applyDataRange(const QCPRange& dataRange);
    void applyDataScale(const QCPScale& scale);
    void applyGradient(const QCPColorGradient& gradient);
    void detachColorScale();

    ScaleChoice mScaleChoice = ScaleChoice::Rect;
    QCPHandle<QCPColorScale> mColorScale;
};
