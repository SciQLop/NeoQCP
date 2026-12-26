#pragma once
#include <source_location>
#include "plottable-colormapped.h"
#include "plottable-color-mapper.h"
#include <QStringList>
#include <memory>
#include <optional>
#include <vector>

class QCPDataSource;
struct QCPLineComponent;

//! Shared base of the line plottables.
//!
//! Owns the components (one line each, with its own pens, marker style and line style) and the
//! colour-by-scalar mapper shared by them. Subclasses supply the data and draw the components;
//! every setter here changes what they draw, so it dirties the layer through lineChanged().
class QCP_LIB_DECL QCPLine : public QCPColorMapped
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPLine)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(LineStyle lineStyle READ lineStyle WRITE setLineStyle NOTIFY lineStyleChanged)
    Q_PROPERTY(QCPScatterStyle scatterStyle READ scatterStyle WRITE setScatterStyle NOTIFY
                   scatterStyleChanged)
    Q_PROPERTY(int scatterSkip READ scatterSkip WRITE setScatterSkip NOTIFY scatterSkipChanged)
    /// \endcond
public:
    // Re-declared pure virtual (semantics unchanged): the Python bindings stub it via a
    // type-system removal, which can only match a declaration in this class's own scope.
    virtual void draw(QCPDrawContext& context) const override = 0;

    enum LineStyle { lsNone, lsLine, lsStepLeft, lsStepRight, lsStepCenter, lsImpulse };
    Q_ENUM(LineStyle)

    explicit QCPLine(QCP::Capabilities required = QCP::capRectangular | QCP::capStraightKey
                                                   | QCP::capColourScale);
    // Out of line: QCPLineComponent is complete only after this class (it holds a LineStyle).
    ~QCPLine() override;

    // Components
    [[nodiscard]] int componentCount() const;
    //! Reads one component. Change it through the setComponent<Field>() setters: they redraw.
    [[nodiscard]] const QCPLineComponent& component(int index) const;
    //! Shows or hides one component and repaints the layer. Setting `component(i).visible`
    //! directly is not observed: a layer that translates after a pan would keep the old
    //! GPU entries.
    void setComponentVisible(int index, bool visible);
    //! Keeps a component out of the legend (a band edge, an error bound) while it still draws
    //! and counts for auto-scale.
    void setComponentInLegend(int index, bool inLegend);
    [[nodiscard]] QVector<int> legendComponents() const;
    //! A non-empty name marks the component as named; an empty name gives its default back.
    void setComponentName(int index, const QString& name);
    void setComponentPen(int index, const QPen& pen);
    void setComponentSelectedPen(int index, const QPen& pen);
    void setComponentNames(const QStringList& names);
    void setComponentColors(const QList<QColor>& colors);
    void setComponentPens(const QList<QPen>& pens);

    //! The graph-wide style: the one setLineStyle() gave every component and new components take.
    //! setComponentLineStyle() changes one component without changing it.
    [[nodiscard]] LineStyle lineStyle() const { return mLineStyle; }
    void setLineStyle(LineStyle style);
    void setComponentLineStyle(int index, LineStyle style);
    //! Component 0's marker style (2.x's one line); with no component yet, the style a new one takes.
    //! A multi-column graph answers for component 0: component(i).scatterStyle reads the others.
    [[nodiscard]] QCPScatterStyle scatterStyle() const;
    void setScatterStyle(const QCPScatterStyle& style);
    void setComponentScatterStyle(int index, const QCPScatterStyle& style);
    [[nodiscard]] int scatterSkip() const { return mScatterSkip; }
    void setScatterSkip(int skip);

    //! A pen for every component (2.x's graph had one line and one pen).
    void setPen(const QPen& pen) override;
    //! The width of every component's pen, colours kept: a line that took its colour from the
    //! cycle stays on it, and a pen of its own keeps its colour.
    void setPenWidth(QCP::PixelLength width);
    //! One colour of the cycle per component: a graph with three columns takes three.
    [[nodiscard]] int cycleSlots() const override;
    //! Qt::NoBrush clears every component's fill; any other brush fills it to the value-axis
    //! zero baseline.
    void setBrush(const QBrush& brush) override;

    // Colour by scalar: one value per key, shared by all components.
    // QCustomPlot convention: these setters do not replot -- the caller must
    // call replot() (the first colouring may repaint on its own once
    // startColouring() has rebuilt what it needs).
    // The gradient, range and scale type are the colour mapping inherited from
    // QCPColorMapped: a coloured line follows its key axis rect's colour
    // scale, and setColorScale() on an uncoloured line makes it a user at once.
    // A plain line never shows its rect's colour bar: clearColorValues() leaves the
    // rect's scale. A scale picked with setColorScale(), or none, stays the line's.
    void setColorValues(std::shared_ptr<const std::vector<double>> values);
    void setColorValues(std::vector<double> values);
    void clearColorValues();
    [[nodiscard]] bool hasColorValues() const;
    //! A plain line shows no colour bar, and must not pick one up by being re-added.
    [[nodiscard]] bool joinsOnArrival() const override { return hasColorValues(); }

