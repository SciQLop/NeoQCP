/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                            **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
**  This program is distributed in the hope that it will be useful,       **
**  but WITHOUT ANY WARRANTY; without even the implied warranty of        **
**  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         **
**  GNU General Public License for more details.                          **
**                                                                        **
**  You should have received a copy of the GNU General Public License     **
**  along with this program.  If not, see http://www.gnu.org/licenses/.   **
**                                                                        **
****************************************************************************
**           Author: Emanuel Eichhammer                                   **
**  Website/Contact: https://www.qcustomplot.com/                         **
**             Date: 06.11.22                                             **
**          Version: 2.1.1                                                **
****************************************************************************/

#include "legend-placement.h"
#include "layoutelement-legend.h"
#include <cmath>

#include <QScopedValueRollback>
#include <algorithm>
#include <utility>

#include "../axis/labelrenderer.h"

#include "../core.h"
#include "../misuse.h"
#include "../painting/painter.h"
#include "layoutelement-textelement.h"
#include "../plottables/plottable.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPLegendItem
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPLegendItem
  \brief The abstract base class for all entries in a QCPLegend.

  It defines a very basic interface for entries in a QCPLegend. For representing plottables in the
  legend, the subclass \ref QCPPlottableLegendItem is more suitable.

  Only derive directly from this class when you need absolute freedom (e.g. a custom legend entry
  that's not even associated with a plottable).

  You must implement the following pure virtual functions:
  \li \ref draw (from QCPLayerable)

  You inherit the following members you may use:
  <table>
    <tr>
      <td>QCPLegend *\b legend()</td>
      <td>The QCPLegend the item sits in, or null outside a legend.</td>
    </tr><tr>
      <td>QFont \b mFont</td>
      <td>The generic font of the item. You should use this font for all or at least the most
  prominent text of the item.</td>
    </tr>
  </table>
*/

/* start of documentation of signals */

/*! \fn void QCPLegendItem::selectionChanged()

  This signal is emitted when the selection state of this legend item has changed, either by user
  interaction or by a direct call to \ref setSelected. The slot reads \ref selected.
*/

/*! \fn void QCPLegendItem::selectableChanged()

  This signal is emitted when the selectability of this legend item has changed. The slot reads
  \ref selectable.
*/

/*! \fn void QCPLegendItem::fontChanged(const QFont& font)

  This signal is emitted when \ref font changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegendItem::textColorChanged(const QColor& textColor)

  This signal is emitted when \ref textColor changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegendItem::selectedFontChanged(const QFont& selectedFont)

  This signal is emitted when \ref selectedFont changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegendItem::selectedTextColorChanged(const QColor& selectedTextColor)

  This signal is emitted when \ref selectedTextColor changes, after the plot delivers its deferred
  signals.
*/

/* end of documentation of signals */

/*!
  Constructs a QCPLegendItem and associates it with the QCPLegend \a parent. This does not
  cause the item to be added to \a parent, so \ref QCPLegend::addItem must be called separately.
*/
QCPLegendItem::QCPLegendItem(QCPLegend* parent)
        : QCPLayoutElement(parent->parentPlot())
        , mFont(parent->font())
        , mTextColor(parent->textColor())
        , mSelectedFont(parent->selectedFont())
        , mSelectedTextColor(parent->selectedTextColor())
        , mSelectable(true)
        , mSelected(false)
{
    // A plot-less row waits for its plot: parentPlotInitialized() puts it where a fresh row lands.
    if (mParentPlot && mParentPlot->layer(QLatin1String("legend")))
        setLayer(QLatin1String("legend"));
    setMargins(QMargins(0, 0, 0, 0));
}

//! \internal A row follows its legend, which follows the theme.
void QCPLegendItem::followTheme(const QCPTheme&)
{
    if (const QCPLegend* const owner = legend())
        followLegend(*owner);
}

void QCPLegendItem::followLegend(const QCPLegend& legend)
{
    using enum qcp::detail::ThemedColor;
    mThemedColors.follow(*this, Text, legend.textColor(), &QCPLegendItem::textColor,
                         &QCPLegendItem::setTextColor);
    mThemedColors.follow(*this, SelectedText, legend.selectedTextColor(),
                         &QCPLegendItem::selectedTextColor, &QCPLegendItem::setSelectedTextColor);
}

/*!
  Sets the default font of this specific legend item to \a font.

  \see setTextColor, QCPLegend::setFont
*/
void QCPLegendItem::setFont(const QFont& font)
{
    if (mFont == font)
        return;
    if (mLayer)
        mLayer->invalidatePaintBuffer(); // a font change invalidates the old glyphs
    mFont = font;
    qcpEmit(this, mParentPlot, &QCPLegendItem::fontChanged, this->font());
}

/*!
  Sets the default text color of this specific legend item to \a color.

  \see setFont, QCPLegend::setTextColor
*/
void QCPLegendItem::setTextColor(const QColor& color)
{
    mThemedColors.claim(qcp::detail::ThemedColor::Text);
    if (mTextColor == color)
        return;
    if (mLayer)
        mLayer->invalidatePaintBuffer(); // a font change invalidates the old glyphs
    mTextColor = color;
    qcpEmit(this, mParentPlot, &QCPLegendItem::textColorChanged, textColor());
}

/*!
  When this legend item is selected, \a font is used to draw generic text, instead of the normal
  font set with \ref setFont.

  \see setFont, QCPLegend::setSelectedFont
*/
void QCPLegendItem::setSelectedFont(const QFont& font)
{
    if (mSelectedFont == font)
        return;
    if (mLayer)
        mLayer->invalidatePaintBuffer(); // a font change invalidates the old glyphs
    mSelectedFont = font;
    qcpEmit(this, mParentPlot, &QCPLegendItem::selectedFontChanged, selectedFont());
}

/*!
  When this legend item is selected, \a color is used to draw generic text, instead of the normal
  color set with \ref setTextColor.

  \see setTextColor, QCPLegend::setSelectedTextColor
*/
void QCPLegendItem::setSelectedTextColor(const QColor& color)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedText);
    if (mSelectedTextColor == color)
        return;
    if (mLayer)
        mLayer->invalidatePaintBuffer(); // a font change invalidates the old glyphs
    mSelectedTextColor = color;
    qcpEmit(this, mParentPlot, &QCPLegendItem::selectedTextColorChanged,
            selectedTextColor());
}

/*!
  Sets whether this specific legend item is selectable.

  A legend item is either wholly selectable or not at all, so any other \ref QCP::SelectionType is
  refused through the misuse channel.

  \see setSelectedParts, QCustomPlot::setInteractions
*/
void QCPLegendItem::setSelectable(QCP::SelectionType selectable)
{
    QCP_CHECK_OR_RETURN(selectable == QCP::stNone || selectable == QCP::stWhole,
                        "a legend item is either stNone or stWhole selectable");
    const bool selectableWhole = selectable == QCP::stWhole;
    if (mSelectable != selectableWhole)
    {
        mSelectable = selectableWhole;
        qcpEmit(this, mParentPlot, &QCPLegendItem::selectableChanged);
    }
}

/*!
  Sets whether this specific legend item is selected.

  It is possible to set the selection state of this item by calling this function directly, even if
  setSelectable is set to \ref QCP::stNone.

  \see setSelectableParts, QCustomPlot::setInteractions
*/
void QCPLegendItem::setSelected(bool selected)
{
    if (mSelected == selected)
        return;
    // The legend's selectedParts moves with it: two signals, and a slot of the first may delete
    // this item.
    const QCPEmissionScope scope;
    update();
    mSelected = selected;
    qcpEmit(this, mParentPlot, &QCPLegendItem::selectionChanged);
    if (QCPLegend* owner = legend())
        owner->noteItemSelection();
}

