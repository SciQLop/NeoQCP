/***************************************************************************
**                                                                        **
**  QCustomPlot, an easy to use, modern plotting widget for Qt            **
**  Copyright (C) 2011-2022 Emanuel Eichhammer                           **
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
**  along with this program.  If not, see <http://www.gnu.org/licenses/>. **
**                                                                        **
****************************************************************************/
#include "item-axis-tag.h"

#include "../axis/axisticker.h"
#include "../core.h"
#include "../items/item.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../painting/draw-context.h"
#include "../theme.h"
#include <QFontMetricsF>
#include <QLocale>
#include <QTransform>
#include <cmath>
#include <span>
#include <utility>
#include <vector>

namespace
{
constexpr double kHeadLength = 6.0;
constexpr double kSidePadding = 2.0;

QSizeF rotatedLabelSize(const QString& text, const QFont& font, QCP::Degrees rotation)
{
    const QFontMetricsF metrics(font);
    QRectF bounds = metrics.boundingRect(text);
    if (!qFuzzyIsNull(rotation.degrees))
    {
        QTransform transform;
        transform.rotate(-rotation.degrees);
        bounds = transform.mapRect(bounds);
    }
    return QSizeF(bounds.width(), bounds.height());
}

//! The greatest extent of the axis' tick labels in the direction across the axis.
double tickLabelAcrossExtent(const QCPAxis& axis, bool vertical)
{
    if (!axis.tickLabels() || axis.tickLabelSide() != QCPAxis::lsOutside)
        return 0.0;
    double extent = 0.0;
    const QFont font = axis.tickLabelFont();
    const QCP::Degrees rotation = axis.tickLabelRotation();
    for (const QString& label : axis.tickVectorLabels())
    {
        const QSizeF size = rotatedLabelSize(label, font, rotation);
        extent = qMax(extent, vertical ? size.width() : size.height());
    }
    return extent;
}

QString superscriptNumber(const QString& text)
{
    static constexpr char16_t superscripts[] { 0x2070, 0x00B9, 0x00B2, 0x00B3, 0x2074,
                                               0x2075, 0x2076, 0x2077, 0x2078, 0x2079 };
    QString result;
    result.reserve(text.size());
    for (const QChar ch : text)
    {
        if (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))
            result.append(QChar(superscripts[ch.digitValue()]));
        else if (ch == QLatin1Char('-'))
            result.append(QChar(0x207B));
        else if (ch == QLatin1Char('+'))
            result.append(QChar(0x207A));
        else
            result.append(ch);
    }
    return result;
}

QString axisStyleLabel(const QString& text, const QCP::NumberFormat& format, bool abbreviate,
                       const QLocale& locale)
{
    if (!format.beautiful)
        return text;
    const qcp::NumberLabelParts parts
        = qcp::splitNumberLabel(text, QString(locale.exponential()), true, abbreviate,
                                format.multiplyCross);
    if (!parts.beautified)
        return text;
    return parts.basePart + superscriptNumber(parts.expPart) + parts.suffixPart;
}

QColor defaultTextColor(const QCPTheme* theme, const QCustomPlot* plot)
{
    QColor color = theme ? theme->background() : QColor();
    if (!color.isValid() && plot)
        color = plot->themeBackground();
    return color.isValid() ? color : QColor(Qt::white);
}

QBrush defaultBrush(const QCPAxis* axis, const QCPTheme* theme, const QCustomPlot* plot)
{
    QColor color = axis ? axis->basePen().color() : QColor();
    if (!color.isValid() && theme)
        color = theme->foreground();
    if (!color.isValid() && plot)
        color = plot->themeForeground();
    return QBrush(color.isValid() ? color : QColor(Qt::black));
}

QBrush defaultSelectedBrush(const QCPAxis* axis, const QCPTheme* theme, const QCustomPlot* plot)
{
    QColor color;
    if (axis)
    {
        color = axis->selectedBasePen().color();
        if (!color.isValid())
            color = axis->basePen().color();
    }
    if (!color.isValid() && theme)
        color = theme->selection();
    if (!color.isValid() && plot)
        color = plot->themeSelection();
    return QBrush(color.isValid() ? color : QColor(Qt::blue));
}

