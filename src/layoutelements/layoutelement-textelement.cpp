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

#include "layoutelement-textelement.h"

#include "../axis/labelrenderer.h"

#include "../core.h"
#include "../misuse.h"
#include "../painting/painter.h"

#include <QStyle>

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPTextElement
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPTextElement
  \brief A layout element displaying a text

  The text may be specified with \ref setText, the formatting can be controlled with \ref setFont,
  \ref setTextColor, and \ref setTextFlags.

  A text element can be added as follows:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcptextelement-creation

  A subclass that overrides connectNotify must call this class's connectNotify: it tells the plot
  that a slot may keep an input event, so the Python bindings can end that event's wrapper after
  its signals (see setInputEventHandler). The bindings do not let Python override it.
*/

/*! \fn void QCPTextElement::textChanged(const QString& text)

  This signal is emitted when \ref text changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPTextElement::fontChanged(const QFont& font)

  This signal is emitted when \ref font changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPTextElement::textColorChanged(const QColor& textColor)

  This signal is emitted when \ref textColor changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPTextElement::selectedFontChanged(const QFont& selectedFont)

  This signal is emitted when \ref selectedFont changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPTextElement::selectedTextColorChanged(const QColor& selectedTextColor)

  This signal is emitted when \ref selectedTextColor changes, after the plot delivers its deferred
  signals.
*/

/* start documentation of signals */

/*! \fn void QCPTextElement::selectionChanged()

  This signal is emitted when the selection state has changed, either by user interaction or by a
  direct call to \ref setSelected. The slot reads \ref selected.

  \see setSelected, setSelectable
*/

/*! \fn void QCPTextElement::selectableChanged()

  This signal is emitted when the selectability of this text element has changed. The slot reads
  \ref selectable.
*/

/*! \fn void QCPTextElement::clicked(QMouseEvent *event)

  This signal is emitted when the text element is clicked.

  \see doubleClicked, selectTest
*/

/*! \fn void QCPTextElement::doubleClicked(QMouseEvent *event)

  This signal is emitted when the text element is double clicked.

  \see clicked, selectTest
*/

/* end documentation of signals */

/*! \fn void QCPTextElement::textFlagsChanged(int textFlags)

  This signal is emitted when \ref textFlags changes, after the plot delivers its deferred
  signals.
*/

/*! \overload

  Creates a new QCPTextElement instance and sets default values. The initial text is empty (\ref
  setText).
*/
void QCPTextElement::connectNotify(const QMetaMethod& signal)
{
    if (mParentPlot)
        mParentPlot->watchInputConnection(signal);
    QCPLayoutElement::connectNotify(signal);
}

QCPTextElement::QCPTextElement(QCustomPlot* parentPlot)
        : QCPLayoutElement(parentPlot)
        , mText()
        , mTextFlags(Qt::AlignCenter)
        , mFont(QFont(QLatin1String("sans serif"), 12))
        , // will be taken from parentPlot if available, see below
        mTextColor(Qt::black)
        , mSelectedFont(QFont(QLatin1String("sans serif"), 12))
        , // will be taken from parentPlot if available, see below
        mSelectedTextColor(Qt::blue)
        , mSelectable(false)
        , mSelected(false)
{
    if (parentPlot)
    {
        mFont = parentPlot->font();
        mSelectedFont = parentPlot->font();
    }
    setMargins(QMargins(2, 2, 2, 2));
}

/*! \overload

  Creates a new QCPTextElement instance and sets default values.

  The initial text is set to \a text.
*/
QCPTextElement::QCPTextElement(QCustomPlot* parentPlot, const QString& text)
        : QCPLayoutElement(parentPlot)
        , mText(text)
        , mTextFlags(Qt::AlignCenter)
        , mFont(QFont(QLatin1String("sans serif"), 12))
        , // will be taken from parentPlot if available, see below
        mTextColor(Qt::black)
        , mSelectedFont(QFont(QLatin1String("sans serif"), 12))
        , // will be taken from parentPlot if available, see below
        mSelectedTextColor(Qt::blue)
        , mSelectable(false)
        , mSelected(false)
{
    if (parentPlot)
    {
        mFont = parentPlot->font();
        mSelectedFont = parentPlot->font();
    }
    setMargins(QMargins(2, 2, 2, 2));
}