/* inherits documentation from base class */
double QCPLegendItem::selectTest(const QPointF& pos, bool onlySelectable,
                                         [[maybe_unused]] QVariant* details) const
{
    if (!mParentPlot)
        return -1;
    if (onlySelectable && !selectableAsItem())
        return -1;

    if (mRect.contains(pos.toPoint()))
        return mParentPlot->selectionTolerance().px * 0.99;
    else
        return -1;
}

/* inherits documentation from base class */
void QCPLegendItem::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    // Each kind of row draws itself: here is where all of them pass.
    if (const QCPLegend* owner = legend(); owner && owner->togglesPlottables() && !isShown())
        painter->setOpacity(0.35);
    applyAntialiasingHint(painter, mAntialiased, QCP::aeLegendItems);
}

/* inherits documentation from base class */
QRect QCPLegendItem::clipRect() const
{
    return mOuterRect;
}

/* inherits documentation from base class */
void QCPLegendItem::selectEvent([[maybe_unused]] QMouseEvent* event, bool additive,
                                        [[maybe_unused]] const QVariant& details,
                                        bool* selectionStateChanged)
{
    if (selectableAsItem())
    {
        bool selBefore = mSelected;
        const QPointer<QCPLegendItem> alive(this);
        setSelected(additive ? !mSelected : true);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelected != selBefore;
    }
}

