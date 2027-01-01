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

#include "layoutelement-colorscale.h"
#include <cmath>

#include "../axis/axis.h"
#include "../core.h"
#include "../misuse.h"
#include "../painting/painter.h"
#include "../plottables/plottable.h"
#include "../plottables/plottable-colormap.h"
#include "../plottables/plottable-histogram2d.h"
#include "../plottables/plottable-colormapped.h"
#include <QPointer>
#include <algorithm>
#include <utility>
#include <limits>
#include <optional>

namespace
{
// A snapshot that goes null when a slot deletes one of the users mid-loop.
QList<QPointer<QCPColorMapped>> liveUsers(const QList<QCPColorMapped*>& users)
{
    QList<QPointer<QCPColorMapped>> result;
    result.reserve(users.size());
    for (auto* user : users)
        result.append(user);
    return result;
}
} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPColorScale
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPColorScale
  \brief A color scale for use with color coding data such as QCPColorMap

  This layout element can be placed on the plot to correlate a color gradient with data values. It
  is usually used in combination with one or multiple \ref QCPColorMap "QCPColorMaps".

  \image html QCPColorScale.png

  The color scale can be either horizontal or vertical, as shown in the image above. The
  orientation and the side where the numbers appear is controlled with \ref setType.

  Use \ref QCPColorMap::setColorScale to connect a color map with a color scale. Once they are
  connected, they share their gradient, data range and data scale (\ref setGradient, \ref
  setDataRange, \ref setDataScale). Multiple color maps may be associated with a single color
  scale, to make them all synchronize these properties.

  To have finer control over the number display and axis behaviour, you can directly access the
  \ref axis. See the documentation of QCPAxis for details about configuring axes. For example, if
  you want to change the number of automatically generated ticks, call
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcolorscale-tickcount

  Placing a color scale next to the main axis rect works like with any other layout element:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcolorscale-creation
  In this case we have placed it to the right of the default axis rect, so it wasn't necessary to
  call \ref setType, since \ref QCPAxis::atRight is already the default. The text next to the color
  scale can be set with \ref setLabel.

  For optimum appearance (like in the image above), it may be desirable to line up the axis rect and
  the borders of the color scale. Use a \ref QCPAlignmentGroup to achieve this:
  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpcolorscale-alignmentgroup

  Color scales are initialized with a non-zero minimum top and bottom margin (\ref
  setMinimumMargins), because vertical color scales are most common and the minimum top/bottom
  margin makes sure it keeps some distance to the top/bottom widget border. So if you change to a
  horizontal color scale by setting \ref setType to \ref QCPAxis::atBottom or \ref QCPAxis::atTop,
  you might want to also change the minimum margins accordingly, e.g.
  <tt>setMinimumMargins(QMargins(6, 0, 6, 0))</tt>.
*/

/*! \fn void QCPColorScale::typeChanged(QCPAxis::AxisType type)

  This signal is emitted when \ref type changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorScale::labelChanged(const QString& label)

  This signal is emitted when \ref label changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorScale::barWidthChanged(QCP::PixelLength barWidth)

  This signal is emitted when \ref barWidth changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorScale::rangeDragChanged(bool rangeDrag)

  This signal is emitted when \ref rangeDrag changes, after the plot delivers its deferred
  signals.
*/

/*! \fn void QCPColorScale::rangeZoomChanged(bool rangeZoom)

  This signal is emitted when \ref rangeZoom changes, after the plot delivers its deferred
  signals.
*/

/* start documentation of inline functions */

/*! \fn QCPHandle<QCPAxis> QCPColorScale::axis() const

  Returns the internal \ref QCPAxis instance of this color scale. You can access it to alter the
  appearance and behaviour of the axis. \ref QCPColorScale duplicates some properties in its
  interface for convenience. Those are \ref setDataRange (\ref QCPAxis::setRange), \ref
  setDataScale (\ref QCPAxis::setScale), and the method \ref setLabel (\ref
  QCPAxis::setLabel). As they each are connected, it does not matter whether you use the method on
  the QCPColorScale or on its QCPAxis.

  If the type of the color scale is changed with \ref setType, the axis returned by this method
  will change, too, to either the left, right, bottom or top axis, depending on which type was set.
*/

/* end documentation of signals */
/* start documentation of signals */

/*! \fn void QCPColorScale::dataRangeChanged(const QCPRange &newRange);

  This signal is emitted when the data range changes.

  \see setDataRange
*/

/*! \fn void QCPColorScale::dataScaleChanged(const QCPScale &scale);

  This signal is emitted when the data scale changes.

  \see setDataScale
*/

/*! \fn void QCPColorScale::gradientChanged(const QCPColorGradient &newGradient);

  This signal is emitted when the gradient changes.

  \see setGradient
*/

/* end documentation of signals */

/*!
  Constructs a new QCPColorScale.

  Deleting a color scale detaches every plottable that uses it: their colorScale() returns \c nullptr
  afterwards, and each receives one colorScaleChanged().
*/
QCPColorScaleHost::QCPColorScaleHost(QCPArea& owner) : mOwner(&owner) { }

QCPColorScale* QCPColorScaleHost::ensure()
{
    if (!allowed() || !mOwner)
        return nullptr;
    QCustomPlot* const plot = mOwner->parentPlotRaw();
    if (!plot || qcp::detail::goingAway(mOwner) || qcp::detail::goingAway(plot))
        return nullptr;
    if (!mScale)
    {
        mScale = new QCPColorScale(plot);
        mScale->mOwnerRect = mOwner;
        mScale->setParentLayerable(mOwner);
        mScale->setMinimumMargins(QMargins());
        QCPLayer* layer = mLayerProvider();
        if (!layer)
            layer = plot->layer(QLatin1String("axes")).get();
        if (!layer)
            layer = mOwner->layerRaw();
        if (layer)
            mScale->setLayer(QCPHandle<QCPLayer>(layer));
        mOwner->markLayoutAppearanceDirty();
    }
    return mScale.data();
}