/*! \overload

  Creates a new QCPTextElement instance and sets default values.

  The initial text is set to \a text with \a pointSize.
*/
QCPTextElement::QCPTextElement(QCustomPlot* parentPlot, const QString& text, double pointSize)
        : QCPLayoutElement(parentPlot)
        , mText(text)
        , mTextFlags(Qt::AlignCenter)
        , mFont(QFont(QLatin1String("sans serif"), int(pointSize)))
        , // will be taken from parentPlot if available, see below
        mTextColor(Qt::black)
        , mSelectedFont(QFont(QLatin1String("sans serif"), int(pointSize)))
        , // will be taken from parentPlot if available, see below
        mSelectedTextColor(Qt::blue)
        , mSelectable(false)
        , mSelected(false)
{
    mFont.setPointSizeF(pointSize); // set here again as floating point, because constructor above
                                    // only takes integer
    if (parentPlot)
    {
        mFont = parentPlot->font();
        mFont.setPointSizeF(pointSize);
        mSelectedFont = parentPlot->font();
        mSelectedFont.setPointSizeF(pointSize);
    }
    setMargins(QMargins(2, 2, 2, 2));
}

/*! \overload

  Creates a new QCPTextElement instance and sets default values.

  The initial text is set to \a text with \a pointSize and the specified \a fontFamily.
*/
QCPTextElement::QCPTextElement(QCustomPlot* parentPlot, const QString& text,
                               const QString& fontFamily, double pointSize)
        : QCPLayoutElement(parentPlot)
        , mText(text)
        , mTextFlags(Qt::AlignCenter)
        , mFont(QFont(fontFamily, int(pointSize)))
        , mTextColor(Qt::black)
        , mSelectedFont(QFont(fontFamily, int(pointSize)))
        , mSelectedTextColor(Qt::blue)
        , mSelectable(false)
        , mSelected(false)
{
    mFont.setPointSizeF(pointSize); // set here again as floating point, because constructor above
                                    // only takes integer
    setMargins(QMargins(2, 2, 2, 2));
}

/*! \overload

  Creates a new QCPTextElement instance and sets default values.

  The initial text is set to \a text with the specified \a font.
*/
QCPTextElement::QCPTextElement(QCustomPlot* parentPlot, const QString& text, const QFont& font)
        : QCPLayoutElement(parentPlot)
        , mText(text)
        , mTextFlags(Qt::AlignCenter)
        , mFont(font)
        , mTextColor(Qt::black)
        , mSelectedFont(font)
        , mSelectedTextColor(Qt::blue)
        , mSelectable(false)
        , mSelected(false)
{
    setMargins(QMargins(2, 2, 2, 2));
}

/*!
  Sets the text that will be displayed to \a text. Multiple lines can be created by insertion of
  "\n".

  \see setFont, setTextColor, setTextFlags
*/
void QCPTextElement::setText(const QString& text)
{
    if (text == mText)
        return;
    update();
    mText = text;
    qcpEmit(this, mParentPlot, &QCPTextElement::textChanged, this->text());
}

/*!
  Sets options for text alignment and wrapping behaviour. \a flags is a bitwise OR-combination of
  \c Qt::AlignmentFlag and \c Qt::TextFlag enums.

  Possible enums are:
  - Qt::AlignLeft
  - Qt::AlignRight
  - Qt::AlignHCenter
  - Qt::AlignJustify
  - Qt::AlignTop
  - Qt::AlignBottom
  - Qt::AlignVCenter
  - Qt::AlignCenter
  - Qt::TextDontClip
  - Qt::TextSingleLine
  - Qt::TextExpandTabs
  - Qt::TextShowMnemonic
  - Qt::TextWordWrap
  - Qt::TextIncludeTrailingSpaces
*/
void QCPTextElement::setTextFlags(int flags)
{
    if (flags == mTextFlags)
        return;
    update();
    mTextFlags = flags;
    qcpEmit(this, mParentPlot, &QCPTextElement::textFlagsChanged, textFlags());
}