/* inherits documentation from base class */
void QCPLegendItem::deselectEvent(bool* selectionStateChanged)
{
    if (selectableAsItem())
    {
        bool selBefore = mSelected;
        const QPointer<QCPLegendItem> alive(this);
        setSelected(false);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelected != selBefore;
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPPlottableLegendItem
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPPlottableLegendItem
  \brief A legend item representing a plottable with an icon and the plottable name.

  This is the standard legend item for plottables. It displays an icon of the plottable next to the
  plottable name. The icon is drawn by the respective plottable itself (\ref
  QCPPlottable::drawLegendIcon), and tries to give an intuitive symbol for the plottable.
  For example, the QCPGraph draws a centered horizontal line and/or a single scatter point in the
  middle.

  Legend items of this type are always associated with one plottable (retrievable via the
  plottable() function and settable with the constructor). You may change the font of the plottable
  name with \ref setFont. Icon padding and border pen is taken from the parent QCPLegend, see \ref
  QCPLegend::setIconBorderPen and \ref QCPLegend::setIconTextPadding.

  The function \ref QCPPlottable::addToLegend/\ref QCPPlottable::removeFromLegend
  creates/removes legend items of this type.

  Since QCPLegend is based on QCPLayoutGrid, a legend item itself is just a subclass of
  QCPLayoutElement. While it could be added to a legend (or any other layout) via the normal layout
  interface, QCPLegend has specialized functions for handling legend items conveniently, see the
  documentation of \ref QCPLegend.
*/

/*!
  Creates a new legend item associated with \a plottable.

  Once it's created, it can be added to the legend via \ref QCPLegend::addItem.

  A more convenient way of adding/removing a plottable to/from the legend is via the functions \ref
  QCPPlottable::addToLegend and \ref QCPPlottable::removeFromLegend.
*/
QCPPlottableLegendItem::QCPPlottableLegendItem(QCPLegend* parent, QCPPlottable* plottable)
        : QCPLegendItem(parent), mPlottable(plottable)
{
    setAntialiased(false);
    repaintWhenBusyChanges(plottable);
    leaveLegendWhenDestroyed(plottable);
}

QCPLegendOps<QCPLegend> QCPLegendItem::parentLegend() const
{
    return QCPLegendOps<QCPLegend>(legend());
}

QCPLegend* QCPLegendItem::legend() const
{
    return qobject_cast<QCPLegend*>(mParentLayout);
}

QSize QCPLegendItem::legendIconSize() const
{
    const QCPLegend* owner = legend();
    return owner ? owner->iconSize() : QSize(0, 0);
}

int QCPLegendItem::legendIconTextPadding() const
{
    const QCPLegend* owner = legend();
    return owner ? int(std::lround(owner->iconTextPadding().px)) : 0;
}

QPen QCPLegendItem::legendIconBorderPen() const
{
    const QCPLegend* owner = legend();
    if (!owner)
        return QPen(Qt::NoPen);
    return mSelected ? owner->selectedIconBorderPen() : owner->iconBorderPen();
}

bool QCPLegendItem::selectableAsItem() const
{
    const QCPLegend* owner = legend();
    return mSelectable && owner && owner->selectableParts().testFlag(QCPLegend::spItems);
}

void QCPLegendItem::leaveLegendWhenDestroyed(QObject* subject)
{
    if (subject)
        connect(subject, &QObject::destroyed, this,
                [item = QPointer<QCPLegendItem>(this)]
                {
                    // A slot the plot's teardown runs may reach this while the row is already
                    // being destroyed: a null pointer names nothing to remove.
                    if (!item)
                        return;
                    QCPLegend* const owner = item->legend();
                    if (!owner)
                        return;
                    // The plot's own teardown clears every legend: reshaping a legend while the plot
                    // is down to deleting its children reaches a layout it already tore down.
                    if (QCustomPlot* const plot = owner->parentPlot().get();
                        qcp::detail::goingAway(plot))
                        return;
                    owner->removeItem(QCPHandle<QCPLegendItem>(item.data()));
                });
}

qcp::HandleFor<QCPPlottable> QCPPlottableLegendItem::plottable()
{
    return qcp::HandleFor<QCPPlottable>(mPlottable.data());
}

void QCPLegendItem::repaintWhenBusyChanges(QCPPlottable* plottable)
{
    if (plottable)
        connect(plottable, &QCPPlottable::visuallyBusyChanged, this,
                [this](bool) { if (QCPLayer* legendLayer = layer()) legendLayer->markDirty(); });
}

/*! \internal

  Returns the text color that shall be used to draw text, taking into account the selection state
  of this item.
*/
QColor QCPPlottableLegendItem::getTextColor() const
{
    return mSelected ? mSelectedTextColor : mTextColor;
}

/*! \internal

  Returns the font that shall be used to draw text, taking into account the selection state of this
  item.
*/
QFont QCPPlottableLegendItem::getFont() const
{
    return mSelected ? mSelectedFont : mFont;
}

/*! \internal

  Draws the item with \a painter. The size and position of the drawn legend item is defined by the
  parent layout (typically a \ref QCPLegend) and the \ref minimumOuterSizeHint and \ref
  maximumOuterSizeHint of this legend item.
*/
void QCPPlottableLegendItem::draw(QCPPainter* painter)
{
    if (!mPlottable)
        return;

    const bool showBusy = mPlottable->visuallyBusy()
        && !painter->modes().testFlag(QCPPainter::pmVectorized);

    painter->setFont(getFont());
    painter->setPen(QPen(getTextColor()));
    const QSize iconSize = legendIconSize();

    QString displayName = mPlottable->legendText();
    if (showBusy)
    {
        const QString prefix = mPlottable->effectiveBusyIndicatorSymbol();
        if (!prefix.isEmpty())
            displayName = prefix + QStringLiteral(" ") + displayName;
    }

    const std::shared_ptr<QCPLabelRenderer> renderer = QCPLabelRenderer::defaultRenderer();
    QRect textRect(QPoint(0, 0),
                   QCPLabelRenderer::measureWith(renderer.get(), painter->font(), displayName));
    QRect iconRect(mRect.topLeft(), iconSize);
    int textHeight = qMax(textRect.height(), iconSize.height());
    QCPLabelRenderer::drawWith(
        renderer.get(), painter,
        QRect(mRect.x() + iconSize.width() + legendIconTextPadding(), mRect.y(),
              textRect.width(), textHeight),
        painter->font(), painter->pen().color(), displayName,
        Qt::TextDontClip | Qt::AlignLeft | Qt::AlignVCenter);
    if (iconSize.isEmpty())
        return;

    painter->save();
    painter->setClipRect(iconRect, Qt::IntersectClip);
    if (showBusy)
        painter->setOpacity(mPlottable->effectiveBusyFadeAlpha());
    mPlottable->drawLegendIcon(painter, iconRect);
    painter->restore();

    if (const QPen border = legendIconBorderPen(); border.style() != Qt::NoPen)
    {
        painter->setPen(border);
        painter->setBrush(Qt::NoBrush);
        int halfPen = qCeil(painter->pen().widthF() * 0.5) + 1;
        painter->setClipRect(mOuterRect.adjusted(-halfPen, -halfPen, halfPen, halfPen));
        painter->drawRect(iconRect);
    }
}

/*! \internal

  Calculates and returns the size of this item. This includes the icon, the text and the padding in
  between.

  \seebaseclassmethod
*/
QSize QCPPlottableLegendItem::minimumOuterSizeHint() const
{
    if (!mPlottable)
        return {};

    QString displayName = mPlottable->legendText();
    if (mPlottable->visuallyBusy())
    {
        const QString prefix = mPlottable->effectiveBusyIndicatorSymbol();
        if (!prefix.isEmpty())
            displayName = prefix + QStringLiteral(" ") + displayName;
    }

    QSize result(0, 0);
    const QSize iconSize = legendIconSize();
    const QSize textSize = QCPLabelRenderer::measureWith(QCPLabelRenderer::defaultRenderer().get(),
                                                         getFont(), displayName);
    result.setWidth(iconSize.width() + legendIconTextPadding() + textSize.width());
    result.setHeight(qMax(textSize.height(), iconSize.height()));
    result.rwidth() += mMargins.left() + mMargins.right();
    result.rheight() += mMargins.top() + mMargins.bottom();
    return result;
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPLegend
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPLegend
  \brief Manages a legend inside a QCustomPlot.

  A legend is a small box somewhere in the plot which lists plottables with their name and icon.

  A legend is populated with legend items by calling \ref QCPPlottable::addToLegend on the
  plottable, for which a legend item shall be created. In the case of the main legend (\ref
  QCustomPlot::legend), simply adding plottables to the plot while \ref
  QCustomPlot::setAutoAddPlottableToLegend is set to true (the default) creates corresponding
  legend items. The legend item associated with a certain plottable can be removed with \ref
  QCPPlottable::removeFromLegend. However, QCPLegend also offers an interface to add and
  manipulate legend items directly: \ref item, \ref itemWithPlottable, \ref itemCount, \ref
  addItem, \ref removeItem, etc.

  Since \ref QCPLegend derives from \ref QCPLayoutGrid, it can be placed in any position a \ref
  QCPLayoutElement may be positioned. The legend items are themselves \ref QCPLayoutElement
  "QCPLayoutElements" which are placed in the grid layout of the legend. \ref QCPLegend only adds
  an interface specialized for handling child elements of type \ref QCPLegendItem, as
  mentioned above. In principle, any other layout elements may also be added to a legend via the
  normal \ref QCPLayoutGrid interface. See the special page about \link thelayoutsystem The Layout
  System\endlink for examples on how to add other elements to the legend and move it outside the
  axis rect.

  Use the methods \ref setFillOrder and \ref setWrap inherited from \ref QCPLayoutGrid to control
  in which order (column first or row first) the legend is filled up when calling \ref addItem, and
  at which column or row wrapping occurs. The default fill order for legends is \ref foRowsFirst.

  By default, every QCustomPlot has one legend (\ref QCustomPlot::legend) which is placed in the
  inset layout of the main axis rect (\ref QCPAxisRect::insetLayout). To move the legend to another
  position inside the axis rect, use the methods of the \ref QCPLayoutInset. To move the legend
  outside of the axis rect, place it anywhere else with the \ref QCPLayout/\ref QCPLayoutElement
  interface.
*/

/* start of documentation of signals */

/*! \fn void QCPLegend::selectionChanged()

  This signal is emitted when the selection state of this legend has changed. The slot reads
  \ref selectedParts.

  \see setSelectedParts, setSelectableParts
*/

/*! \fn void QCPLegend::selectableChanged()

  This signal is emitted when the selectability of this legend has changed. The slot reads
  \ref selectableParts.

  \see setSelectableParts
*/

/*! \fn void QCPLegend::borderPenChanged(const QPen& borderPen)

  This signal is emitted when \ref borderPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::brushChanged(const QBrush& brush)

  This signal is emitted when \ref brush changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::fontChanged(const QFont& font)

  This signal is emitted when \ref font changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::textColorChanged(const QColor& textColor)

  This signal is emitted when \ref textColor changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::iconSizeChanged(const QSize& iconSize)

  This signal is emitted when \ref iconSize changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::iconTextPaddingChanged(QCP::PixelLength iconTextPadding)

  This signal is emitted when \ref iconTextPadding changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::iconBorderPenChanged(const QPen& iconBorderPen)

  This signal is emitted when \ref iconBorderPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::selectedBorderPenChanged(const QPen& selectedBorderPen)

  This signal is emitted when \ref selectedBorderPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::selectedIconBorderPenChanged(const QPen& selectedIconBorderPen)

  This signal is emitted when \ref selectedIconBorderPen changes, after the plot delivers its
  deferred signals.
*/

/*! \fn void QCPLegend::selectedBrushChanged(const QBrush& selectedBrush)

  This signal is emitted when \ref selectedBrush changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::selectedFontChanged(const QFont& selectedFont)

  This signal is emitted when \ref selectedFont changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPLegend::selectedTextColorChanged(const QColor& selectedTextColor)

  This signal is emitted when \ref selectedTextColor changes, after the plot delivers its deferred
  signals.
*/

/* end of documentation of signals */

/*!
  Constructs a new QCPLegend instance with default values.

  Note that by default, QCustomPlot already contains a legend ready to be used as \ref
  QCustomPlot::legend
*/
QCPLegend::QCPLegend() : mIconTextPadding {}
{
    setFillOrder(QCPLayoutGrid::foRowsFirst);
    setWrap(0);

    setRowSpacing(QCP::PixelLength { 3 });
    setColumnSpacing(QCP::PixelLength { 8 });
    setMargins(QMargins(7, 5, 7, 4));
    setAntialiased(false);
    setIconSize(QSize(32, 18));

    setIconTextPadding(QCP::PixelLength { 7 });

    setSelectableParts(spLegendBox | spItems);
    setSelectedParts(spNone);

    setIconBorderPen(Qt::NoPen);
    mBorderPen = QPen(Qt::black, 0);
    mSelectedBorderPen = QPen(Qt::blue, 2);
    mSelectedIconBorderPen = QPen(Qt::blue, 2);
    mBrush = Qt::white;
    mSelectedBrush = Qt::white;
    mTextColor = Qt::black;
    mSelectedTextColor = Qt::blue;
}

/*! \internal

  The rows and the title follow the legend, so they come after its own colours.
*/
void QCPLegend::followTheme(const QCPTheme& theme)
{
    using enum qcp::detail::ThemedColor;
    mThemedColors.follow(*this, BorderPen, theme.legendBorder(), &QCPLegend::borderPen,
                         &QCPLegend::setBorderPen);
    mThemedColors.follow(*this, Brush, theme.legendBackground(), &QCPLegend::brush,
                         &QCPLegend::setBrush);
    mThemedColors.follow(*this, SelectedBorderPen, theme.selection(),
                         &QCPLegend::selectedBorderPen, &QCPLegend::setSelectedBorderPen);
    mThemedColors.follow(*this, SelectedIconBorderPen, theme.selection(),
                         &QCPLegend::selectedIconBorderPen, &QCPLegend::setSelectedIconBorderPen);
    mThemedColors.follow(*this, SelectedBrush, theme.legendBackground(),
                         &QCPLegend::selectedBrush, &QCPLegend::setSelectedBrush);
    mThemedColors.follow(*this, Text, theme.foreground(), &QCPLegend::textColor,
                         &QCPLegend::writeTextColor);
    mThemedColors.follow(*this, SelectedText, theme.selection(), &QCPLegend::selectedTextColor,
                         &QCPLegend::writeSelectedTextColor);
    if (mTitle)
        styleTitle();
}

QCPLegend::~QCPLegend()
{
    beginTeardown(this);
    clearItems();
    delete mTitle.data();
    // A row's or the title's slot may have deleted the plot: it kept no list to tell. The cast also
    // makes sure this isn't called from QObject dtor when QCustomPlot is already destructed (happens
    // when the legend is not in any layout and thus QObject-child of QCustomPlot).
    forgetGonePlot();
    if (mParentPlot && qobject_cast<QCustomPlot*>(mParentPlot))
        mParentPlot->legendRemoved(this);
}

/* no doc for getter, see setSelectedParts */
QCPLegend::SelectableParts QCPLegend::selectedParts() const
{
    // check whether any legend elements selected, if yes, add spItems to return value
    bool hasSelectedItems = false;
    for (int i = 0; i < itemCount(); ++i)
    {
        if (itemRaw(i) && itemRaw(i)->selected())
        {
            hasSelectedItems = true;
            break;
        }
    }
    if (hasSelectedItems)
        return mSelectedParts | spItems;
    else
        return mSelectedParts & ~spItems;
}

/*!
  Sets the pen, the border of the entire legend is drawn with.
*/
void QCPLegend::setBorderPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::BorderPen);
    change(mBorderPen, pen, &QCPLegend::borderPenChanged);
}

/*!
  Sets the brush of the legend background.
*/
void QCPLegend::setBrush(const QBrush& brush)
{
    mThemedColors.claim(qcp::detail::ThemedColor::Brush);
    change(mBrush, brush, &QCPLegend::brushChanged);
}

/*!
  Sets the default font of legend text. Legend items that draw text (e.g. the name of a graph) will
  use this font by default. However, a different font can be specified on a per-item-basis by
  accessing the specific legend item.

  This function will also set \a font on all already existing legend items.

  \see QCPLegendItem::setFont
*/
void QCPLegend::setFont(const QFont& font)
{
    if (font == mFont)
        return;
    // The items' signals and ours wait for the scope: a slot may delete the legend mid-loop.
    const QCPEmissionScope scope;
    update();
    mFont = font;
    for (int i = 0; i < itemCount(); ++i)
    {
        if (itemRaw(i))
            itemRaw(i)->setFont(mFont);
    }
    qcpEmit(this, mParentPlot, &QCPLegend::fontChanged, this->font());
}

/*!
  Sets the default color of legend text. Legend items that draw text (e.g. the name of a graph)
  will use this color by default. However, a different colors can be specified on a per-item-basis
  by accessing the specific legend item.

  This function will also set \a color on all already existing legend items.

  \see QCPLegendItem::setTextColor
*/
void QCPLegend::setTextColor(const QColor& color)
{
    mThemedColors.claim(qcp::detail::ThemedColor::Text);
    if (color == mTextColor)
        return;
    for (int i = 0; i < itemCount(); ++i)
        if (QCPLegendItem* const row = itemRaw(i))
            row->mThemedColors.release(qcp::detail::ThemedColor::Text);
    writeTextColor(color);
}

/*! \internal

  Stores the colour and hands it to the rows that were given none of their own.
*/
void QCPLegend::writeTextColor(const QColor& color)
{
    // The items' signals and ours wait for the scope: a slot may delete the legend mid-loop.
    const QCPEmissionScope scope;
    update();
    mTextColor = color;
    for (int i = 0; i < itemCount(); ++i)
        if (QCPLegendItem* const row = itemRaw(i))
            row->followLegend(*this);
    qcpEmit(this, mParentPlot, &QCPLegend::textColorChanged, textColor());
}

/*!
  Sets the size of legend icons. Legend items that draw an icon (e.g. a visual
  representation of the graph) will use this size by default.
*/
void QCPLegend::setIconSize(const QSize& size)
{
    change(mIconSize, size, &QCPLegend::iconSizeChanged);
}

/*!
  Sets the horizontal space in pixels between the legend icon and the text next to it.
  Legend items that draw an icon (e.g. a visual representation of the graph) and text (e.g. the
  name of the graph) will use this space by default.
*/
void QCPLegend::setIconTextPadding(QCP::PixelLength padding)
{
    const int rounded = int(std::lround(padding.px));
    change(mIconTextPadding, rounded, &QCPLegend::iconTextPaddingChanged);
}

/*!
  Sets the pen used to draw a border around each legend icon. Legend items that draw an
  icon (e.g. a visual representation of the graph) will use this pen by default.

  If no border is wanted, set this to \a Qt::NoPen.
*/
void QCPLegend::setIconBorderPen(const QPen& pen)
{
    change(mIconBorderPen, pen, &QCPLegend::iconBorderPenChanged);
}

/*!
  Sets whether the user can (de-)select the parts in \a selectable by clicking on the QCustomPlot
  surface. (When \ref QCustomPlot::setInteractions contains \ref QCP::iSelectLegend.)

  However, even when \a selectable is set to a value not allowing the selection of a specific part,
  it is still possible to set the selection of this part manually, by calling \ref setSelectedParts
  directly.

  \see SelectablePart, setSelectedParts
*/
void QCPLegend::setSelectableParts(const SelectableParts& selectable)
{
    if (mSelectableParts != selectable)
    {
        mSelectableParts = selectable;
        qcpEmit(this, mParentPlot, &QCPLegend::selectableChanged);
    }
}

/*!
  Sets the selected state of the respective legend parts described by \ref SelectablePart. When a
  part is selected, it uses a different pen/font and brush. If some legend items are selected and \a
  selected doesn't contain \ref spItems, those items become deselected.

  The entire selection mechanism is handled automatically when \ref QCustomPlot::setInteractions
  contains iSelectLegend. You only need to call this function when you wish to change the selection
  state manually.

  This function can change the selection state of a part even when \ref setSelectableParts was set
  to a value that actually excludes the part.

  emits the \ref selectionChanged signal when \a selected is different from the previous selection
  state.

  Note that it doesn't make sense to set the selected state \ref spItems here when it wasn't set
  before, because there's no way to specify which exact items to newly select. Do this by calling
  \ref QCPLegendItem::setSelected directly on the legend item you wish to select.

  \see SelectablePart, setSelectableParts, selectTest, setSelectedBorderPen,
  setSelectedIconBorderPen, setSelectedBrush, setSelectedFont
*/
namespace {
// Each item signals its deselection, and a slot may remove items or delete the legend: walks a
// guarded snapshot, and returns whether the legend is still there.
bool deselectItems(QCPLegend* legend)
{
    const QPointer<QCPLegend> alive(legend);
    const auto selected = legend->selectedItems();
    const QList<QPointer<QCPLegendItem>> items(selected.cbegin(), selected.cend());
    for (const auto& item : items)
        if (item)
            item->setSelected(false);
    return alive;
}
} // namespace

void QCPLegend::setSelectedParts(const SelectableParts& selected)
{
    SelectableParts newSelected = selected;
    mSelectedParts = this->selectedParts(); // update mSelectedParts in case item selection changed

    if (mSelectedParts != newSelected)
    {
        const QCPEmissionScope scope;
        update();
        if (!mSelectedParts.testFlag(spItems)
            && newSelected.testFlag(spItems)) // attempt to set spItems flag (can't do that)
        {
            qDebug() << Q_FUNC_INFO
                     << "spItems flag can not be set, it can only be unset with this function";
            newSelected &= ~spItems;
        }
        if (mSelectedParts.testFlag(spItems)
            && !newSelected.testFlag(spItems)) // spItems flag was unset, so clear item selection
        {
            const QScopedValueRollback applying(mApplyingSelection, true);
            if (!deselectItems(this))
                return;
        }
        mSelectedParts = newSelected;
        qcpEmit(this, mParentPlot, &QCPLegend::selectionChanged);
    }
}

/*!
  When the legend box is selected, this pen is used to draw the border instead of the normal pen
  set via \ref setBorderPen.

  \see setSelectedParts, setSelectableParts, setSelectedBrush
*/
void QCPLegend::setSelectedBorderPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedBorderPen);
    change(mSelectedBorderPen, pen, &QCPLegend::selectedBorderPenChanged);
}