const QCPTheme* plotTheme(const QCustomPlot* plot)
{
    return plot ? plot->theme().get() : nullptr;
}
} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPItemAxisTag
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPItemAxisTag
  \brief An arrow-shaped label on an axis, following one value of it.

  QCPAxis::addTag() makes one. The item sits outside the axis rect over the tick labels, points at
  the value on the axis line, and hides while the value is out of the axis range or has no place
  on a logarithmic axis.

  It has the style of the text item: \ref setPen, \ref setBrush, \ref setFont, \ref setColor and
  their selected twins. Without a style the body is filled with the axis' base pen colour and the
  text is written in the theme's background colour. \ref setText overrides the label; an empty
  text shows the value as the axis would label it.
*/

/*! \fn void QCPItemAxisTag::colorChanged(const QColor& color)
  This signal is emitted when \ref color changes.
*/

/*! \fn void QCPItemAxisTag::selectedColorChanged(const QColor& selectedColor)
  This signal is emitted when \ref selectedColor changes.
*/

/*! \fn void QCPItemAxisTag::penChanged(const QPen& pen)
  This signal is emitted when \ref pen changes.
*/

/*! \fn void QCPItemAxisTag::selectedPenChanged(const QPen& selectedPen)
  This signal is emitted when \ref selectedPen changes.
*/

/*! \fn void QCPItemAxisTag::brushChanged(const QBrush& brush)
  This signal is emitted when \ref brush changes.
*/

/*! \fn void QCPItemAxisTag::selectedBrushChanged(const QBrush& selectedBrush)
  This signal is emitted when \ref selectedBrush changes.
*/

/*! \fn void QCPItemAxisTag::fontChanged(const QFont& font)
  This signal is emitted when \ref font changes.
*/

/*! \fn void QCPItemAxisTag::selectedFontChanged(const QFont& selectedFont)
  This signal is emitted when \ref selectedFont changes.
*/

/*! \fn void QCPItemAxisTag::textChanged(const QString& text)
  This signal is emitted when \ref text changes.
*/

/*! \fn void QCPItemAxisTag::valueChanged(double value)
  This signal is emitted when \ref value changes.
*/

QCPItemAxisTag::QCPItemAxisTag()
        : QCPItem()
        , position(createPosition(QStringLiteral("position")))
{
    raw(position)->setCoords(0, 0);
    mPen = QPen(Qt::NoPen);
    mSelectedPen = QPen(Qt::NoPen);
}

QCPAxis* QCPItemAxisTag::targetAxis() const
{
    return mAxis.read(nullptr, nullptr).live();
}

QCPHandle<QCPAxis> QCPItemAxisTag::axis() const
{
    return mAxis;
}

QColor QCPItemAxisTag::color() const
{
    return mColor ? *mColor : defaultTextColor(plotTheme(mParentPlot), mParentPlot);
}

QColor QCPItemAxisTag::selectedColor() const
{
    return mSelectedColor ? *mSelectedColor : defaultTextColor(plotTheme(mParentPlot), mParentPlot);
}

QBrush QCPItemAxisTag::brush() const
{
    return mBrush ? *mBrush : defaultBrush(targetAxis(), plotTheme(mParentPlot), mParentPlot);
}

QBrush QCPItemAxisTag::selectedBrush() const
{
    return mSelectedBrush ? *mSelectedBrush
                          : defaultSelectedBrush(targetAxis(), plotTheme(mParentPlot), mParentPlot);
}

void QCPItemAxisTag::setColor(const QColor& color)
{
    const QCPEmissionScope scope;
    const QColor before = this->color();
    mColor = color.isValid() ? std::optional<QColor>(color) : std::nullopt;
    if (this->color() == before)
        return;
    update();
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::colorChanged, this->color());
}

void QCPItemAxisTag::setSelectedColor(const QColor& color)
{
    const QCPEmissionScope scope;
    const QColor before = selectedColor();
    mSelectedColor = color.isValid() ? std::optional<QColor>(color) : std::nullopt;
    if (selectedColor() == before)
        return;
    update();
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::selectedColorChanged, selectedColor());
}

void QCPItemAxisTag::setPen(const QPen& pen)
{
    const QCPEmissionScope scope;
    if (pen == mPen)
        return;
    update();
    mPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::penChanged, mPen);
}

void QCPItemAxisTag::setSelectedPen(const QPen& pen)
{
    const QCPEmissionScope scope;
    if (pen == mSelectedPen)
        return;
    update();
    mSelectedPen = pen;
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::selectedPenChanged, mSelectedPen);
}

void QCPItemAxisTag::setBrush(const QBrush& brush)
{
    const QCPEmissionScope scope;
    if (mBrush && *mBrush == brush)
        return;
    update();
    mBrush = brush;
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::brushChanged, this->brush());
}