QCPColorScale* QCPColorScaleHost::used() const
{
    if (!mScale)
        return nullptr;
    const auto users = mScale->users();
    const bool shown = std::any_of(users.begin(), users.end(), [](const auto& user)
                                   { return user && user->showsColorScale(); });
    return shown ? mScale.data() : nullptr;
}

int QCPColorScaleHost::extent() const
{
    if (!mScale)
        return 0;
    const bool vertical = QCPAxis::orientation(mScale->type()) == Qt::Vertical;
    const QSize barSize = mScale->minimumSize();
    const QMargins barMargins = mScale->margins();
    return vertical ? barSize.width() + barMargins.left() + barMargins.right()
                    : barSize.height() + barMargins.top() + barMargins.bottom();
}

void QCPColorScaleHost::place(int topInset)
{
    if (!mScale || !mOwner)
        return;
    const int barExtent = extent();
    const QRect outer = mOwner->outerRect();
    const QRect inner = mOwner->rect();
    QRect scaleOuterRect;
    switch (mScale->type())
    {
        case QCPAxis::atLeft:
            scaleOuterRect = QRect(outer.left(), inner.top(), barExtent, inner.height());
            break;
        case QCPAxis::atBottom:
            scaleOuterRect
                = QRect(inner.left(), outer.bottom() - barExtent + 1, inner.width(), barExtent);
            break;
        case QCPAxis::atTop:
            scaleOuterRect
                = QRect(inner.left(), outer.top() + topInset, inner.width(), barExtent);
            break;
        default:
            scaleOuterRect
                = QRect(outer.right() - barExtent + 1, inner.top(), barExtent, inner.height());
            break;
    }
    mScale->setOuterRect(scaleOuterRect);
}

int QCPColorScaleHost::margin(QCP::MarginSide side, int base) const
{
    int result = base;
    if (const QCPColorScale* scale = used())
        if (QCPAxis::marginSideToAxisType(side) == scale->type())
            result += extent() + qRound(mGap.px);
    return result;
}

void QCPColorScaleHost::destroy()
{
    if (!mScale)
        return;
    QCPColorScale* const scale = mScale.data();
    scale->mOwnerRect = nullptr;
    qcp::detail::deleteUnlessDying(scale);
    mScale = nullptr;
}

void QCPColorScaleHost::leavePlot()
{
    if (!mScale || !mOwner)
        return;
    mScale->leaveThePlot();
    mScale->setParent(mOwner);
}

void QCPColorScaleHost::joinPlot(QCustomPlot* parentPlot)
{
    if (!mScale || !parentPlot)
        return;
    const bool needsItsLayer = !mScale->layer();
    if (!mScale->parentPlot())
        mScale->initializeParentPlot(parentPlot);
    if (!needsItsLayer)
        return;
    QCPLayer* layer = mLayerProvider ? mLayerProvider() : nullptr;
    if (!layer)
        layer = parentPlot->layer(QLatin1String("axes")).get();
    if (!layer && mOwner)
        layer = mOwner->layerRaw();
    if (layer)
        mScale->setLayer(QCPHandle<QCPLayer>(layer));
}

void QCPColorScaleHost::beginLayout(QCPLayoutElement::UpdatePhase phase)
{
    QCPColorScale* const scale = used();
    if (mScale)
        mScale->setVisible(scale != nullptr);
    if (scale && phase == QCPLayoutElement::upMargins)
        scale->updateLayout(phase);
}

void QCPColorScaleHost::endLayout(QCPLayoutElement::UpdatePhase phase, int topInset)
{
    QCPColorScale* const scale = used();
    if (!scale)
        return;
    if (phase == QCPLayoutElement::upLayout)
        place(topInset);
    if (phase != QCPLayoutElement::upMargins)
        scale->updateLayout(phase);
}

QCPColorScale::QCPColorScale(QCustomPlot* parentPlot)
        : QCPLayoutElement(parentPlot)
        , mType(QCPAxis::atTop)
        // atTop such that setType(QCPAxis::atRight) below doesn't skip work because it thinks
        // it's already atRight
        , mGradient(QCPColorGradient::gpCold)
        , mBarWidth(20)
        , mAxisRect(new QCPColorScaleAxisRectPrivate(this))
{
    if (mAxisRect->axes().isEmpty()) // refused its axes, the plot is being destroyed: stay inert
    {
        delete mAxisRect.data();
        return;
    }
    setMinimumMargins(
        QMargins(0, 6, 0, 6)); // for default right color scale types, keep some room at bottom and
                               // top (important if no alignment group is used)
    setType(QCPAxis::atRight);
    setDataRange(QCPRange(0, 6));
}

QCPColorScale::~QCPColorScale()
{
    beginTeardown(this);
    const QPointer<QCPLayoutElement> owner = mOwnerRect;
    for (const auto& user : liveUsers(std::exchange(mUsers, {})))
        if (user)
            user->detachColorScale();
    // A user's detachColorScale() reaches a slot, which may delete the plot: the bar went with it,
    // and the rect that holds this scale too (see QCPLayerable::forgetGonePlot).
    forgetGonePlot();
    // The bar is the scale's own and the owner rect still counts this scale: both go without
    // asking the plot, which a free scale never had.
    delete mAxisRect;
    if (owner)
        owner->markLayoutAppearanceDirty();
}