Q_SIGNALS:
    //! A component was shown or hidden: the legend group row draws one segment per visible one.
    void componentVisibilityChanged();
    void lineStyleChanged(QCPLine::LineStyle lineStyle);
    void scatterStyleChanged(const QCPScatterStyle& scatterStyle);
    void scatterSkipChanged(int scatterSkip);

protected:
    //! Gives component \a index the brush a component fill takes: NoBrush clears it, anything
    //! else fills it. Called for every component by setBrush() and for the new ones by
    //! applyRememberedStyle().
    virtual void applyBrushToComponent(int index, const QBrush& brush)
    {
        Q_UNUSED(index);
        Q_UNUSED(brush);
    }
    //! Gives a component created after a setter the pen, fill and marker style that setter
    //! installed: subclasses call it when their data brings a new component.
    void applyRememberedStyle(int index);
    //! Whether \a index names a component. A setter that takes an index asks this: a miss is a
    //! caller bug, reported once under the setter's name, and the setter changes nothing.
    [[nodiscard]] bool hasComponent(
        int index, std::source_location where = std::source_location::current()) const;
    //! How many colour values the data takes: one per point, none before any data.
    [[nodiscard]] virtual std::optional<qsizetype> colorValueCount() const { return std::nullopt; }
    //! Whether this line can draw \a style; a subclass refuses the others as misuse.
    [[nodiscard]] virtual bool acceptsLineStyle(LineStyle) const { return true; }
    //! Whether a source is staged, so colour values are stashed instead of applied.
    [[nodiscard]] virtual bool hasPendingDataSource() const { return false; }
    //! The name component \a index shows while no name was given.
    [[nodiscard]] virtual QString componentDefaultName(int index) const;
    //! The first colouring: the subclass rebuilds whatever the per-point colours need.
    virtual void colorValuesStarted() {}
    //! The first colouring: joins the rect's scale if this line has none, then rebuilds.
    void startColouring();
    //! The finite colour values: positive only on a log data scale. found is false with none.
    [[nodiscard]] QCPRange colorDataBounds(bool& found) const override;
    //! Feeds the base's gradient, range and scale type to the mapper, then redraws.
    void colorMappingChanged() override;
    //! The cached drawing is stale: mark the layer dirty.
    virtual void lineChanged() { update(); }
    //! A component's visibility changed: mark the layer dirty.
    virtual void componentVisibilityToggled() { update(); }
    // The columns of a line take the slots the plottable reserved when it joined.
    void cycleJoined() override;
    //! Recolours the components whose pen still comes from the cycle; a pen set on a component
    //! keeps its colour.
    void cycleColorsChanged() override;

    [[nodiscard]] static QPen defaultSelectedPen(const QPen& pen);
    //! \a style as it draws for \a pen: a style with no pen of its own takes it.
    [[nodiscard]] static QCPScatterStyle markerStyle(QCPScatterStyle style, const QPen& pen);
    void scatterStyleMoved(const QCPScatterStyle& before);

    QVector<QCPLineComponent> mComponents;
    LineStyle mLineStyle = lsLine;
    int mScatterSkip = 0;
    // Set by setPen/setBrush/setScatterStyle: what a component created later must take. Unset
    // means the subclass's default palette, as before.
    std::optional<QPen> mExplicitPen;
    std::optional<QBrush> mExplicitBrush;
    std::optional<QCPScatterStyle> mExplicitScatterStyle;
    qcp::ColorScalarMapper mColor;
    // Set while a source is staged: validated against that source's size, applied by
    // QCPGraph::commitPendingData().
    std::shared_ptr<const std::vector<double>> mPendingColorValues;

    friend class TestGraph;
    friend class TestPipeline;
    friend class TestDataSwap;
    friend class TestColorByScalar;
};

//! One line of a graph (or the curve's single line): its pens, marker style and line style.
struct QCPLineComponent {
    QString name;
    //! Whether setComponentName() was given a non-empty name: a default name stays unnamed.
    bool named = false;
    QPen pen;
    QPen selectedPen;
    QCPScatterStyle scatterStyle;
    QCPDataSelection selection;
    bool visible = true;
    bool inLegend = true;
    bool hiddenByErrorBars = false; //!< out of the legend as an error bound, not by the user
    //! Whether the pen's colour comes from the cycle: a pen set on this component clears it.
    bool themed = true;
    //! Where this column's colour sits in the area's cycle, counted from the plottable's own
    //! index: a column that arrives late takes a slot of its own.
    int cycleOffset = 0;
    //! Set through setComponentLineStyle(): a direct write leaves the cached lines stale.
    QCPLine::LineStyle lineStyle = QCPLine::lsLine;
};

inline int QCPLine::componentCount() const { return mComponents.size(); }
inline const QCPLineComponent& QCPLine::component(int index) const
{
    return mComponents[index];
}