void QCPItemAxisTag::setSelectedBrush(const QBrush& brush)
{
    const QCPEmissionScope scope;
    if (mSelectedBrush && *mSelectedBrush == brush)
        return;
    update();
    mSelectedBrush = brush;
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::selectedBrushChanged, selectedBrush());
}

void QCPItemAxisTag::setFont(const QFont& font)
{
    const QCPEmissionScope scope;
    if (font == mFont)
        return;
    update();
    mFont = font;
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::fontChanged, mFont);
}

void QCPItemAxisTag::setSelectedFont(const QFont& font)
{
    const QCPEmissionScope scope;
    if (font == mSelectedFont)
        return;
    update();
    mSelectedFont = font;
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::selectedFontChanged, mSelectedFont);
}

void QCPItemAxisTag::setText(const QString& text)
{
    const QCPEmissionScope scope;
    if (text == mText)
        return;
    update();
    mText = text;
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::textChanged, mText);
}

void QCPItemAxisTag::setValue(double value)
{
    const QCPEmissionScope scope;
    if (value == mValue)
        return;
    mValue = value;
    applyValueToPosition();
    update();
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::valueChanged, mValue);
}

void QCPItemAxisTag::setFormat(const QCP::NumberFormat& format)
{
    const QCPEmissionScope scope;
    if (mFormat && *mFormat == format)
        return;
    mFormat = format;
    update();
    qcpEmit(this, mParentPlot, &QCPItemAxisTag::formatChanged);
}

void QCPItemAxisTag::applyValueToPosition()
{
    QCPAxis* const axis = targetAxis();
    if (!axis)
        return;
    QCPItemPosition* const pos = raw(position);
    if (axis->orientation() == Qt::Vertical)
        pos->setCoords(pos->coords().x(), mValue);
    else
        pos->setCoords(mValue, pos->coords().y());
}

bool QCPItemAxisTag::axisShowsValue(const QCPAxis& axis) const
{
    if (!std::isfinite(mValue))
        return false;
    const QCPRange range = axis.range();
    const double low = qMin(range.lower, range.upper);
    const double high = qMax(range.lower, range.upper);
    if (mValue < low || mValue > high)
        return false;
    return std::isfinite(axis.coordToPixel(mValue));
}

QString QCPItemAxisTag::labelFor(const QCPAxis& axis, const QLocale& locale) const
{
    if (!mText.isEmpty())
        return mText;
    const bool abbreviate = !axis.scale().isLinear();
    if (mFormat)
    {
        const QString raw = locale.toString(mValue, mFormat->format, axis.mNumberPrecision);
        return axisStyleLabel(raw, *mFormat, abbreviate, locale);
    }
    if (const QSharedPointer<QCPAxisTicker> ticker = axis.ticker())
    {
        const QString raw
            = ticker->getTickLabel(mValue, locale, axis.mNumberFormatChar, axis.mNumberPrecision);
        if (!raw.isEmpty())
            return axisStyleLabel(
                raw,
                QCP::NumberFormat { axis.mNumberFormatChar.toLatin1(), axis.mNumberBeautifulPowers,
                                    axis.mAxisPainter->numberMultiplyCross },
                abbreviate, locale);
    }
    const QCP::NumberFormat format { axis.mNumberFormatChar.toLatin1(),
                                     axis.mNumberBeautifulPowers,
                                     axis.mAxisPainter->numberMultiplyCross };
    return axisStyleLabel(
        locale.toString(mValue, format.format, axis.mNumberPrecision), format, abbreviate, locale);
}

quint64 QCPItemAxisTag::dependencyRevision() const
{
    const QCPAxis* const axis = targetAxis();
    const double labelExtent
        = axis ? tickLabelAcrossExtent(*axis, axis->orientation() == Qt::Vertical) : 0.0;
    return qHashMulti(labelExtent, axis, QCPItem::dependencyRevision());
}

QCP::AnchorOffset QCPItemAxisTag::anchoredAt(QCP::PixelOffset offset) const
{
    const QCPItemAnchorOps anchor(const_cast<QCPItemAxisTag*>(this),
                                  static_cast<QCPItemPosition*>(raw(position)));
    return anchor + offset;
}

void QCPItemAxisTag::detachAxis()
{
    for (const QMetaObject::Connection& link : std::exchange(mLinks, { }))
        disconnect(link);
    mAxis = QCPHandle<QCPAxis>();
}

void QCPItemAxisTag::didLeavePlot()
{
    detachAxis();
}

void QCPItemAxisTag::removeFromPlot()
{
    if (mRemoved)
        return;
    mRemoved = true;
    if (mParentPlot && !qcp::detail::goingAway(mParentPlot))
        mParentPlot->removeItem(QCPHandle<QCPItem>(this));
}