/*! \internal

  The bar is the scale's own axis rect: it takes the plot the scale joined, before the scale's
  layer change reaches it.
*/
void QCPColorScale::initializeOwnedParts(QCustomPlot* parentPlot)
{
    if (mAxisRect && !mAxisRect->parentPlot())
        mAxisRect->initializeParentPlot(parentPlot);
}

/*! \internal

  A scale that leaves the plot takes its users off it, as its destructor does: a colour map reads the
  gradient, range and scale of the scale it is attached to, and a scale in the user's hands is no
  longer the plot's to offer.
*/
void QCPColorScale::leaveThePlot()
{
    const QPointer<QCPLayoutElement> owner = mOwnerRect;
    for (const auto& user : liveUsers(std::exchange(mUsers, {})))
        if (user)
            user->detachColorScale();
    if (owner)
        owner->markLayoutAppearanceDirty();
    QCPLayoutElement::leaveThePlot();
}

/*! \internal

  Tells the owning rect that this scale's users or its size changed, so the rect recomputes the
  margin holding the scale.
*/
void QCPColorScale::usersChanged()
{
    if (mOwnerRect)
        mOwnerRect->markLayoutAppearanceDirty();
    followBands();
}

namespace
{
//! Ticks at the levels; at some of them when there are many.
class LevelTicker : public QCPAxisTicker
{
public:
    explicit LevelTicker(const QVector<double>& levels)
    {
        constexpr qsizetype most = 11;
        for (qsizetype i = 0; i < levels.size(); i += (levels.size() - 1) / most + 1)
            mLevels << levels[i];
    }

protected:
    int getSubTickCount(double) override { return 0; }
    QVector<double> createTickVector(double, const QCPRange&) override { return mLevels; }

private:
    QVector<double> mLevels;
};
} // namespace

QCPColorBands QCPColorScale::commonBands() const
{
    std::optional<QCPColorBands> common;
    for (const QCPColorMapped* user : mUsers)
    {
        const QCPColorBands bands = user->colorBands();
        if (common && *common != bands)
            return {};
        common = bands;
    }
    return common.value_or(QCPColorBands {});
}

void QCPColorScale::followBands()
{
    QCPColorBands bands = commonBands();
    if (bands == mBands)
        return;
    const QCPEmissionScope scope;
    const bool showedLevels = mLevelTicker && mColorAxis && mColorAxis.get()->ticker() == mLevelTicker;
    const bool hadLevels = !mBands.levels.isEmpty();
    mBands = std::move(bands);
    update();
    markLayoutAppearanceDirty(); // the ends take room
    if (!mColorAxis || (hadLevels && !showedLevels))
        return; // the user's own ticker
    if (!mBands.levels.isEmpty())
        setLevelTicker();
    else if (mReplacedTicker)
        mColorAxis.get()->setTicker(mReplacedTicker);
}

void QCPColorScale::setLevelTicker()
{
    if (mColorAxis.get()->ticker() != mLevelTicker)
        mReplacedTicker = mColorAxis.get()->ticker();
    mLevelTicker = QSharedPointer<LevelTicker>::create(mBands.levels);
    mColorAxis.get()->setTicker(mLevelTicker);
}

/* undocumented getter */
QString QCPColorScale::label() const
{
    if (!mColorAxis)
    {
        qDebug() << Q_FUNC_INFO << "internal color axis undefined";
        return QString();
    }

    return mColorAxis.get()->label();
}

/* undocumented getter */
bool QCPColorScale::rangeDrag() const
{
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return false;
    }

    return mAxisRect.data()->rangeDrag().testFlag(QCPAxis::orientation(mType))
        && mAxisRect.data()->rangeDragAxis(QCPAxis::orientation(mType))
        && mAxisRect.data()->rangeDragAxis(QCPAxis::orientation(mType))->orientation()
        == QCPAxis::orientation(mType);
}

/* undocumented getter */
bool QCPColorScale::rangeZoom() const
{
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return false;
    }

    return mAxisRect.data()->rangeZoom().testFlag(QCPAxis::orientation(mType))
        && mAxisRect.data()->rangeZoomAxis(QCPAxis::orientation(mType))
        && mAxisRect.data()->rangeZoomAxis(QCPAxis::orientation(mType))->orientation()
        == QCPAxis::orientation(mType);
}

