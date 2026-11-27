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

#include "item-text.h"

#include "../core.h"
#include "../painting/draw-commands.h"

namespace
{
QCP::Pixels toPixels(const QPointF& point)
{
    return { point.x(), point.y() };
}

QCP::Pixels midpoint(const QPointF& first, const QPointF& second)
{
    return { (first.x() + second.x()) * 0.5, (first.y() + second.y()) * 0.5 };
}
} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPItemText
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPItemText
  \brief A text label

  \image html QCPItemText.png "Text example. Blue dotted circles are anchors, solid blue discs are
  positions."

  Its position is defined by the member \a position and the setting of \ref setPositionAlignment.
  The latter controls which part of the text rect shall be aligned with \a position.

  The text alignment itself (i.e. left, center, right) can be controlled with \ref
  setTextAlignment.

  The text may be rotated around the \a position point with \ref setRotation.

  A colour given to \ref setColor is kept whatever the theme; one never given follows the plot's
  theme, read when the item draws.
*/

/*! \fn void QCPItemText::colorChanged(const QColor& color)

  This signal is emitted when \ref color changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::selectedColorChanged(const QColor& selectedColor)

  This signal is emitted when \ref selectedColor changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::penChanged(const QPen& pen)

  This signal is emitted when \ref pen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::selectedPenChanged(const QPen& selectedPen)

  This signal is emitted when \ref selectedPen changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::brushChanged(const QBrush& brush)

  This signal is emitted when \ref brush changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::selectedBrushChanged(const QBrush& selectedBrush)

  This signal is emitted when \ref selectedBrush changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::fontChanged(const QFont& font)

  This signal is emitted when \ref font changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::selectedFontChanged(const QFont& selectedFont)

  This signal is emitted when \ref selectedFont changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::textChanged(const QString& text)

  This signal is emitted when \ref text changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::positionAlignmentChanged(Qt::Alignment positionAlignment)

  This signal is emitted when \ref positionAlignment changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::textAlignmentChanged(Qt::Alignment textAlignment)

  This signal is emitted when \ref textAlignment changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::rotationChanged(double rotation)

  This signal is emitted when \ref rotation changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPItemText::paddingChanged(const QMargins& padding)

  This signal is emitted when \ref padding changes, after the plot delivers its deferred
  signals.
*/

/*!
  Creates a text item and sets default values.

  The item is built without a plot: its positions and anchors have no area until it is placed with
  QCustomPlot::add<T>() or QCPAxisRect::add<T>().
*/
QCPItemText::QCPItemText()
        : QCPItem()
        , position(createPosition(QLatin1String("position")))
        , topLeft(createAnchor(QLatin1String("topLeft"),
                               [this] { return toPixels(anchorPolygon().at(0)); }))
        , top(createAnchor(QLatin1String("top"), [this] {
            const QPolygonF box = anchorPolygon();
            return midpoint(box.at(0), box.at(1));
        }))
        , topRight(createAnchor(QLatin1String("topRight"),
                                [this] { return toPixels(anchorPolygon().at(1)); }))
        , right(createAnchor(QLatin1String("right"), [this] {
            const QPolygonF box = anchorPolygon();
            return midpoint(box.at(1), box.at(2));
        }))
        , bottomRight(createAnchor(QLatin1String("bottomRight"),
                                   [this] { return toPixels(anchorPolygon().at(2)); }))
        , bottom(createAnchor(QLatin1String("bottom"), [this] {
            const QPolygonF box = anchorPolygon();
            return midpoint(box.at(2), box.at(3));
        }))
        , bottomLeft(createAnchor(QLatin1String("bottomLeft"),
                                  [this] { return toPixels(anchorPolygon().at(3)); }))
        , left(createAnchor(QLatin1String("left"), [this] {
            const QPolygonF box = anchorPolygon();
            return midpoint(box.at(3), box.at(0));
        }))
        , mText(QLatin1String("text"))
        , mPositionAlignment(Qt::AlignCenter)
        , mTextAlignment(Qt::AlignTop | Qt::AlignHCenter)
        , mRotation(0)
{
    position->setCoords(0, 0);

    setPen(Qt::NoPen);
    setSelectedPen(Qt::NoPen);
    setBrush(Qt::NoBrush);
    setSelectedBrush(Qt::NoBrush);
}