void QCPItemAxisTag::bindToAxis(QCPAxis* axis, QCPAxisRect* rect)
{
    detachAxis();
    if (!axis || !rect)
        return;
    mAxis = QCPHandle<QCPAxis>(axis);
    QCPItemPosition* const pos = raw(position);
    const bool vertical = axis->orientation() == Qt::Vertical;
    QCPAxis* partner = nullptr;
    if (vertical)
    {
        partner = rect->axis(QCPAxis::atBottom).get();
        if (!partner)
            partner = rect->axis(QCPAxis::atTop).get();
    }
    else
    {
        partner = rect->axis(QCPAxis::atLeft).get();
        if (!partner)
            partner = rect->axis(QCPAxis::atRight).get();
    }
    pos->setArea(QCPHandle<QCPArea>(rect));
    if (vertical)
    {
        pos->setAxes(QCPHandle<QCPAxis>(partner), QCPHandle<QCPAxis>(axis));
        pos->setTypeX(QCPItemPosition::ptAxisRectRatio);
        pos->setTypeY(QCPItemPosition::ptPlotCoords);
        pos->setCoords(axis->axisType() == QCPAxis::atLeft ? 0.0 : 1.0, mValue);
    }
    else
    {
        pos->setAxes(QCPHandle<QCPAxis>(axis), QCPHandle<QCPAxis>(partner));
        pos->setTypeX(QCPItemPosition::ptPlotCoords);
        pos->setTypeY(QCPItemPosition::ptAxisRectRatio);
        pos->setCoords(mValue, axis->axisType() == QCPAxis::atTop ? 0.0 : 1.0);
    }

    const auto refresh = [this] { update(); };
    mLinks << connect(axis, &QCPAxis::rangeChanged, this,
                      [this]
                      {
                          const QCPAxis* const current = targetAxis();
                          if (!current)
                              return;
                          const QCPRange range = current->range();
                          const double span = qAbs(range.upper - range.lower);
                          if (!qFuzzyCompare(span, mRecordedSpan)
                              || axisShowsValue(*current) != mRecordedVisible)
                              update();
                      });
    mLinks << connect(axis, &QCPAxis::scaleChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::rangeReversedChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::tickLabelFontChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::tickLabelPaddingChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::tickLengthOutChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::subTickLengthOutChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::tickLabelRotationChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::tickLabelSideChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::numberFormatChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::numberPrecisionChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::tickerChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::tickLabelsChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::basePenChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::selectedBasePenChanged, this, refresh);
    mLinks << connect(axis, &QCPAxis::offsetChanged, this, refresh);
    mLinks << connect(axis, &QCPLayerable::visibleChanged, this, refresh);
    mLinks << connect(rect, &QCPLayoutElement::outerRectChanged, this, refresh);
    mLinks << connect(rect, &QCPLayoutElement::marginsChanged, this, refresh);
    mLinks << connect(rect, &QCPLayerable::visibleChanged, this, refresh);
    mLinks << connect(rect, &QCPAxisRect::axisRemoved, this,
                      [this, axis](QCPAxis* removed)
                      {
                          if (removed == axis)
                              removeFromPlot();
                      });
    mLinks << connect(axis, &QObject::destroyed, this,
                      [this, axis](QObject* object)
                      {
                          if (object == axis)
                              removeFromPlot();
                      });
    mLinks << connect(rect, &QObject::destroyed, this, [this] { removeFromPlot(); });
}