/*!
  Sets at which side of the color scale the axis is placed, and thus also its orientation.

  Note that after setting \a type to a different value, the axis returned by \ref axis() will
  be a different one. The new axis will adopt the following properties from the previous axis: The
  range, scale type, label and ticker (the latter will be shared and not copied).
*/
void QCPColorScale::setType(QCPAxis::AxisType type)
{
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return;
    }
    if (mType != type)
    {
        // The type moves rangeDrag, rangeZoom and the axis the label lives on: every signal waits
        // for the scope, so a slot that deletes the scale runs after the last is queued.
        QCPEmissionScope scope;
        const bool drag = mColorAxis && rangeDrag(), zoom = mColorAxis && rangeZoom();
        update();
        mType = type;
        QCPRange rangeTransfer(0, 6);
        QString labelTransfer;
        QSharedPointer<QCPAxisTicker> tickerTransfer;
        // transfer/revert some settings on old axis if it exists:
        bool doTransfer = static_cast<bool>(mColorAxis);
        if (doTransfer)
        {
            rangeTransfer = mColorAxis.get()->range();
            labelTransfer = mColorAxis.get()->label();
            tickerTransfer = mColorAxis.get()->ticker();
            disconnect(mColorAxis.get(), &QCPAxis::labelChanged, this,
                       &QCPColorScale::labelChanged);
            mColorAxis.get()->setLabel(QString());
            disconnect(mColorAxis.get(), &QCPAxis::rangeChanged, this, &QCPColorScale::setDataRange);
            disconnect(mColorAxis.get(), &QCPAxis::scaleChanged, this,
                       &QCPColorScale::setDataScale);
        }
        const QList<QCPAxis::AxisType> allAxisTypes = QList<QCPAxis::AxisType>()
            << QCPAxis::atLeft << QCPAxis::atRight << QCPAxis::atBottom << QCPAxis::atTop;
        for (QCPAxis::AxisType atype : allAxisTypes)
        {
            mAxisRect.data()->axis(atype)->setTicks(atype == mType);
            mAxisRect.data()->axis(atype)->setTickLabels(atype == mType);
        }
        // set new mColorAxis pointer:
        mColorAxis = mAxisRect.data()->axis(mType);
        // transfer settings to new axis:
        if (doTransfer)
        {
            mColorAxis.get()->setRange(
                rangeTransfer); // range transfer necessary if axis changes from vertical to
                                // horizontal or vice versa (axes with same orientation are
                                // synchronized via signals)
            mColorAxis.get()->setLabel(labelTransfer);
            // The scale before the ticker: setScale installs the scale's own ticker, which the
            // transferred one then replaces, and the bar draws through the scale it was given.
            mColorAxis.get()->setScale(mDataScale);
            mColorAxis.get()->setTicker(tickerTransfer);
        }
        connect(mColorAxis.get(), &QCPAxis::rangeChanged, this, &QCPColorScale::setDataRange);
        connect(mColorAxis.get(), &QCPAxis::scaleChanged, this, &QCPColorScale::setDataScale);
        // The label lives on the colour axis, which a caller can reach (axis()): its signal is
        // ours.
        connect(mColorAxis.get(), &QCPAxis::labelChanged, this, &QCPColorScale::labelChanged);
        mAxisRect.data()->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { QCPHandle<QCPAxis>(mColorAxis.get()) });
        // Its opposite axes are synchronized by signals: zooming them both would zoom twice.
        mAxisRect.data()->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { QCPHandle<QCPAxis>(mColorAxis.get()) });
        usersChanged(); // the scale now needs a different side's width or height
        qcpEmit(this, mParentPlot, &QCPColorScale::typeChanged, mType);
        if (drag != rangeDrag())
            qcpEmit(this, mParentPlot, &QCPColorScale::rangeDragChanged, !drag);
        if (zoom != rangeZoom())
            qcpEmit(this, mParentPlot, &QCPColorScale::rangeZoomChanged, !zoom);
    }
}

/*!
  Sets the range spanned by the color gradient and that is shown by the axis in the color scale.

  It is equivalent to calling QCPColorMap::setDataRange on any of the connected color maps. It is
  also equivalent to directly accessing the \ref axis and setting its range with \ref
  QCPAxis::setRange.

  \see setDataScale, setGradient, rescaleDataRange
*/
void QCPColorScale::setDataRange(const QCPRange& dataRange)
{
    if (!QCPRange::validRange(dataRange))
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          qcp::invalidRangeMessage(dataRange, "the colour scale").constData());
        return;
    }
    if (mDataRange.lower != dataRange.lower || mDataRange.upper != dataRange.upper)
    {
        const QCPEmissionScope scope;
        mDataRange = dataRange;
        if (mColorAxis)
            mColorAxis.get()->setRange(mDataRange); // emits the axis rangeChanged too
        if (mLayer)
            mLayer->markDirty();
        qcpEmitCurrent(this, mParentPlot, &QCPColorScale::dataRangeChanged,
                       [this] { return mDataRange; });
        const QPointer<QCPColorScale> alive(this);
        for (const auto& user : liveUsers(mUsers))
        {
            if (user)
                user->applyDataRange(mDataRange);
            if (!alive)
                return;
        }
    }
}

/*!
  Sets the data scale of the color scale, i.e. how a value is associated with a color.

  It is equivalent to calling QCPColorMap::setDataScale on any of the connected color maps. It is
  also equivalent to directly accessing the \ref axis and setting its scale with \ref
  QCPAxis::setScale.

  Note that this method controls the coordinate transformation. For logarithmic scales, you will
  likely also want to use a logarithmic tick spacing and labeling, which can be achieved by setting
  the color scale's \ref axis ticker to an instance of \ref QCPAxisTickerLog :

  \snippet documentation/doc-code-snippets/mainwindow.cpp qcpaxisticker-log-colorscale

  See the documentation of \ref QCPAxisTickerLog about the details of logarithmic axis tick
  creation.

  \see setDataRange, setGradient
*/
void QCPColorScale::setDataScale(const QCPScale& scale)
{
    if (mDataScale != scale)
    {
        const QCPEmissionScope scope;
        update();
        mDataScale = scale;
        // An axis already on this scale keeps its ticker: setScale would install a fresh default one.
        const bool showsLevels = mLevelTicker && mColorAxis && mColorAxis.get()->ticker() == mLevelTicker;
        if (mColorAxis && mColorAxis.get()->scale() != mDataScale)
            mColorAxis.get()->setScale(mDataScale); // comes with a ticker of its own
        if (showsLevels && mColorAxis.get()->ticker() != mLevelTicker)
            setLevelTicker();
        if (mDataScale.isLog())
            setDataRange(mDataRange.sanitizedForLogScale());
        qcpEmitCurrent(this, mParentPlot, &QCPColorScale::dataScaleChanged,
                       [this] { return mDataScale; });
        const QPointer<QCPColorScale> alive(this);
        for (const auto& user : liveUsers(mUsers))
        {
            if (user)
                user->applyDataScale(mDataScale);
            if (!alive)
                return;
        }
    }
}