/*!
  Sets the pen legend items will use to draw their icon borders, when they are selected.

  \see setSelectedParts, setSelectableParts, setSelectedFont
*/
void QCPLegend::setSelectedIconBorderPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedIconBorderPen);
    change(mSelectedIconBorderPen, pen, &QCPLegend::selectedIconBorderPenChanged);
}

/*!
  When the legend box is selected, this brush is used to draw the legend background instead of the
  normal brush set via \ref setBrush.

  \see setSelectedParts, setSelectableParts, setSelectedBorderPen
*/
void QCPLegend::setSelectedBrush(const QBrush& brush)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedBrush);
    change(mSelectedBrush, brush, &QCPLegend::selectedBrushChanged);
}

/*!
  Sets the default font that is used by legend items when they are selected.

  This function will also set \a font on all already existing legend items.

  \see setFont, QCPLegendItem::setSelectedFont
*/
void QCPLegend::setSelectedFont(const QFont& font)
{
    if (font == mSelectedFont)
        return;
    // The items' signals and ours wait for the scope: a slot may delete the legend mid-loop.
    const QCPEmissionScope scope;
    update();
    mSelectedFont = font;
    for (int i = 0; i < itemCount(); ++i)
    {
        if (itemRaw(i))
            itemRaw(i)->setSelectedFont(font);
    }
    qcpEmit(this, mParentPlot, &QCPLegend::selectedFontChanged, selectedFont());
}

