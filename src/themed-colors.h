#ifndef QCP_THEMED_COLORS_H
#define QCP_THEMED_COLORS_H

#include <QBrush>
#include <QColor>
#include <QPen>
#include <QtGlobal>

namespace qcp::detail
{
//! The colours of the plot's parts that a theme writes. A part has some of them.
enum class ThemedColor : quint8
{
    Pen,
    SelectedPen,
    Brush,
    SelectedBrush,
    Text,
    SelectedText,
    BorderPen,
    SelectedBorderPen,
    SelectedIconBorderPen,
    BasePen,
    TickPen,
    SubTickPen,
    TickLabel,
    SelectedBasePen,
    SelectedTickPen,
    SelectedSubTickPen,
    SelectedTickLabel,
    SubGridPen,
    ZeroLinePen,
    AngularPen,
    AngularSubGridPen,
    RadialPen,
    RadialSubGridPen,
    WhiskerPen,
    WhiskerBarPen,
    MedianPen
};

[[nodiscard]] inline QColor colorOf(const QColor& color) { return color; }
[[nodiscard]] inline QColor colorOf(const QPen& pen) { return pen.color(); }
[[nodiscard]] inline QColor colorOf(const QBrush& brush) { return brush.color(); }

[[nodiscard]] inline QColor recolored(const QColor&, const QColor& color) { return color; }

template <class Stroke>
[[nodiscard]] Stroke recolored(Stroke stroke, const QColor& color)
{
    stroke.setColor(color);
    return stroke;
}

/*! \internal

  Which of its colours the user gave a part. Every public setter of a themed colour claims it, even
  with the value it already has; a theme writes the others.
*/
class ThemedColors
{
public:
    void claim(ThemedColor color) { mClaimed |= bit(color); }
    void release(ThemedColor color) { mClaimed &= ~bit(color); }
    [[nodiscard]] bool claimed(ThemedColor color) const { return mClaimed & bit(color); }

    //! Gives \a part the colour \a themed, unless the user gave it one. It goes through the part's
    //! own setter, so a theme repaints and signals as any other caller does.
    template <class Part, class Get, class Set>
    void follow(Part& part, ThemedColor color, const QColor& themed, Get get, Set set)
    {
        const auto value = (part.*get)();
        if (claimed(color) || colorOf(value) == themed)
            return;
        (part.*set)(recolored(value, themed));
        release(color);
    }

private:
    [[nodiscard]] static constexpr quint32 bit(ThemedColor color) { return 1u << quint8(color); }

    quint32 mClaimed = 0;
};

//! The cartesian, angular and radial axes have the same colours under the same names.
template <class Axis>
void followAxisColors(Axis& axis, ThemedColors& colors, const QColor& foreground,
                      const QColor& selection)
{
    using enum ThemedColor;
    colors.follow(axis, BasePen, foreground, &Axis::basePen, &Axis::setBasePen);
    colors.follow(axis, TickPen, foreground, &Axis::tickPen, &Axis::setTickPen);
    colors.follow(axis, SubTickPen, foreground, &Axis::subTickPen, &Axis::setSubTickPen);
    colors.follow(axis, Text, foreground, &Axis::labelColor, &Axis::setLabelColor);
    colors.follow(axis, TickLabel, foreground, &Axis::tickLabelColor, &Axis::setTickLabelColor);
    colors.follow(axis, SelectedBasePen, selection, &Axis::selectedBasePen,
                  &Axis::setSelectedBasePen);
    colors.follow(axis, SelectedTickPen, selection, &Axis::selectedTickPen,
                  &Axis::setSelectedTickPen);
    colors.follow(axis, SelectedSubTickPen, selection, &Axis::selectedSubTickPen,
                  &Axis::setSelectedSubTickPen);
    colors.follow(axis, SelectedText, selection, &Axis::selectedLabelColor,
                  &Axis::setSelectedLabelColor);
    colors.follow(axis, SelectedTickLabel, selection, &Axis::selectedTickLabelColor,
                  &Axis::setSelectedTickLabelColor);
}

//! The items drawn with one pen, and another while selected.
template <class Item>
void followItemPens(Item& item, ThemedColors& colors, const QColor& foreground,
                    const QColor& selection)
{
    using enum ThemedColor;
    colors.follow(item, Pen, foreground, &Item::pen, &Item::setPen);
    colors.follow(item, SelectedPen, selection, &Item::selectedPen, &Item::setSelectedPen);
}
} // namespace qcp::detail

#endif // QCP_THEMED_COLORS_H