/*!
  Sets the color gradient that will be used to represent data values.

  It is equivalent to calling QCPColorMap::setGradient on any of the connected color maps.

  \see setDataRange, setDataScale
*/
void QCPColorScale::setGradient(const QCPColorGradient& gradient)
{
    if (mGradient != gradient)
    {
        const QCPEmissionScope scope;
        update();
        if (mColorAxis)
            mColorAxis.get()->update(); // the axis draws the tick labels beside the bar
        mGradient = gradient;
        if (mAxisRect)
            mAxisRect.data()->mGradientImageInvalidated = true;
        qcpEmitCurrent(this, mParentPlot, &QCPColorScale::gradientChanged,
                       [this] { return mGradient; });
        const QPointer<QCPColorScale> alive(this);
        for (const auto& user : liveUsers(mUsers))
        {
            if (user)
                user->applyGradient(mGradient);
            if (!alive)
                return;
        }
    }
}

/*!
  Sets the axis label of the color scale. This is equivalent to calling \ref QCPAxis::setLabel on
  the internal \ref axis.
*/
void QCPColorScale::setLabel(const QString& str)
{
    if (!mColorAxis)
    {
        qDebug() << Q_FUNC_INFO << "internal color axis undefined";
        return;
    }

    if (mColorAxis.get()->label() == str)
        return;
    update();
    mColorAxis.get()->setLabel(str); // its labelChanged is ours (setType)
}

/*!
  Sets the width (or height, for horizontal color scales) the bar where the gradient is displayed
  will have.
*/
void QCPColorScale::setBarWidth(QCP::PixelLength width)
{
    const int rounded = int(std::lround(width.px));
    if (rounded == mBarWidth)
        return;
    update();
    if (mColorAxis)
        mColorAxis.get()->update(); // the bar width moves the axis beside it
    mBarWidth = rounded;
    usersChanged();
    qcpEmit(this, mParentPlot, &QCPColorScale::barWidthChanged, barWidth());
}

/*!
  Sets whether the user can drag the data range (\ref setDataRange).

  Note that \ref QCP::iRangeDrag must be in the QCustomPlot's interactions (\ref
  QCustomPlot::setInteractions) to allow range dragging.
*/
void QCPColorScale::setRangeDrag(bool enabled)
{
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return;
    }
    if (enabled == rangeDrag())
        return;
    // The inner rect's signal and ours wait for the scope: a slot may delete the scale.
    const QCPEmissionScope scope;

    if (enabled)
    {
        mAxisRect.data()->setRangeDrag(QCPAxis::orientation(mType));
    }
    else
    {
        mAxisRect.data()->setRangeDrag({});
    }
    qcpEmit(this, mParentPlot, &QCPColorScale::rangeDragChanged, rangeDrag());
}

/*!
  Sets whether the user can zoom the data range (\ref setDataRange) by scrolling the mouse wheel.

  Note that \ref QCP::iRangeZoom must be in the QCustomPlot's interactions (\ref
  QCustomPlot::setInteractions) to allow range dragging.
*/
void QCPColorScale::setRangeZoom(bool enabled)
{
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return;
    }
    if (enabled == rangeZoom())
        return;
    // The inner rect's signal and ours wait for the scope: a slot may delete the scale.
    const QCPEmissionScope scope;

    if (enabled)
    {
        mAxisRect.data()->setRangeZoom(QCPAxis::orientation(mType));
    }
    else
    {
        mAxisRect.data()->setRangeZoom({});
    }
    qcpEmit(this, mParentPlot, &QCPColorScale::rangeZoomChanged, rangeZoom());
}

/*!
  Returns a list of all the color maps associated with this color scale.
*/
QList<QCPColorMapOps<QCPColorMap>> QCPColorScale::colorMaps() const
{
    QList<QCPColorMapOps<QCPColorMap>> result;
    for (auto* user : mUsers)
        if (auto* cm = qobject_cast<QCPColorMap*>(user))
            result.append(QCPColorMapOps<QCPColorMap>(cm));
    return result;
}

QList<QCPHandle<QCPColorMapped>> QCPColorScale::users() const
{
    QList<QCPHandle<QCPColorMapped>> result;
    for (QCPColorMapped* user : mUsers)
        result.append(QCPHandle<QCPColorMapped>(user));
    return result;
}

// Data of one value have no span: the range keeps its width and puts them in its middle.
QCPRange qcp::detail::showableDataRange(const QCPRange& bounds, const QCPRange& current, const QCPScale& scale)
{
    if (QCPRange::validRange(bounds))
        return bounds;
    const double center = (bounds.lower + bounds.upper) * 0.5;
    const bool usable = QCPRange::validRange(current);
    if (scale.isLog()) // a range is a ratio
    {
        const double halfRatio = usable && current.lower * current.upper > 0
            ? qSqrt(current.upper / current.lower)
            : 10.0;
        return QCPRange(center / halfRatio, center * halfRatio);
    }
    const double halfWidth = usable ? current.size() / 2.0 : 1.0; // in key units, on a symlog scale too
    return QCPRange(center - halfWidth, center + halfWidth);
}