void QCPItemAxisTag::draw(QCPDrawContext& context) const
{
    const QCPAxis* const axis = targetAxis();
    if (!axis || !mParentPlot || qcp::detail::goingAway(axis)
        || qcp::detail::goingAway(mParentPlot))
        return;
    QCPAxisRect* const rect = axis->axisRect().get();
    if (!rect || !axis->visible() || !rect->visible())
        return;

    const QCPRange range = axis->range();
    mRecordedSpan = qAbs(range.upper - range.lower);
    mRecordedVisible = axisShowsValue(*axis);
    if (!mRecordedVisible)
        return;

    const QCPAxis::AxisType type = axis->axisType();
    const bool vertical = axis->orientation() == Qt::Vertical;
    if (!vertical && type != QCPAxis::atTop && type != QCPAxis::atBottom)
        return;
    if (vertical && type != QCPAxis::atLeft && type != QCPAxis::atRight)
        return;

    const QString label = labelFor(*axis, mParentPlot->locale());
    if (label.isEmpty())
        return;

    const QCPTheme& theme = context.theme();
    const QColor textColor = mSelected ? (mSelectedColor ? *mSelectedColor
                                                         : defaultTextColor(&theme, mParentPlot))
                                       : (mColor ? *mColor
                                                 : defaultTextColor(&theme, mParentPlot));
    const QPen stroke = mSelected ? mSelectedPen : mPen;
    const QBrush fill
        = mSelected ? (mSelectedBrush ? *mSelectedBrush
                                      : defaultSelectedBrush(axis, &theme, mParentPlot))
                    : (mBrush ? *mBrush : defaultBrush(axis, &theme, mParentPlot));

    QCPTextStyle style;
    style.font = mSelected ? mSelectedFont : mFont;
    style.color = textColor;
    style.pen = QPen(Qt::NoPen);
    style.brush = QBrush(Qt::NoBrush);
    style.alignment = Qt::AlignCenter;
    style.textFlags = int(Qt::AlignCenter);
    style.rotation = QCP::Degrees { 0 };
    style.padding = QMarginsF(kSidePadding, kSidePadding, kSidePadding, kSidePadding);
    style.mathText = true;
    const QSize glyphs = mGlyphs.size(style, label);
    const double textWidth = glyphs.width();
    const double textHeight = glyphs.height();

    const QRect inner = rect->rect();
    if (inner.isEmpty())
        return;
    const double offset = axis->offset().px;
    const double acrossLabels = tickLabelAcrossExtent(*axis, vertical);
    const double tickOut = qMax(axis->tickLengthOut().px, axis->subTickLengthOut().px);
    const double padding = axis->tickLabelPadding().px;
    const double labelExtent = acrossLabels > 0.0 ? tickOut + padding + acrossLabels : 0.0;

    const QPointF anchorPixel = raw(position)->pixelPosition();
    if (!std::isfinite(anchorPixel.x()) || !std::isfinite(anchorPixel.y()))
        return;

    const auto anchorPoint = [this, anchorPixel](const QPointF& point)
    {
        return anchoredAt(QCP::PixelOffset { point.x() - anchorPixel.x(),
                                             point.y() - anchorPixel.y() });
    };

    std::vector<QCP::Position> polygon;
    QPointF textCentre;
    if (vertical)
    {
        const double thickness = textHeight + 2.0 * kSidePadding;
        const double halfThickness = thickness / 2.0;
        const double crossLength
            = qMax(labelExtent, textWidth + 2.0 * kSidePadding + kHeadLength);
        const bool left = type == QCPAxis::atLeft;
        const double axisX = left ? inner.left() - offset : inner.right() + offset;
        const double valueY = axis->coordToPixel(mValue);
        const double direction = left ? -1.0 : 1.0;
        const double baseX = axisX + direction * kHeadLength;
        const double outerX = axisX + direction * crossLength;
        polygon = { anchorPoint(QPointF(axisX, valueY)),
                    anchorPoint(QPointF(baseX, valueY - halfThickness)),
                    anchorPoint(QPointF(outerX, valueY - halfThickness)),
                    anchorPoint(QPointF(outerX, valueY + halfThickness)),
                    anchorPoint(QPointF(baseX, valueY + halfThickness)) };
        textCentre = QPointF((baseX + outerX) / 2.0, valueY);
    }
    else
    {
        const double halfWidth = (textWidth + 2.0 * kSidePadding) / 2.0;
        const double crossLength
            = qMax(labelExtent, textHeight + 2.0 * kSidePadding + kHeadLength);
        const bool top = type == QCPAxis::atTop;
        const double axisY = top ? inner.top() - offset : inner.bottom() + offset;
        const double valueX = axis->coordToPixel(mValue);
        const double direction = top ? -1.0 : 1.0;
        const double baseY = axisY + direction * kHeadLength;
        const double outerY = axisY + direction * crossLength;
        polygon = { anchorPoint(QPointF(valueX, axisY)),
                    anchorPoint(QPointF(valueX - halfWidth, baseY)),
                    anchorPoint(QPointF(valueX - halfWidth, outerY)),
                    anchorPoint(QPointF(valueX + halfWidth, outerY)),
                    anchorPoint(QPointF(valueX + halfWidth, baseY)) };
        textCentre = QPointF(valueX, (baseY + outerY) / 2.0);
    }

    context.polygon(std::span<const QCP::Position>(polygon), stroke, fill);
    context.text(anchorPoint(textCentre), label, style, glyphs);
}