/*!
  Sets the \a font of the text.

  \see setTextColor, setSelectedFont
*/
void QCPTextElement::setFont(const QFont& font)
{
    if (font == mFont)
        return;
    update();
    mFont = font;
    qcpEmit(this, mParentPlot, &QCPTextElement::fontChanged, this->font());
}

/*!
  Sets the \a color of the text.

  \see setFont, setSelectedTextColor
*/
void QCPTextElement::setTextColor(const QColor& color)
{
    if (color == mTextColor)
        return;
    update();
    mTextColor = color;
    qcpEmit(this, mParentPlot, &QCPTextElement::textColorChanged, textColor());
}

/*!
  Sets the \a font of the text that will be used if the text element is selected (\ref setSelected).

  \see setFont
*/
void QCPTextElement::setSelectedFont(const QFont& font)
{
    if (font == mSelectedFont)
        return;
    update();
    mSelectedFont = font;
    qcpEmit(this, mParentPlot, &QCPTextElement::selectedFontChanged, selectedFont());
}

/*!
  Sets the \a color of the text that will be used if the text element is selected (\ref
  setSelected).

  \see setTextColor
*/
void QCPTextElement::setSelectedTextColor(const QColor& color)
{
    if (color == mSelectedTextColor)
        return;
    update();
    mSelectedTextColor = color;
    qcpEmit(this, mParentPlot, &QCPTextElement::selectedTextColorChanged, selectedTextColor());
}

/*!
  Sets whether the user may select this text element.

  Note that even when \a selectable is set to \ref QCP::stNone, the selection state may be changed
  programmatically via \ref setSelected.

  A text element is either wholly selectable or not at all, so any other \ref QCP::SelectionType is
  refused through the misuse channel.
*/
void QCPTextElement::setSelectable(QCP::SelectionType selectable)
{
    QCP_CHECK_OR_RETURN(selectable == QCP::stNone || selectable == QCP::stWhole,
                        "a text element is either stNone or stWhole selectable");
    const bool selectableWhole = selectable == QCP::stWhole;
    if (mSelectable != selectableWhole)
    {
        mSelectable = selectableWhole;
        qcpEmit(this, mParentPlot, &QCPTextElement::selectableChanged);
    }
}

/*!
  Sets the selection state of this text element to \a selected. If the selection has changed, \ref
  selectionChanged is emitted.

  Note that this function can change the selection state independently of the current \ref
  setSelectable state.
*/
void QCPTextElement::setSelected(bool selected)
{
    if (mSelected == selected)
        return;
    update();
    mSelected = selected;
    qcpEmit(this, mParentPlot, &QCPTextElement::selectionChanged);
}

/* inherits documentation from base class */
void QCPTextElement::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    applyAntialiasingHint(painter, mAntialiased, QCP::aeOther);
}

/* inherits documentation from base class */
void QCPTextElement::draw(QCPPainter* painter)
{
    const QCPLabelRenderer* renderer = &QCPLabelRenderer::defaultRenderer();
    if (!renderer)
    {
        painter->setFont(mainFont());
        painter->setPen(QPen(mainTextColor()));
        painter->drawText(mRect, mTextFlags, mText, &mTextBoundingRect);
        return;
    }
    // The out-parameter drawText fills is what selectTest hit-tests against, so
    // it has to be kept up to date on this path too.
    mTextBoundingRect = QStyle::alignedRect(Qt::LeftToRight, Qt::Alignment(mTextFlags),
                                            renderer->measure(mainFont(), mText), mRect);
    QCPLabelRenderer::drawWith(renderer, painter, mRect, mainFont(), mainTextColor(), mText,
                               mTextFlags);
}