/*!
  Changes the data range such that the visible color maps associated with this color scale are fully
  mapped to the gradient in the data dimension; \a options.onlyVisible false counts the hidden ones.

  \see setDataRange
*/
void QCPColorScale::rescaleDataRange(const QCPColorFitOptions& options)
{
    QCPRange newRange;
    bool haveRange = false;
    QCP::SignDomain sign = QCP::sdBoth;
    if (mDataScale.isLog())
        sign = (mDataRange.upper < 0 ? QCP::sdNegative : QCP::sdPositive);
    auto include = [&](QCPRange mapRange) {
        if (sign == QCP::sdPositive)
        {
            if (mapRange.lower <= 0 && mapRange.upper > 0)
                mapRange.lower = mapRange.upper * 1e-3;
            else if (mapRange.lower <= 0 && mapRange.upper <= 0)
                return;
        }
        else if (sign == QCP::sdNegative)
        {
            if (mapRange.upper >= 0 && mapRange.lower < 0)
                mapRange.upper = mapRange.lower * 1e-3;
            else if (mapRange.upper >= 0 && mapRange.lower >= 0)
                return;
        }
        if (!haveRange)
            newRange = mapRange;
        else
            newRange.expand(mapRange);
        haveRange = true;
    };
    for (const auto& user : liveUsers(mUsers))
    {
        if (!user || (options.onlyVisible && !user->realVisibility()))
            continue;
        bool found = false;
        const QCPRange mapRange = user->colorDataBounds(found);
        if (found)
            include(mapRange);
    }
    if (haveRange)
    {
        newRange = qcp::detail::showableDataRange(newRange, mDataRange, mDataScale);
        // The fit is the library's call, so its refusal stays silent: a range the axis cannot
        // show changes nothing, and an accepted one echoes back through the axis' rangeChanged.
        if (mColorAxis)
            qcp::detail::commitRange(*mColorAxis.get(), newRange, QCPAxisBase::RangeOrigin::Derived);
    }
}

/* inherits documentation from base class */
int QCPColorScale::calculateAutoMargin(QCP::MarginSide side)
{
    // The base returns max(current margin, minimum margin): in an alignment group, the margin the
    // group last set would come back as this element's own, so the group could never shrink.
    // The scale lays its bar and axis out inside its rect and needs no outer margin itself.
    return QCP::getMarginValue(mMinimumMargins, side);
}

/* inherits documentation from base class */
void QCPColorScale::updateLayout(UpdatePhase phase)
{
    QCPLayoutElement::updateLayout(phase);
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return;
    }

    mAxisRect.data()->updateLayout(phase);

    switch (phase)
    {
        case upMargins:
        {
            // Recomputed on every update pass: the setters mark only when the size really changes.
            if (mType == QCPAxis::atBottom || mType == QCPAxis::atTop)
            {
                const int height = mBarWidth + mAxisRect.data()->margins().top()
                    + mAxisRect.data()->margins().bottom();
                setMaximumSize(QSize(QWIDGETSIZE_MAX, height));
                setMinimumSize(QSize(0, height));
            }
            else
            {
                const int width = mBarWidth + mAxisRect.data()->margins().left()
                    + mAxisRect.data()->margins().right();
                setMaximumSize(QSize(width, QWIDGETSIZE_MAX));
                setMinimumSize(QSize(width, 0));
            }
            break;
        }
        case upLayout:
        {
            const bool vertical = QCPAxis::orientation(mType) == Qt::Vertical;
            const int tip = (vertical ? rect().height() : rect().width()) / 20;
            const bool reversed = mColorAxis && mColorAxis.get()->rangeReversed();
            const int low = (reversed ? mBands.above : mBands.below) ? tip : 0;
            const int high = (reversed ? mBands.below : mBands.above) ? tip : 0;
            mAxisRect.data()->setOuterRect(vertical ? rect().adjusted(0, high, 0, -low)
                                                    : rect().adjusted(low, 0, -high, 0));
            break;
        }
        default:
            break;
    }
}

/* inherits documentation from base class */
void QCPColorScale::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    painter->setAntialiasing(false);
}

/* inherits documentation from base class */
void QCPColorScale::mousePressEvent(QMouseEvent* event, const QVariant& details)
{
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return;
    }
    mAxisRect.data()->mousePressEvent(event, details);
}

/* inherits documentation from base class */
void QCPColorScale::mouseMoveEvent(QMouseEvent* event, const QPointF& startPos)
{
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return;
    }
    mAxisRect.data()->mouseMoveEvent(event, startPos);
}

/* inherits documentation from base class */
void QCPColorScale::mouseReleaseEvent(QMouseEvent* event, const QPointF& startPos)
{
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return;
    }
    mAxisRect.data()->mouseReleaseEvent(event, startPos);
}