/*!
  Sets the default text color that is used by legend items when they are selected.

  This function will also set \a color on all already existing legend items.

  \see setTextColor, QCPLegendItem::setSelectedTextColor
*/
void QCPLegend::setSelectedTextColor(const QColor& color)
{
    mThemedColors.claim(qcp::detail::ThemedColor::SelectedText);
    if (color == mSelectedTextColor)
        return;
    for (int i = 0; i < itemCount(); ++i)
        if (QCPLegendItem* const row = itemRaw(i))
            row->mThemedColors.release(qcp::detail::ThemedColor::SelectedText);
    writeSelectedTextColor(color);
}

/*! \internal

  Stores the colour and hands it to the rows that were given none of their own.
*/
void QCPLegend::writeSelectedTextColor(const QColor& color)
{
    // The items' signals and ours wait for the scope: a slot may delete the legend mid-loop.
    const QCPEmissionScope scope;
    update();
    mSelectedTextColor = color;
    for (int i = 0; i < itemCount(); ++i)
        if (QCPLegendItem* const row = itemRaw(i))
            row->followLegend(*this);
    qcpEmit(this, mParentPlot, &QCPLegend::selectedTextColorChanged, selectedTextColor());
}

/*!
  Returns the item with index \a i. If non-legend items were added to the legend, and the element
  at the specified cell index is not a QCPLegendItem, returns \c nullptr.

  Note that the linear index depends on the current fill order (\ref setFillOrder).

  \see itemCount, addItem, itemWithPlottable
*/
QCPHandle<QCPLegendItem> QCPLegend::item(int index) const
{
    return QCPHandle<QCPLegendItem>(itemRaw(index));
}

/*! \internal

  The row raw: the legend's own loops (fonts, colours, selection) read this one.
*/
QCPLegendItem* QCPLegend::itemRaw(int index) const
{
    if (index < 0 || index >= elementCount())
        return nullptr;
    int row, col;
    indexToRowCol(index, row, col);
    return qobject_cast<QCPLegendItem*>(mElements.at(row).at(col));
}

/*!
  Returns the QCPPlottableLegendItem which is associated with \a plottable (e.g. a \ref QCPGraph).
  If such an item isn't in the legend, the answer is empty, and so it is for an empty or dead
  handle: a query reports nothing.

  \see hasItemWithPlottable
*/
QCPHandle<QCPPlottableLegendItem>
QCPLegend::itemWithPlottable(const QCPHandle<QCPPlottable>& plottable) const
{
    QCPPlottable* const livePlottable = plottable.read(nullptr, nullptr).live();
    if (!livePlottable)
        return { };
    for (int i = 0; i < itemCount(); ++i)
    {
        if (QCPPlottableLegendItem* pli = qobject_cast<QCPPlottableLegendItem*>(itemRaw(i)))
        {
            if (pli->plottableRaw() == livePlottable)
                return QCPHandle<QCPPlottableLegendItem>(pli);
        }
    }
    return { };
}

/*!
  Returns the number of items currently in the legend. It is identical to the base class
  QCPLayoutGrid::elementCount(), and unlike the other "item" interface methods of QCPLegend,
  doesn't only address elements which can be cast to QCPLegendItem.

  Note that if empty cells are in the legend (e.g. by calling methods of the \ref QCPLayoutGrid
  base class which allows creating empty cells), they are included in the returned count.

  \see item
*/
int QCPLegend::itemCount() const
{
    return elementCount();
}

/*!
  Returns whether the legend contains \a item.

  \see hasItemWithPlottable
*/
bool QCPLegend::hasItem(const QCPHandle<QCPLegendItem>& itemHandle) const
{
    QCPLegendItem* const item = itemHandle.get();
    if (!item) // no item named: an empty cell is not a match
        return false;
    for (int i = 0; i < itemCount(); ++i)
    {
        if (item == itemRaw(i))
            return true;
    }
    return false;
}

/*!
  Returns whether the legend contains a QCPPlottableLegendItem which is associated with \a plottable
  (e.g. a \ref QCPGraph*). If such an item isn't in the legend, returns false.

  \see itemWithPlottable
*/
bool QCPLegend::hasItemWithPlottable(const QCPHandle<QCPPlottable>& plottable) const
{
    // Any row that stands for the plottable counts: an intervals row is not a QCPPlottableLegendItem.
    QCPPlottable* const livePlottable = plottable.read(nullptr, nullptr).live();
    if (!livePlottable)
        return false;
    for (int i = 0; i < itemCount(); ++i)
        if (const QCPLegendItem* item = itemRaw(i); item && item->representedRaw() == livePlottable)
            return true;
    return false;
}