/* inherits documentation from base class */
QSize QCPTextElement::minimumOuterSizeHint() const
{
    QSize result(QCPLabelRenderer::measureWith(&QCPLabelRenderer::defaultRenderer(), mFont, mText));
    result.rwidth() += mMargins.left() + mMargins.right();
    result.rheight() += mMargins.top() + mMargins.bottom();
    return result;
}

/* inherits documentation from base class */
QSize QCPTextElement::maximumOuterSizeHint() const
{
    QSize result(QCPLabelRenderer::measureWith(&QCPLabelRenderer::defaultRenderer(), mFont, mText));
    result.setWidth(QWIDGETSIZE_MAX);
    result.rheight() += mMargins.top() + mMargins.bottom();
    return result;
}

/* inherits documentation from base class */
void QCPTextElement::selectEvent([[maybe_unused]] QMouseEvent* event, bool additive,
                                 [[maybe_unused]] const QVariant& details,
                                 bool* selectionStateChanged)
{
    if (mSelectable)
    {
        bool selBefore = mSelected;
        const QPointer<QCPTextElement> alive(this);
        setSelected(additive ? !mSelected : true);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelected != selBefore;
    }
}

/* inherits documentation from base class */
void QCPTextElement::deselectEvent(bool* selectionStateChanged)
{
    if (mSelectable)
    {
        bool selBefore = mSelected;
        const QPointer<QCPTextElement> alive(this);
        setSelected(false);
        if (selectionStateChanged)
            *selectionStateChanged = !alive || mSelected != selBefore;
    }
}

/*!
  Returns 0.99*selectionTolerance (see \ref QCustomPlot::setSelectionTolerance) when \a pos is
  within the bounding box of the text element's text. Note that this bounding box is updated in the
  draw call.

  If \a pos is outside the text's bounding box or if \a onlySelectable is true and this text
  element is not selectable (\ref setSelectable), returns -1.

  \seebaseclassmethod
*/
double QCPTextElement::selectTest(const QPointF& pos, bool onlySelectable,
                                  [[maybe_unused]] QVariant* details) const
{
    if (onlySelectable && !mSelectable)
        return -1;

    if (mTextBoundingRect.contains(pos.toPoint()))
        return mParentPlot->selectionTolerance().px * 0.99;
    else
        return -1;
}

/*!
  Accepts the mouse event in order to emit the according click signal in the \ref
  mouseReleaseEvent.

  \seebaseclassmethod
*/
void QCPTextElement::mousePressEvent(QMouseEvent* event, [[maybe_unused]] const QVariant& details)
{
    event->accept();
}

/*!
  Emits the \ref clicked signal if the cursor hasn't moved by more than a few pixels since the \ref
  mousePressEvent.

  \seebaseclassmethod
*/
void QCPTextElement::mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos)
{
    if ((QPointF(event->pos()) - startPos).manhattanLength() <= 3)
        qcpEmit(this, mParentPlot, &QCPTextElement::clicked, event);
}

/*!
  Emits the \ref doubleClicked signal.

  \seebaseclassmethod
*/
void QCPTextElement::mouseDoubleClickEvent(QMouseEvent* event,
                                           [[maybe_unused]] const QVariant& details)
{
    qcpEmit(this, mParentPlot, &QCPTextElement::doubleClicked, event);
}

/*! \internal

  Returns the main font to be used. This is mSelectedFont if \ref setSelected is set to
  <tt>true</tt>, else mFont is returned.
*/
QFont QCPTextElement::mainFont() const
{
    return mSelected ? mSelectedFont : mFont;
}

/*! \internal

  Returns the main color to be used. This is mSelectedTextColor if \ref setSelected is set to
  <tt>true</tt>, else mTextColor is returned.
*/
QColor QCPTextElement::mainTextColor() const
{
    return mSelected ? mSelectedTextColor : mTextColor;
}