QCPItemText::~QCPItemText() { }

/*!
  Sets the color of the text. The colour is kept whatever the theme, including one equal to the
  colour currently drawn; \ref colorChanged fires only when the colour drawn changes with it.
  An invalid colour puts the item back to following the theme.
*/
void QCPItemText::setColor(const QColor& color)
{
    const QCPEmissionScope scope(mParentPlot);
    const QColor drawnBefore = this->color();
    mColor = color.isValid() ? std::optional<QColor>(color) : std::nullopt;
    if (this->color() == drawnBefore)
        return;
    update();
    qcpEmit(this, mParentPlot, &QCPItemText::colorChanged, this->color());
}

/*!
  Sets the color of the text that will be used when the item is selected. Like \ref setColor, the
  colour is kept whatever the theme, and an invalid colour follows the theme's selection again.
*/
void QCPItemText::setSelectedColor(const QColor& color)
{
    const QCPEmissionScope scope(mParentPlot);
    const QColor drawnBefore = selectedColor();
    mSelectedColor = color.isValid() ? std::optional<QColor>(color) : std::nullopt;
    if (selectedColor() == drawnBefore)
        return;
    update();
    qcpEmit(this, mParentPlot, &QCPItemText::selectedColorChanged, selectedColor());
}

/*!
  Returns the colour the text is drawn in: the one \ref setColor was given, else the plot's theme
  foreground, else black off a plot.

  A theme deleted while the item still belongs to the plot leaves no foreground to read, so the
  colour is black rather than a call through a dead handle.
*/
QColor QCPItemText::color() const
{
    if (mColor)
        return *mColor;
    const QColor themed = mParentPlot ? mParentPlot->themeForeground() : QColor();
    return themed.isValid() ? themed : QColor(Qt::black);
}

/*!
  As \ref color, for the colour used while the item is selected: the one \ref setSelectedColor
  was given, else the theme's selection, else blue off a plot.
*/
QColor QCPItemText::selectedColor() const
{
    if (mSelectedColor)
        return *mSelectedColor;
    const QColor themed = mParentPlot ? mParentPlot->themeSelection() : QColor();
    return themed.isValid() ? themed : QColor(Qt::blue);
}

/*!
  Sets the pen that will be used do draw a rectangular border around the text. To disable the
  border, set \a pen to Qt::NoPen.

  \see setSelectedPen, setBrush, setPadding
*/
void QCPItemText::setPen(const QPen& pen)
{
    const QCPEmissionScope scope(mParentPlot);
    if (pen == mPen)
        return;
    update();
    mPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemText::penChanged, this->pen());
}

/*!
  Sets the pen that will be used do draw a rectangular border around the text, when the item is
  selected. To disable the border, set \a pen to Qt::NoPen.

  \see setPen
*/
void QCPItemText::setSelectedPen(const QPen& pen)
{
    const QCPEmissionScope scope(mParentPlot);
    if (pen == mSelectedPen)
        return;
    update();
    mSelectedPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemText::selectedPenChanged, selectedPen());
}

/*!
  Sets the brush that will be used do fill the background of the text. To disable the
  background, set \a brush to Qt::NoBrush.

  \see setSelectedBrush, setPen, setPadding
*/
void QCPItemText::setBrush(const QBrush& brush)
{
    const QCPEmissionScope scope(mParentPlot);
    if (brush == mBrush)
        return;
    update();
    mBrush = brush;
    qcpEmit(this, mParentPlot, &QCPItemText::brushChanged, this->brush());
}

/*!
  Sets the brush that will be used do fill the background of the text, when the item is selected. To
  disable the background, set \a brush to Qt::NoBrush.

  \see setBrush
*/
void QCPItemText::setSelectedBrush(const QBrush& brush)
{
    const QCPEmissionScope scope(mParentPlot);
    if (brush == mSelectedBrush)
        return;
    update();
    mSelectedBrush = brush;
    qcpEmit(this, mParentPlot, &QCPItemText::selectedBrushChanged, selectedBrush());
}