/*!
  Adds \a item to the legend, if it's not present already. The element is arranged according to the
  current fill order (\ref setFillOrder) and wrapping (\ref setWrap).

  Returns the handle of the item now in the legend, empty when the legend refused it (it was in the
  list already).

  A legend that has no plot refuses an item that still belongs to a plot: attach the legend to the
  plot first, then fill it. \c addItem takes a \c unique_ptr only, so a refused item is deleted with
  it; there is no handle form that would leave it where it is.

  The legend takes ownership of the item and deletes it whenever it refuses it, a taken cell
  included: the returned handle is empty then.

  \see removeItem, item, hasItem
*/
QCPHandle<QCPLegendItem> QCPLegend::addItem(std::unique_ptr<QCPLegendItem> item)
{
    QCP_CHECK_OR_RETURN(item, "the pointer is empty", {});
    // A row that stands for an object on its way out would outlive it: its destruction has already
    // been announced, so nothing would ever remove the row. Every kind of row says what it stands
    // for, and the refusal is quiet, like every attach to a dying object.
    if (qcp::detail::goingAway(item->representedRaw()))
    {
        // The row is the library's to free here, not the caller's delete: the same bracket a
        // refusing door uses, so the plain-delete report stays quiet (see QCPTeardown).
        const qcp::detail::LibraryFree libraryFree;
        item.reset();
        return { };
    }
    // The grid's signals wait until the item knows its legend: a slot sees it whole, and may
    // delete the legend.
    const QCPEmissionScope scope;
    QCPLegendItem* const added = item.get();
    const QCPHandle<QCPLayoutElement> placed = addElement(std::move(item));
    if (!placed)
        return {};
    update(); // an item made earlier joins the layout: its layer was not marked by this
    if (added->selected())
        noteItemSelection();
    return placed.as<QCPLegendItem>();
}

void QCPLegend::elementLeft(QCPLayoutElement* element)
{
    QCPLayoutGrid::elementLeft(element);
    // Only a set spItems can move on a removal; the scan is skipped otherwise.
    if (mSelectedParts.testFlag(spItems))
        noteItemSelection();
}

/*! \internal

  A legend that leaves the plot stops being the plot's legend: the handle goes empty, and adding it
  to a layout again makes it the legend once more (see \ref parentPlotInitialized).
*/
void QCPLegend::leaveThePlot()
{
    // The object it names, not the live answer: this legend already reads as gone through a handle
    // when it leaves.
    if (mParentPlot && mParentPlot->legend.object() == this)
        mParentPlot->legend = QCPHandle<QCPLegend>();
    QCPLayoutGrid::leaveThePlot();
}

//! Whether the legend can hold \a element: its own rows are the only elements a legend takes. A text
//! element or a rect added here would draw among the rows and survive \ref clearItems, so it is
//! refused with one misuse report instead.
bool QCPLegend::admitsElement(const QCPLayoutElement* element) const
{
    return qobject_cast<const QCPLegendItem*>(element) != nullptr;
}

void QCPLegend::noteItemSelection()
{
    if (mApplyingSelection)
        return;
    const SelectableParts now = selectedParts();
    if (now == mSelectedParts)
        return;
    mSelectedParts = now;
    qcpEmit(this, mParentPlot, &QCPLegend::selectionChanged);
}

/*! \overload

  Removes the item with the specified \a index from the legend and deletes it.

  After successful removal, the legend is reordered according to the current fill order (\ref
  setFillOrder) and wrapping (\ref setWrap), so no empty cell remains where the removed \a item
  was. If you don't want this, rather use the raw element interface of \ref QCPLayoutGrid.

  An index the legend does not hold is reported as misuse; nothing is removed. Unlike \ref
  QCPLayoutGrid::removeAt, this method only removes elements derived from \ref QCPLegendItem.

  \see itemCount, clearItems
*/
void QCPLegend::removeItem(int index)
{
    QCPLegendItem* const item = itemRaw(index);
    if (!item)
    {
        qcp::reportMisuse(Q_FUNC_INFO, "no legend item at that index");
        return;
    }
    removeItem(QCPHandle<QCPLegendItem>(item));
}

/*! \overload

  Removes \a item from the legend and deletes it.

  After successful removal, the legend is reordered according to the current fill order (\ref
  setFillOrder) and wrapping (\ref setWrap), so no empty cell remains where the removed \a item
  was. If you don't want this, rather use the raw element interface of \ref QCPLayoutGrid.

  A row of another legend is reported as misuse; nothing is removed.

  \see clearItems
*/
void QCPLegend::removeItem(const QCPHandle<QCPLegendItem>& itemHandle)
{
    QCPLegendItem* const item
        = itemHandle.read("no legend item given", "the legend item handle is dead").live();
    if (!item)
        return;
    // The item's leaving signals selectionChanged, and the rewrap below signals once more: the
    // scope holds both until the legend has its final shape, so a slot sees no half-rewrapped row.
    // A row this legend frees at once (a plot past its last drain, or one already being destroyed)
    // runs its destroyed() slot inside remove(): that is no qcpEmit, so the scope cannot hold it,
    // and the slot may delete this legend. The guarded pointers are what answer afterwards.
    const bool hadPlot = mParentPlot != nullptr;
    forgetGonePlot();
    const QPointer<QCustomPlot> plot(mParentPlot);
    const QPointer<QCPLegend> alive(this);
    const QCPEmissionScope scope;
    QCP_CHECK_OR_RETURN(indexOf(item) >= 0, "the legend item is not in this legend");
    remove(QCPHandle<QCPLayoutElement>(item));
    if (!alive || (hadPlot && !plot))
        return;
    setFillOrder(fillOrder(), true); // gets rid of empty cell by reordering
}

/*!
  Removes all items from the legend.
*/
void QCPLegend::clearItems()
{
    // A row freed synchronously because this legend is tearing down reaches its destroyed() slot at
    // once, and that slot may delete the plot: the guarded pointer is what answers for the rewrap.
    // "It had a plot" is asked before the dead one is dropped (see QCPLayout::clear).
    const bool hadPlot = mParentPlot != nullptr;
    forgetGonePlot();
    const QPointer<QCustomPlot> plot(mParentPlot);
    const QPointer<QCPLegend> alive(this);
    // Every row's leave path is held back, so the rewrap runs before any of their slots does.
    const QCPEmissionScope scope;
    // A legend holds rows and nothing else, so the layout's own clear is this removal once per row:
    // every row out of the legend before the first is handed over, and one free path.
    QCPLayout::clear();
    // A legend that never had a plot still re-wraps. A row freed at once runs its destroyed()
    // slot inside the clear above (no qcpEmit, so the scope cannot hold it): it may take the plot
    // or this legend with it.
    if (!alive || (hadPlot && !plot))
        return;
    setFillOrder(fillOrder(),
                 true); // get rid of empty cells by reordering once after all items are removed
}

/*!
  Returns the legend items that are currently selected. If no items are selected,
  the list is empty.

  \see QCPLegendItem::setSelected, setSelectable
*/
QList<QCPHandle<QCPLegendItem>> QCPLegend::selectedItems() const
{
    QList<QCPHandle<QCPLegendItem>> result;
    for (int i = 0; i < itemCount(); ++i)
    {
        if (QCPLegendItem* ali = itemRaw(i))
        {
            if (ali->selected())
                result.append(QCPHandle<QCPLegendItem>(ali));
        }
    }
    return result;
}

