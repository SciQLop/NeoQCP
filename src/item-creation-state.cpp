#include "item-creation-state.h"
#include "core.h"
#include "painting/painter.h"
#include "layoutelements/layoutelement-axisrect.h"
#include "axis/axis.h"
#include "items/item.h"

#include <cmath>

namespace
{
//! The data point under \a pixel: through the 2.x axis pair when there is one, else through the
//! system's frame (the documented user-system route), never through a 2.x read of a frame that has
//! no axis pair.
QCP::Data dataAt(const QCPAxis* keyAxis, const QCPAxis* valueAxis, const QPointF& pixel)
{
    QCPCoordinateSystem* system = qcp::detail::systemOfAxes(const_cast<QCPAxis*>(keyAxis),
                                                            const_cast<QCPAxis*>(valueAxis));
    if (system && system->kind() != QCPTransform::Kind::Cartesian)
        return system->transform().inverse(pixel);
    if (keyAxis && valueAxis)
        return QCP::Data { keyAxis->pixelToCoord(pixel.x()), valueAxis->pixelToCoord(pixel.y()) };
    if (system)
        return system->transform().inverse(pixel);
    return QCP::Data { qQNaN(), qQNaN() };
}
} // namespace

QCPItemCreationState::QCPItemCreationState(QCustomPlot* plot)
    : QCPLayerable(plot, QLatin1String("overlay"))
    , mPlot(plot)
{
}

void QCPItemCreationState::applyDefaultAntialiasingHint(QCPPainter* painter) const
{
    painter->setAntialiasing(false);
}

void QCPItemCreationState::draw(QCPPainter* painter)
{
    if (!mPlot->creationModeEnabled())
        return;
    for (QCPAxisRect* axisRect : mPlot->axisRectsRaw())
        drawBadge(painter, axisRect->rect());
}

bool QCPItemCreationState::handleMousePress(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return false;

    if (mState == State::Idle)
    {
        const auto& creator = mPlot->itemCreator();
        if (!creator)
            return false;

        auto* axisRect = axisRectAt(event->pos());
        // axisRectAt matches the outer rect (including axis-label margins);
        // creation must only trigger inside the inner data area.
        if (!axisRect || !axisRect->rect().contains(event->pos()))
            return false;

        mKeyAxis = axisRect->axis(QCPAxis::atBottom);
        mValueAxis = axisRect->axis(QCPAxis::atLeft);
        if (!mKeyAxis) mKeyAxis = axisRect->axis(QCPAxis::atTop);
        if (!mValueAxis) mValueAxis = axisRect->axis(QCPAxis::atRight);
        if (!mKeyAxis || !mValueAxis)
            return false;

        // The creator is user code: it may delete the plot, and this state with it.
        const QPointer<QCPItemCreationState> self(this);
        QCPItem* const created = creator(mPlot, mKeyAxis, mValueAxis);
        if (self.isNull())
            return true;
        if (!created)
        {
            cancelItem(); // a refused creation says so, as a canceled one does
            return false;
        }
        mCurrentItem = created;

        if (!rebindPositions(mCurrentItem, mKeyAxis, mValueAxis, axisRect))
            return true;
        if (self.isNull())
            return true;

        const QCP::Data data = dataAt(mKeyAxis, mValueAxis, event->pos());
        mAnchorKey = data.x;
        mAnchorValue = data.y;
        applyPositioner(mAnchorKey, mAnchorValue);
        if (self.isNull())
            return true;
        if (!mCurrentItem)
            return true; // the positioner took the item out: nothing is left to draw

        mState = State::Drawing;
        mPlot->setCursor(Qt::CrossCursor);
        mPlot->replot(QCustomPlot::rpQueuedReplot);
        return true;
    }
    else if (mState == State::Drawing)
    {
        updateItemPosition(event->pos());
        commitItem();
        return true;
    }

    return false;
}

bool QCPItemCreationState::handleMouseMove(QMouseEvent* event)
{
    if (mState != State::Drawing || !mCurrentItem)
        return false;

    const QPointer<QCPItemCreationState> self(this);
    updateItemPosition(event->pos());
    if (self.isNull())
        return true; // the positioner deleted the plot, and this state with it
    if (!mCurrentItem)
    {
        mState = State::Idle;
        mKeyAxis = nullptr;
        mValueAxis = nullptr;
        return true;
    }
    mPlot->replot(QCustomPlot::rpQueuedReplot);
    return true;
}

bool QCPItemCreationState::handleKeyPress(QKeyEvent* event)
{
    if (mState != State::Drawing)
        return false;

    if (event->key() == Qt::Key_Escape) {
        cancelItem();
        return true;
    }
    return false;
}