/*!
  Sets the font of the text.

  \see setSelectedFont, setColor
*/
void QCPItemText::setFont(const QFont& font)
{
    const QCPEmissionScope scope(mParentPlot);
    if (font == mFont)
        return;
    update();
    mFont = font;
    qcpEmit(this, mParentPlot, &QCPItemText::fontChanged, this->font());
}

/*!
  Sets the font of the text that will be used when the item is selected.

  \see setFont
*/
void QCPItemText::setSelectedFont(const QFont& font)
{
    const QCPEmissionScope scope(mParentPlot);
    if (font == mSelectedFont)
        return;
    update();
    mSelectedFont = font;
    qcpEmit(this, mParentPlot, &QCPItemText::selectedFontChanged, selectedFont());
}

/*!
  Sets the text that will be displayed. Multi-line texts are supported by inserting a line break
  character, e.g. '\n'.

  \see setFont, setColor, setTextAlignment
*/
void QCPItemText::setText(const QString& text)
{
    const QCPEmissionScope scope(mParentPlot);
    if (text == mText)
        return;
    update();
    mText = text;
    qcpEmit(this, mParentPlot, &QCPItemText::textChanged, this->text());
}

/*!
  Sets which point of the text rect shall be aligned with \a position.

  Examples:
  \li If \a alignment is <tt>Qt::AlignHCenter | Qt::AlignTop</tt>, the text will be positioned such
  that the top of the text rect will be horizontally centered on \a position.
  \li If \a alignment is <tt>Qt::AlignLeft | Qt::AlignBottom</tt>, \a position will indicate the
  bottom left corner of the text rect.

  If you want to control the alignment of (multi-lined) text within the text rect, use \ref
  setTextAlignment.
*/
void QCPItemText::setPositionAlignment(Qt::Alignment alignment)
{
    const QCPEmissionScope scope(mParentPlot);
    if (alignment == mPositionAlignment)
        return;
    update();
    mPositionAlignment = alignment;
    qcpEmit(this, mParentPlot, &QCPItemText::positionAlignmentChanged, positionAlignment());
}

/*!
  Controls how (multi-lined) text is aligned inside the text rect (typically Qt::AlignLeft,
  Qt::AlignCenter or Qt::AlignRight).
*/
void QCPItemText::setTextAlignment(Qt::Alignment alignment)
{
    const QCPEmissionScope scope(mParentPlot);
    if (alignment == mTextAlignment)
        return;
    update();
    mTextAlignment = alignment;
    qcpEmit(this, mParentPlot, &QCPItemText::textAlignmentChanged, textAlignment());
}

/*!
  Sets the angle in degrees by which the text (and the text rectangle, if visible) will be rotated
  around \a position.
*/
void QCPItemText::setRotation(double degrees)
{
    const QCPEmissionScope scope(mParentPlot);
    if (degrees == mRotation)
        return;
    update();
    mRotation = degrees;
    qcpEmit(this, mParentPlot, &QCPItemText::rotationChanged, rotation());
}

/*!
  Sets the distance between the border of the text rectangle and the text. The appearance (and
  visibility) of the text rectangle can be controlled with \ref setPen and \ref setBrush.
*/
void QCPItemText::setPadding(const QMargins& padding)
{
    const QCPEmissionScope scope(mParentPlot);
    if (padding == mPadding)
        return;
    update();
    mPadding = padding;
    qcpEmit(this, mParentPlot, &QCPItemText::paddingChanged, this->padding());
}

/*!
  Sets whether the text is measured and drawn through the label renderer (\ref
  QCPTextStyle::mathText), which typesets $...$ spans when the library is built with LaTeX. It is
  on by default, which is how this item has always measured and drawn its text; off, the glyphs
  are measured with the font's own metrics, one pixel narrower and shorter.
*/
void QCPItemText::setMathText(bool mathText)
{
    const QCPEmissionScope scope(mParentPlot);
    if (mathText == mMathText)
        return;
    update();
    mMathText = mathText;
    qcpEmit(this, mParentPlot, &QCPItemText::mathTextChanged, mathText);
}

/* inherits documentation from base class */
/* inherits documentation from base class */
void QCPItemText::setPosition(const QCP::Position& position)
{
    this->position->set(position);
}