/*!
  Sets the line of text above the items, centred over the legend. It is drawn on the legend's layer
  and hidden with it, and the legend grows by its height. Its font is the legend's at 1.2 times its
  size, in the legend's text colour, unless a style was given (see the overload). An empty \a title
  takes no room. A legend made without a plot keeps the text and shows it once it has one.
*/
void QCPLegend::setTitle(const QString& title)
{
    const QCPEmissionScope scope; // a slot may delete the plot: it runs once the title is done
    if (title == this->title())
        return;
    if (!mParentPlot && !mTitle)
    {
        mPendingTitle = title;
        announceTitle();
        return;
    }
    if (mTitle)
        mTitle->setText(title); // its textChanged announces
    else
    {
        makeTitle(title);
        announceTitle();
    }
    markLayoutAppearanceDirty();
}

//! \internal Tells listeners the title changed, with the title it has when they hear.
void QCPLegend::announceTitle()
{
    qcpEmitCurrent(this, mParentPlot, &QCPLegend::titleChanged, [this] { return this->title(); });
}

//! \internal Makes the title element, already holding \a text: nothing is announced for that text.
void QCPLegend::makeTitle(const QString& text)
{
    mTitle = new QCPTextElement(mParentPlot);
    mTitle->mIsATitle = true;
    // The legend owns its title: leaveThePlot() reaches the layerables among its QObject children,
    // so a legend taken to another plot takes its title along.
    mTitle->setParent(this);
    mTitle->setParentLayerable(this);
    if (layer())
        mTitle->setLayer(layer());
    connect(this, &QCPLayerable::layerChanged, mTitle.data(),
            [this]
            {
                mTitle->setLayer(layer());
            });
    mTitle->setText(text);
    mTitle->setVisible(!text.isEmpty());
    styleTitle();
    connect(mTitle, &QCPTextElement::textChanged, this,
            [this](const QString& changed)
            {
                mTitle->setVisible(!changed.isEmpty());
                markLayoutAppearanceDirty();
                announceTitle();
            });
}

/*!
  Sets the title and the style it draws with, as QCPAxisRect::setTitle: \a style.font and \a
  style.color are used, unset they are the legend's. The style is kept until another call to this
  overload replaces it; \c QCPTextStyle \c { } gives the default back.
*/
void QCPLegend::setTitle(const QString& title, const QCPTextStyle& style)
{
    const QCPEmissionScope scope; // a slot may delete the plot: it runs once the title is done
    mTitleStyle = style;
    if (mTitle)
        mTitle->mThemedColors.release(qcp::detail::ThemedColor::Text);
    if (title == this->title())
    {
        if (mTitle)
            styleTitle();
        markLayoutAppearanceDirty();
        return;
    }
    setTitle(title);
}

QString QCPLegend::title() const
{
    return mTitle ? mTitle->text() : mPendingTitle;
}

qcp::HandleFor<QCPTextElement> QCPLegend::titleElement() const
{
    return qcp::HandleFor<QCPTextElement>(mTitle.data());
}

/*! \internal

  The box the title takes above the items, its own margins included; empty without one.
*/
void QCPLegend::setPlacement(Placement placement)
{
    if (placement == mPlacement)
        return;
    const QCPEmissionScope scope;
    mPlacement = placement;
    if (mPlacement == Placement::Best)
        if (QCPLayoutInset* const inset = insetRaw()) // a drag may have left it at no side
            inset->setInsetPlacement(indexIn(*inset), QCPLayoutInset::ipBorderAligned);
    markLayoutAppearanceDirty();
    qcpEmit(this, mParentPlot, &QCPLegend::placementChanged, mPlacement);
}

void QCPLegend::setDraggable(bool draggable)
{
    if (draggable == mDraggable)
        return;
    const QCPEmissionScope scope;
    mDraggable = draggable;
    qcpEmit(this, mParentPlot, &QCPLegend::draggableChanged, mDraggable);
}

void QCPLegend::setTogglesPlottables(bool toggles)
{
    if (toggles == mTogglesPlottables)
        return;
    const QCPEmissionScope scope;
    mTogglesPlottables = toggles;
    update(); // the rows of what is hidden dim
    qcpEmit(this, mParentPlot, &QCPLegend::togglesPlottablesChanged, mTogglesPlottables);
}

int QCPLegend::indexIn(const QCPLayoutInset& inset) const
{
    int index = 0;
    while (index < inset.elementCount() && inset.elementAt(index).get() != this)
        ++index;
    return index;
}

QCPLayoutInset* QCPLegend::insetRaw() const
{
    return qobject_cast<QCPLayoutInset*>(layout().get());
}

Qt::Alignment QCPLegend::chosenAlignment(const QRect& area, const QSize& size, Qt::Alignment current) const
{
    const bool dragging = mParentPlot && mParentPlot->mMouseEventLayerable && mParentPlot->mMouseHasMoved;
    const auto* rect = qobject_cast<const QCPAxisRect*>(insetRaw() ? insetRaw()->parentLayerable().get() : nullptr);
    if (mPlacement != Placement::Best || dragging || !rect)
        return current;
    return qcp::detail::leastCovering(area, size, current, qcp::detail::drawnPoints(*rect));
}

std::optional<Qt::CursorShape> QCPLegend::hoverCursor(const QPointF& pos, Qt::KeyboardModifiers) const
{
    return mDraggable && insetRaw() && mOuterRect.contains(pos.toPoint()) ? std::optional(Qt::SizeAllCursor)
                                                                          : std::nullopt;
}

void QCPLegend::moveCornerTo(const QPointF& corner)
{
    QCPLayoutInset* const inset = insetRaw();
    if (!inset)
        return;
    const QRectF room = inset->rect();
    const auto share = [](double at, double low, double size, double extent)
    { return size > 0 ? std::clamp(at - low, 0.0, std::max(0.0, size - extent)) / size : 0.0; };
    setPlacement(Placement::Fixed);
    const int index = indexIn(*inset);
    inset->setInsetPlacement(index, QCPLayoutInset::ipFree);
    inset->setInsetRect(index, QRectF(share(corner.x(), room.left(), room.width(), mOuterRect.width()),
                                      share(corner.y(), room.top(), room.height(), mOuterRect.height()), 0, 0));
    if (mParentPlot)
        mParentPlot->requestReplot();
}

void QCPLegend::mousePressEvent(QMouseEvent* event, const QVariant&)
{
    const bool takes = event->button() == Qt::LeftButton && ((mDraggable && insetRaw()) || mTogglesPlottables);
    event->setAccepted(takes);
    mGrab = takes ? std::optional(Grab { event->position() - QPointF(mOuterRect.topLeft()) }) : std::nullopt;
}

void QCPLegend::mouseMoveEvent(QMouseEvent* event, const QPointF& startPos)
{
    if (!mGrab)
        return;
    mGrab->moves = mGrab->moves || (event->position() - startPos).manhattanLength() > 3; // as the plot tells a click
    if (mGrab->moves && mDraggable)
        moveCornerTo(event->position() - mGrab->offset);
}

void QCPLegend::mouseReleaseEvent(QMouseEvent* event, const QPointF&)
{
    const std::optional<Grab> grab = std::exchange(mGrab, std::nullopt);
    if (!grab || grab->moves || !mTogglesPlottables)
        return;
    for (int i = 0; i < itemCount(); ++i)
        if (QCPLegendItem* const row = itemRaw(i); row && row->outerRect().contains(event->position().toPoint()))
        {
            const QCPEmissionScope scope; // a slot may delete the row or this legend
            const QPointer<QCustomPlot> plot(mParentPlot);
            update();
            row->toggleAt(event->position());
            if (plot)
                plot->requestReplot();
            return;
        }
}