/* inherits documentation from base class */
void QCPColorScale::wheelEvent(QWheelEvent* event)
{
    if (!mAxisRect)
    {
        qDebug() << Q_FUNC_INFO << "internal axis rect was deleted";
        return;
    }
    mAxisRect.data()->wheelEvent(event);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPColorScaleAxisRectPrivate
////////////////////////////////////////////////////////////////////////////////////////////////////

/*! \class QCPColorScaleAxisRectPrivate

  \internal
  \brief An axis rect subclass for use in a QCPColorScale

  This is a private class and not part of the public QCustomPlot interface.

  It provides the axis rect functionality for the QCPColorScale class.
*/


/*!
  Creates a new instance, as a child of \a parentColorScale.
*/
QCPColorScaleAxisRectPrivate::QCPColorScaleAxisRectPrivate(QCPColorScale* parentColorScale)
        : QCPAxisRect(parentColorScale->parentPlot(), true)
        , mParentColorScale(parentColorScale)
        , mGradientImageInvalidated(true)
{
    colorScaleHost()->setLayerProvider({});
    setParentLayerable(parentColorScale);
    // The bar is the scale's, not the plot's: a scale taken out of the plot keeps it, and a scale
    // that leaves asks it to leave with the rest of what it owns.
    setParent(parentColorScale);
    setMinimumMargins(QMargins(0, 0, 0, 0));
    const QList<QCPAxis::AxisType> allAxisTypes = QList<QCPAxis::AxisType>()
        << QCPAxis::atBottom << QCPAxis::atTop << QCPAxis::atLeft << QCPAxis::atRight;
    if (axes().isEmpty()) // refused its axes: the plot is being destroyed
        return;
    for (QCPAxis::AxisType type : allAxisTypes)
    {
        axis(type)->setVisible(true);
        axis(type)->grid()->setVisible(false);
        axis(type)->setPadding(QCP::PixelLength { 0 });
        connect(axis(type), &QCPAxis::selectionChanged, this, &QCPColorScaleAxisRectPrivate::axisSelectionChanged);
        connect(axis(type), &QCPAxis::selectableChanged, this, &QCPColorScaleAxisRectPrivate::axisSelectableChanged);
    }

    connect(axis(QCPAxis::atLeft), &QCPAxis::rangeChanged, axis(QCPAxis::atRight), qOverload<const QCPRange&>(&QCPAxis::setRange));
    connect(axis(QCPAxis::atRight), &QCPAxis::rangeChanged, axis(QCPAxis::atLeft), qOverload<const QCPRange&>(&QCPAxis::setRange));
    connect(axis(QCPAxis::atBottom), &QCPAxis::rangeChanged, axis(QCPAxis::atTop), qOverload<const QCPRange&>(&QCPAxis::setRange));
    connect(axis(QCPAxis::atTop), &QCPAxis::rangeChanged, axis(QCPAxis::atBottom), qOverload<const QCPRange&>(&QCPAxis::setRange));
    connect(axis(QCPAxis::atLeft), &QCPAxis::scaleChanged, axis(QCPAxis::atRight), &QCPAxis::setScale);
    connect(axis(QCPAxis::atRight), &QCPAxis::scaleChanged, axis(QCPAxis::atLeft), &QCPAxis::setScale);
    connect(axis(QCPAxis::atBottom), &QCPAxis::scaleChanged, axis(QCPAxis::atTop), &QCPAxis::setScale);
    connect(axis(QCPAxis::atTop), &QCPAxis::scaleChanged, axis(QCPAxis::atBottom), &QCPAxis::setScale);

    // make layer transfers of color scale transfer to axis rect and axes
    // the axes must be set after axis rect, such that they appear above color gradient drawn by
    // axis rect:
    // A layer the scale was given while it left the plot is no business of this rect any more: it
    // has no plot left to take a layer from. The emission may reach here after the leave.
    connect(parentColorScale, &QCPLayerable::layerChanged, this, [this](QCPLayer* layer) {
        if (layer && parentPlot())
            setLayer(QCPHandle<QCPLayer>(layer));
    });
    for (QCPAxis::AxisType type : allAxisTypes)
        connect(parentColorScale, &QCPLayerable::layerChanged, axis(type), [this, type](QCPLayer* layer) {
            // The axis this rect has for that type: a rect whose private axes are gone names none.
            const QCPHandle<QCPAxis> target = axis(type);
            if (layer && target && target->parentPlot())
                target->setLayer(QCPHandle<QCPLayer>(layer));
        });
}

/*! \internal

  Updates the color gradient image if necessary, by calling \ref updateGradientImage, then draws
  it. Then the axes are drawn by calling the \ref QCPAxisRect::draw base class implementation.

  \seebaseclassmethod
*/
void QCPColorScaleAxisRectPrivate::draw(QCPPainter* painter)
{
    if (!mParentColorScale->mBands.levels.isEmpty() && mParentColorScale->mColorAxis)
    {
        drawBands(painter);
        QCPAxisRect::draw(painter);
        return;
    }
    if (mGradientImageInvalidated)
        updateGradientImage();

    bool mirrorHorz = false;
    bool mirrorVert = false;
    if (mParentColorScale->mColorAxis)
    {
        mirrorHorz = mParentColorScale->mColorAxis.get()->rangeReversed()
            && (mParentColorScale->type() == QCPAxis::atBottom
                || mParentColorScale->type() == QCPAxis::atTop);
        mirrorVert = mParentColorScale->mColorAxis.get()->rangeReversed()
            && (mParentColorScale->type() == QCPAxis::atLeft
                || mParentColorScale->type() == QCPAxis::atRight);
    }

    painter->drawImage(rect().adjusted(0, -1, 0, -1),
                       mGradientImage.flipped(QCP::flipOrientations(mirrorHorz, mirrorVert)));
    QCPAxisRect::draw(painter);
}

/*! \internal

  One colour between each level and the next, and a tip for what lies beyond the outer ones.
*/
void QCPColorScaleAxisRectPrivate::drawBands(QCPPainter* painter) const
{
    const QCPColorScale& scale = *mParentColorScale;
    const QCPAxis& axis = *scale.mColorAxis.get();
    const QCPRange range = axis.range();
    const bool vertical = axis.orientation() == Qt::Vertical;
    const QRect bar = rect().adjusted(0, -1, 0, -1);
    constexpr double infinity = std::numeric_limits<double>::infinity();
    QCPColorGradient gradient = scale.mGradient;
    const auto colourBetween = [&](double lower, double upper)
    {
        const double middle = QCPColorBands::middle(lower, upper, scale.mDataScale);
        return QColor::fromRgba(qUnpremultiply(
            gradient.color(std::clamp(middle, range.lower, range.upper), range, scale.mDataScale)));
    };
    const auto pixelOf = [&](double value)
    { return qRound(axis.coordToPixel(std::clamp(value, range.lower, range.upper))); };
    const auto fill = [&](double lower, double upper)
    {
        const auto [from, to] = std::minmax({ pixelOf(lower), pixelOf(upper) });
        painter->fillRect(vertical ? QRect(bar.left(), from, bar.width(), to - from)
                                   : QRect(from, bar.top(), to - from, bar.height()),
                          colourBetween(lower, upper));
    };
    const auto drawTip = [&](double at, double lower, double upper, bool towardsLess)
    {
        const double base = pixelOf(at);
        const double length = (vertical ? scale.rect().height() : scale.rect().width()) / 20;
        const double tip = base + (towardsLess ? -length : length);
        const QPolygonF corners = vertical
            ? QPolygonF { { double(bar.left()), base }, { bar.center().x() + 0.5, tip }, { bar.right() + 1.0, base } }
            : QPolygonF { { base, double(bar.top()) }, { tip, bar.center().y() + 0.5 }, { base, bar.bottom() + 1.0 } };
        painter->save();
        painter->setAntialiasing(true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(colourBetween(lower, upper));
        painter->drawPolygon(corners);
        painter->setPen(axis.basePen());
        painter->drawPolyline(corners);
        painter->restore();
    };
    const QVector<double>& levels = scale.mBands.levels;
    for (qsizetype i = 0; i + 1 < levels.size(); ++i)
        fill(levels[i], levels[i + 1]);
    const bool lessIsFirst = (axis.pixelOrientation() > 0);
    if (scale.mBands.below)
    {
        fill(-infinity, levels.first());
        drawTip(range.lower, -infinity, levels.first(), lessIsFirst);
    }
    if (scale.mBands.above)
    {
        fill(levels.last(), infinity);
        drawTip(range.upper, levels.last(), infinity, !lessIsFirst);
    }
}

/*! \internal

  Uses the current gradient of the parent \ref QCPColorScale (specified in the constructor) to
  generate a gradient image. This gradient image will be used in the \ref draw method.
*/
void QCPColorScaleAxisRectPrivate::updateGradientImage()
{
    if (rect().isEmpty())
        return;

    const QImage::Format format = QImage::Format_ARGB32_Premultiplied;
    int n = mParentColorScale->mGradient.levelCount();
    int w, h;
    QVector<double> data(n);
    for (int i = 0; i < n; ++i)
        data[i] = i;
    if (mParentColorScale->mType == QCPAxis::atBottom || mParentColorScale->mType == QCPAxis::atTop)
    {
        w = n;
        h = rect().height();
        mGradientImage = QImage(w, h, format);
        QVector<QRgb*> pixels;
        for (int y = 0; y < h; ++y)
            pixels.append(reinterpret_cast<QRgb*>(mGradientImage.scanLine(y)));
        mParentColorScale->mGradient.colorize(data.constData(), QCPRange(0, n - 1), pixels.first(),
                                              n);
        for (int y = 1; y < h; ++y)
            memcpy(pixels.at(y), pixels.first(), size_t(n) * sizeof(QRgb));
    }
    else
    {
        w = rect().width();
        h = n;
        mGradientImage = QImage(w, h, format);
        for (int y = 0; y < h; ++y)
        {
            QRgb* pixels = reinterpret_cast<QRgb*>(mGradientImage.scanLine(y));
            const QRgb lineColor
                = mParentColorScale->mGradient.color(data[h - 1 - y], QCPRange(0, n - 1));
            for (int x = 0; x < w; ++x)
                pixels[x] = lineColor;
        }
    }
    mGradientImageInvalidated = false;
}

/*! \internal

  This slot is connected to the selectionChanged signals of the four axes in the constructor. It
  synchronizes the selection state of the axes.
*/
void QCPColorScaleAxisRectPrivate::axisSelectionChanged()
{
    // axis bases of four axes shall always (de-)selected synchronously:
    const QCPAxis* senderAxis = qobject_cast<const QCPAxis*>(sender());
    if (!senderAxis)
        return;
    const QCPAxis::SelectableParts selectedParts = senderAxis->selectedParts();
    const QList<QCPAxis::AxisType> allAxisTypes = QList<QCPAxis::AxisType>()
        << QCPAxis::atBottom << QCPAxis::atTop << QCPAxis::atLeft << QCPAxis::atRight;
    for (QCPAxis::AxisType type : allAxisTypes)
    {
        if (senderAxis->axisType() == type)
            continue;

        if (axis(type)->selectableParts().testFlag(QCPAxis::spAxis))
        {
            if (selectedParts.testFlag(QCPAxis::spAxis))
                axis(type)->setSelectedParts(axis(type)->selectedParts() | QCPAxis::spAxis);
            else
                axis(type)->setSelectedParts(axis(type)->selectedParts() & ~QCPAxis::spAxis);
        }
    }
}

/*! \internal

  This slot is connected to the selectableChanged signals of the four axes in the constructor. It
  synchronizes the selectability of the axes.
*/
void QCPColorScaleAxisRectPrivate::axisSelectableChanged()
{
    // synchronize axis base selectability:
    const QCPAxis* senderAxis = qobject_cast<const QCPAxis*>(sender());
    if (!senderAxis)
        return;
    const QCPAxis::SelectableParts selectableParts = senderAxis->selectableParts();
    const QList<QCPAxis::AxisType> allAxisTypes = QList<QCPAxis::AxisType>()
        << QCPAxis::atBottom << QCPAxis::atTop << QCPAxis::atLeft << QCPAxis::atRight;
    for (QCPAxis::AxisType type : allAxisTypes)
    {
        if (senderAxis->axisType() == type)
            continue;

        if (axis(type)->selectableParts().testFlag(QCPAxis::spAxis))
        {
            if (selectableParts.testFlag(QCPAxis::spAxis))
                axis(type)->setSelectableParts(axis(type)->selectableParts() | QCPAxis::spAxis);
            else
                axis(type)->setSelectableParts(axis(type)->selectableParts() & ~QCPAxis::spAxis);
        }
    }
}