/*! \internal

  What the item draws, what its hit test measures and where its anchors sit: one style, so the
  three cannot disagree. The selected variants win while the item is selected.
*/
QCPTextStyle QCPItemText::textStyle() const
{
    QCPTextStyle style;
    style.font = mSelected ? mSelectedFont : mFont;
    style.color = mSelected ? selectedColor() : color();
    style.pen = mSelected ? mSelectedPen : mPen;
    style.brush = mSelected ? mSelectedBrush : mBrush;
    style.alignment = mPositionAlignment;
    style.textFlags = int(Qt::TextDontClip | mTextAlignment);
    style.rotationDegrees = mRotation;
    style.padding = QMarginsF(mPadding);
    // The item has always been measured and drawn through the label renderer; mathText(false) is
    // the plain-font path, one pixel narrower and shorter.
    style.mathText = mMathText;
    return style;
}

/*! \internal

  The text box before rotation, placed as if the position were the origin: the layout puts it around
  that point according to the position alignment, and the caller translates and rotates it.
*/
QSize QCPItemText::glyphSize(const QCPTextStyle& style) const
{
    return mGlyphs.size(style, mText);
}

QRectF QCPItemText::textBoxAtOrigin() const
{
    const QCPTextStyle style = textStyle();
    return QRectF(qcpTextLayout(style, glyphSize(style)).box);
}

/* inherits documentation from base class */
void QCPItemText::draw(QCPDrawContext& context) const
{
    bool snapshot = false;
    const QCP::Position at = position->asPosition(&snapshot);
    if (snapshot) // the position's space had to become pixels: they go stale without a new read
        context.recordEveryFrame();
    const QCPTextStyle style = textStyle();
    context.text(at, mText, style, glyphSize(style));
}

/* inherits documentation from base class */
std::optional<double> QCPItemText::hitTest(QCP::Pixels at, [[maybe_unused]] QVariant* details) const
{
    // The rect may be rotated, so the query point goes into the unrotated frame, where the plain
    // rectDistance applies. An item reports its distance past the selection tolerance too: the
    // plot decides whether it is a hit.
    const QPointF pixels(position->pixelPosition());
    QPointF local(at.x, at.y);
    if (!qFuzzyIsNull(mRotation))
    {
        QTransform inputTransform;
        inputTransform.translate(pixels.x(), pixels.y());
        inputTransform.rotate(-mRotation);
        inputTransform.translate(-pixels.x(), -pixels.y());
        local = inputTransform.map(local);
    }
    QRectF box = textBoxAtOrigin();
    box.moveTopLeft(box.topLeft() + pixels);
    return rectDistance(box, local, true);
}


/*! \internal

  The box around the drawn text, in pixels: the four corners of \ref textBoxAtOrigin, moved to the
  position and turned by the rotation, exactly as the recording draws it.
*/
QPolygonF QCPItemText::anchorPolygon() const
{
    const QPointF pos(position->pixelPosition());
    QTransform transform;
    transform.translate(pos.x(), pos.y());
    if (!qFuzzyIsNull(mRotation))
        transform.rotate(mRotation);
    return transform.map(QPolygonF(textBoxAtOrigin()));
}

/*! \internal

  Returns the point that must be given to the QPainter::drawText function (which expects the top
  left point of the text rect), according to the position \a pos, the text bounding box \a rect and
  the requested \a positionAlignment.


/*! \internal

  Returns the point the text is drawn at, given the position \a pos, the box \a rect and the
  requested \a positionAlignment: the box's top left corner lands there.
*/
QPointF QCPItemText::getTextDrawPoint(const QPointF& pos, const QRectF& rect,
                                      Qt::Alignment positionAlignment) const
{
    if (positionAlignment == 0 || positionAlignment == (Qt::AlignLeft | Qt::AlignTop))
        return pos;

    QPointF result = pos; // start at top left
    if (positionAlignment.testFlag(Qt::AlignHCenter))
        result.rx() -= rect.width() / 2.0;
    else if (positionAlignment.testFlag(Qt::AlignRight))
        result.rx() -= rect.width();
    if (positionAlignment.testFlag(Qt::AlignVCenter))
        result.ry() -= rect.height() / 2.0;
    else if (positionAlignment.testFlag(Qt::AlignBottom))
        result.ry() -= rect.height();
    return result;
}
