#include "item-crosshair.h"

#include "../axis/axis.h"
#include "../core.h"
#include "../data-locator.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../painting/draw-context.h"
#include "../theme.h"
#include "../themed-colors.h"

#include <QMouseEvent>
#include <QScopedValueRollback>
#include <array>
#include <cmath>

QCPItemCrosshair::QCPItemCrosshair()
{
    setSelectable(QCP::stNone);
}

QCPItemCrosshair::~QCPItemCrosshair() = default;

void QCPItemCrosshair::followTheme(const QCPTheme& theme)
{
    mThemedColors.follow(*this, qcp::detail::ThemedColor::Pen, theme.foreground(), &QCPItemCrosshair::pen,
                         &QCPItemCrosshair::setPen);
}

void QCPItemCrosshair::setPen(const QPen& pen)
{
    mThemedColors.claim(qcp::detail::ThemedColor::Pen);
    change(mPen, pen, &QCPItemCrosshair::penChanged);
}

void QCPItemCrosshair::setLabelVisible(bool visible)
{
    change(mLabelVisible, visible, &QCPItemCrosshair::labelVisibleChanged);
}

void QCPItemCrosshair::setPlottable(const QCPHandle<QCPPlottable>& plottable)
{
    const auto read = plottable.read(nullptr, "the plottable handle is dead");
    if (read.refused())
        return;
    QCP_CHECK_OR_RETURN(!read.live() || (read.live()->area() && read.live()->area().get() == clipAxisRect().get()),
                        "a crosshair snaps to a plottable of its own axis rect", );
    if (mPlottable.get() == read.live())
        return;
    const QCPEmissionScope scope;
    mPlottable = QCPHandle<QCPPlottable>(read.live());
    qcpEmit(this, mParentPlot, &QCPItemCrosshair::plottableChanged, mPlottable);
}

void QCPItemCrosshair::parentPlotInitialized(QCustomPlot* plot)
{
    QCPItem::parentPlotInitialized(plot);
    // It keeps no event.
    const QScopedValueRollback internally(qcp::detail::connectingInternally(), true);
    mMouse = connect(plot, &QCustomPlot::mouseMove, this,
                     [this](QMouseEvent* event) { moveTo(event->position()); });
}

void QCPItemCrosshair::didLeavePlot()
{
    disconnect(mMouse);
    mPlottable = nullptr;
    mAt.reset();
}

void QCPItemCrosshair::moveTo(QPointF pixel)
{
    const auto rect = clipAxisRect();
    const QCPAxis* const key = rect ? rect->xAxis().get() : nullptr;
    const QCPAxis* const value = rect ? rect->yAxis().get() : nullptr;
    std::optional<QCP::Data> at;
    std::optional<double> cell;
    if (key && value && visible() && QRectF(rect->rect()).contains(pixel))
    {
        at = QCP::Data { key->pixelToCoord(pixel.x()), value->pixelToCoord(pixel.y()) };
        QCPDataLocator locator;
        locator.setPlottable(mPlottable);
        // One of another rect tells nothing here: this item may have moved there.
        if (mPlottable && mPlottable->area().get() == rect.get() && locator.locate(pixel))
        {
            // In the pixels of the plottable's own axes: they may be other ones of the rect.
            const QPointF found = mPlottable->coordsToPixels(locator.key(), locator.value());
            at = QCP::Data { key->pixelToCoord(found.x()), value->pixelToCoord(found.y()) };
            if (std::isfinite(locator.data()))
                cell = locator.data();
        }
        const QPointF middle = QRectF(rect->rect()).center();
        mLabelSide = (pixel.x() > middle.x() ? Qt::AlignRight : Qt::AlignLeft)
            | (pixel.y() < middle.y() ? Qt::AlignTop : Qt::AlignBottom);
    }
    const auto same = [](const std::optional<QCP::Data>& a, const std::optional<QCP::Data>& b)
    { return a.has_value() == b.has_value() && (!a || (a->x == b->x && a->y == b->y)); };
    if (same(at, mAt) && cell == mCellValue)
        return;
    const QCPEmissionScope scope;
    mAt = at;
    mCellValue = cell;
    update();
    if (mParentPlot)
        mParentPlot->requestReplot();
    qcpEmit(this, mParentPlot, &QCPItemCrosshair::moved);
}

QString QCPItemCrosshair::label() const
{
    const auto rect = clipAxisRect();
    if (!mAt || !rect || !mParentPlot)
        return { };
    const QLocale locale = mParentPlot->locale();
    const auto written = [&](const QCPAxis* axis, double coord)
    {
        const auto ticker = axis ? axis->ticker() : nullptr;
        const QString text = ticker ? ticker->getTickLabel(coord, locale, QLatin1Char('g'), 6) : QString();
        return text.isEmpty() ? locale.toString(coord, 'g', 6) : text;
    };
    QString text = written(rect->xAxis().get(), mAt->x) + QStringLiteral(", ") + written(rect->yAxis().get(), mAt->y);
    if (mCellValue)
        text += QStringLiteral(": ") + locale.toString(*mCellValue, 'g', 6);
    return text;
}

void QCPItemCrosshair::draw(QCPDrawContext& context) const
{
    if (!mAt)
        return;
    context.polyline(std::array<QCP::Position, 2> { QCP::RatioXDataY { 0.0, mAt->y }, QCP::RatioXDataY { 1.0, mAt->y } },
                     mPen);
    context.polyline(std::array<QCP::Position, 2> { QCP::DataXRatioY { mAt->x, 0.0 }, QCP::DataXRatioY { mAt->x, 1.0 } },
                     mPen);
    if (!mLabelVisible)
        return;
    const double dx = mLabelSide & Qt::AlignRight ? -6 : 6, dy = mLabelSide & Qt::AlignTop ? 6 : -6;
    QColor behind = context.theme().background();
    behind.setAlpha(200);
    context.text(*mAt + QCP::PixelOffset { dx, dy }, label(),
                 { .font = mParentPlot->font(), .color = mPen.color(), .brush = behind, .alignment = mLabelSide,
                   .padding = QMarginsF(3, 1, 3, 1) });
}