bool QCPLegendItem::isShown() const
{
    const auto* subject = dynamic_cast<const QCPLayerable*>(representedRaw());
    return !subject || subject->visible();
}

void QCPLegendItem::toggleAt(const QPointF&)
{
    if (auto* subject = dynamic_cast<QCPLayerable*>(representedRaw()))
        subject->setVisible(!subject->visible());
}

QSize QCPLegend::titleSize() const
{
    if (!mTitle || mTitle->text().isEmpty())
        return QSize(0, 0);
    const QSize text = QCPLabelRenderer::measureWith(QCPLabelRenderer::defaultRenderer().get(),
                                                     mTitle->font(), mTitle->text());
    const QMargins m = mTitle->margins();
    return { text.width() + m.left() + m.right(), text.height() + m.top() + m.bottom() };
}

/*! \internal

  Gives the title the legend's font, 1.2 times larger, and its text colour, except where the style
  given to setTitle() names its own.
*/
void QCPLegend::styleTitle()
{
    QFont font = mTitleStyle.font;
    if (font.resolveMask() == 0)
    {
        font = mFont;
        if (font.pointSizeF() > 0)
            font.setPointSizeF(font.pointSizeF() * 1.2);
        else
            font.setPixelSize(qRound(font.pixelSize() * 1.2));
    }
    const QColor color = mTitleStyle.color.isValid() ? mTitleStyle.color : mTextColor;
    if (mTitle->font() != font)
        mTitle->setFont(font);
    mTitle->followColor(color);
}

void QCPLegend::updateLayout(UpdatePhase phase)
{
    if (!visible()) // it has a row for each plottable too: laid out once it shows
        return;
    if (mTitle && phase == upMargins)
        styleTitle();
    QCPLayoutGrid::updateLayout(phase);
}

// The grid lays its rows out in what the title leaves: the title is not a cell, so row and item
// indexes stay what they were.
void QCPLegend::layoutChildren()
{
    const int extent = titleSize().height();
    if (extent == 0)
        return QCPLayoutGrid::layoutChildren();
    mTitle->setOuterRect(QRect(mRect.left(), mRect.top(), mRect.width(), extent));
    const QRect full = mRect;
    mRect.setTop(full.top() + extent);
    QCPLayoutGrid::layoutChildren();
    mRect = full;
}

QSize QCPLegend::minimumOuterSizeHint() const
{
    const QSize grid = QCPLayoutGrid::minimumOuterSizeHint();
    const QSize title = titleSize();
    return { std::max(grid.width(), title.width() + mMargins.left() + mMargins.right()),
             grid.height() + title.height() };
}

QSize QCPLegend::maximumOuterSizeHint() const
{
    QSize grid = QCPLayoutGrid::maximumOuterSizeHint();
    grid.rheight() = std::min(grid.height() + titleSize().height(), int(QWIDGETSIZE_MAX));
    return grid;
}

/*! \internal

  A convenience function to easily set the QPainter::Antialiased hint on the provided \a painter
  before drawing main legend elements.

  This is the antialiasing state the painter passed to the \ref draw method is in by default.

  This function takes into account the local setting of the antialiasing flag as well as the
  overrides set with \ref QCustomPlot::setAntialiasedElements and \ref
  QCustomPlot::setNotAntialiasedElements.

  \seebaseclassmethod

  \see setAntialiased
*/
void QCPLegend::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    applyAntialiasingHint(painter, mAntialiased, QCP::aeLegend);
}

/*! \internal

  Returns the pen used to paint the border of the legend, taking into account the selection state
  of the legend box.
*/
QPen QCPLegend::getBorderPen() const
{
    return mSelectedParts.testFlag(spLegendBox) ? mSelectedBorderPen : mBorderPen;
}

/*! \internal

  Returns the brush used to paint the background of the legend, taking into account the selection
  state of the legend box.
*/
QBrush QCPLegend::getBrush() const
{
    return mSelectedParts.testFlag(spLegendBox) ? mSelectedBrush : mBrush;
}

/*! \internal

  Draws the legend box with the provided \a painter. The individual legend items are layerables
  themselves, thus are drawn independently.
*/
void QCPLegend::draw(QCPPainter* painter)
{
    // draw background rect:
    painter->setBrush(getBrush());
    painter->setPen(getBorderPen());
    painter->drawRect(mOuterRect);
}

/* inherits documentation from base class */
double QCPLegend::selectTest(const QPointF& pos, bool onlySelectable, QVariant* details) const
{
    if (!mParentPlot)
        return -1;
    if (onlySelectable && !mSelectableParts.testFlag(spLegendBox))
        return -1;

    if (mOuterRect.contains(pos.toPoint()))
    {
        if (details)
            details->setValue(spLegendBox);
        return mParentPlot->selectionTolerance().px * 0.99;
    }
    return -1;
}

/* inherits documentation from base class */
void QCPLegend::selectEvent([[maybe_unused]] QMouseEvent* event, bool additive,
                            const QVariant& details, bool* selectionStateChanged)
{
    mSelectedParts = selectedParts(); // in case item selection has changed
    if (details.value<SelectablePart>() == spLegendBox && mSelectableParts.testFlag(spLegendBox))
    {
        SelectableParts selBefore = mSelectedParts;
        const QPointer<QCPLegend> alive(this);
        setSelectedParts(
            additive ? mSelectedParts ^ spLegendBox
                     : mSelectedParts
                    | spLegendBox); // no need to unset spItems in !additive case, because they will
                                    // be deselected by QCustomPlot (they're normal QCPLayerables
                                    // with own deselectEvent)
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelectedParts != selBefore;
    }
}

/* inherits documentation from base class */
void QCPLegend::deselectEvent(bool* selectionStateChanged)
{
    mSelectedParts = selectedParts(); // in case item selection has changed
    if (mSelectableParts.testFlag(spLegendBox))
    {
        SelectableParts selBefore = mSelectedParts;
        const QPointer<QCPLegend> alive(this);
        setSelectedParts(selectedParts() & ~spLegendBox);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelectedParts != selBefore;
    }
}

/* inherits documentation from base class */
QCP::Interaction QCPLegend::selectionCategory() const
{
    return QCP::iSelectLegend;
}

/* inherits documentation from base class */
QCP::Interaction QCPLegendItem::selectionCategory() const
{
    return QCP::iSelectLegend;
}

/* inherits documentation from base class */
void QCPLegend::initializeOwnedParts(QCustomPlot* parentPlot)
{
    // The title left with the legend; it joins the new plot before the base class sets the
    // legend's layer, whose layerChanged connection reaches the title.
    if (parentPlot && mTitle && !mTitle->parentPlot())
        mTitle->initializeParentPlot(parentPlot);
}

/* inherits documentation from base class */
void QCPLegend::parentPlotInitialized(QCustomPlot* parentPlot)
{
    QCPLayoutGrid::parentPlotInitialized(parentPlot);
    // A legend comes back where a fresh one lands, its rows with it.
    if (parentPlot)
        if (const QCPHandle<QCPLayer> legendLayer = parentPlot->layer(QLatin1String("legend")))
        {
            setLayer(legendLayer);
            for (QCPLayoutElement* row : elements(false))
                if (row->parentPlot() == parentPlot)
                    row->setLayer(legendLayer);
        }
    if (parentPlot && !parentPlot->legend)
        parentPlot->legend = this;
    if (parentPlot && !mTitle && !mPendingTitle.isEmpty())
    {
        makeTitle(std::exchange(mPendingTitle, QString()));
        markLayoutAppearanceDirty();
    }
}