void QCPItemCreationState::cancel()
{
    if (mState == State::Drawing)
        cancelItem();
}

void QCPItemCreationState::applyPositioner(double key, double value)
{
    if (!mCurrentItem) return;

    const auto& positioner = mPlot->itemPositioner();
    if (positioner) {
        const QPointer<QCPItemCreationState> self(this);
        positioner(mCurrentItem, mAnchorKey, mAnchorValue, key, value);
        if (self.isNull())
            return; // the positioner deleted the plot, and this state with it
        // A retired item is still alive: it left the plot all the same, so nothing is left to place.
        if (qcp::detail::goingAway(mCurrentItem.data()))
            mCurrentItem = nullptr;
        return;
    }
    // Default fallback: 2-position items (e.g. QCPItemLine)
    auto positions = mCurrentItem->positions();
    if (positions.size() == 2) {
        const QPointer<QCPItem> alive(mCurrentItem);
        positions[0].setType(QCPItemPosition::ptPlotCoords).setCoords(mAnchorKey, mAnchorValue);
        if (alive.isNull())
            return;
        positions[1].setType(QCPItemPosition::ptPlotCoords).setCoords(key, value);
    }
}

void QCPItemCreationState::commitItem()
{
    auto* item = mCurrentItem.data();
    mCurrentItem = nullptr;
    mKeyAxis = nullptr;
    mValueAxis = nullptr;
    mState = State::Idle;
    if (!mPlot->creationModeEnabled())
        mPlot->setCursor(Qt::ArrowCursor);
    mPlot->replot(QCustomPlot::rpQueuedReplot);
    if (item)
        qcpEmitIf(this, mPlot, &QCPItemCreationState::itemCreated,
                  [alive = QPointer<QCPItem>(item)]
                  { return !alive.isNull() && !qcp::detail::goingAway(alive.data()); }, item);
}

void QCPItemCreationState::cancelItem()
{
    const QPointer<QCPItemCreationState> self(this);
    if (mCurrentItem) {
        mPlot->removeItem(QCPHandle<QCPItem>(mCurrentItem));
        if (self.isNull())
            return; // a signal's slot deleted the plot, and this state with it
        mCurrentItem = nullptr;
    }
    mKeyAxis = nullptr;
    mValueAxis = nullptr;
    mState = State::Idle;
    if (!mPlot->creationModeEnabled())
        mPlot->setCursor(Qt::ArrowCursor);
    mPlot->replot(QCustomPlot::rpQueuedReplot);
    qcpEmit(this, mPlot, &QCPItemCreationState::itemCanceled);
}

void QCPItemCreationState::updateItemPosition(const QPointF& pixelPos)
{
    if (!mCurrentItem || !mKeyAxis || !mValueAxis) return;

    const QCP::Data data = dataAt(mKeyAxis, mValueAxis, pixelPos);
    applyPositioner(data.x, data.y);
}

bool QCPItemCreationState::rebindPositions(QCPItem* item, QCPAxis* keyAxis,
                                            QCPAxis* valueAxis, QCPAxisRect* axisRect)
{
    const QCPHandle<QCPAxisRect> target(axisRect);
    const QPointer<QCPItem> alive(item);
    for (auto pos : item->positions())
    {
        pos.setAxes(QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis))
            .setAxisRect(target);
        if (alive.isNull())
            return false; // a slot took the item out under the loop
    }
    // The item draws in that rect too: spans take their full height or width from the clip rect.
    item->setClipAxisRect(target);
    return true;
}

QCPAxisRect* QCPItemCreationState::axisRectAt(const QPointF& pos) const
{
    return mPlot->axisRectAt(pos);
}

void QCPItemCreationState::drawBadge(QCPPainter* painter, const QRect& axisRectArea)
{
    painter->save();
    QFont badgeFont = painter->font();
    badgeFont.setPointSize(8);
    painter->setFont(badgeFont);
    QString label = QStringLiteral("Create");
    QFontMetrics fm(badgeFont);
    QRect textRect = fm.boundingRect(label);
    int padding = 4;
    int margin = 6;
    QRect badge(axisRectArea.right() - textRect.width() - 2 * padding - margin,
                axisRectArea.bottom() - textRect.height() - 2 * padding - margin,
                textRect.width() + 2 * padding,
                textRect.height() + 2 * padding);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(255, 159, 67, 40));
    painter->drawRoundedRect(badge, 4, 4);
    painter->setPen(QColor(255, 159, 67));
    painter->drawText(badge, Qt::AlignCenter, label);
    painter->restore();
}
