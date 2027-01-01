#include "plottable-contoured.h"
#include <algorithm>

/*! \fn void QCPContoured::contourLevelsChanged(const QVector<double>& contourLevels)

  This signal is emitted when \ref contourLevels changes, after the plot delivers its deferred signals.
*/

/*! \fn void QCPContoured::contourFillChanged(QCP::ContourFill contourFill)

  This signal is emitted when \ref contourFill changes, after the plot delivers its deferred signals.
*/

/*! \fn void QCPContoured::contourPenChanged(const QPen& contourPen)

  This signal is emitted when \ref contourPen changes, after the plot delivers its deferred signals.
*/

/*! \fn void QCPContoured::contourStylesChanged()

  This signal is emitted when \ref contourStyles changes, after the plot delivers its deferred signals.
*/

/*! \fn void QCPContoured::contourLabelFormatChanged()

  This signal is emitted when \ref contourLabelFormat changes, after the plot delivers its deferred signals.
*/

/*! \fn void QCPContoured::contourLabelEnabledChanged(bool contourLabelEnabled)

  This signal is emitted when \ref contourLabelEnabled changes, after the plot delivers its deferred signals.
*/

QCPContoured::QCPContoured(bool transparentNan) : QCPColorMapped(transparentNan)
{
    connect(&mContours.pipeline(), &QCPContourPipeline::finished, this, [this]
            {
                update();
                colorBandsChanged();
            });
    connect(&mContours.pipeline(), &QCPContourPipeline::busyChanged, this, [this] { updateEffectiveBusy(); });
}

void QCPContoured::retireParts()
{
    mContours.pipeline().retire();
    QCPColorMapped::retireParts();
}

void QCPContoured::drawContours(QCPDrawContext& context) const
{
    const QCPRange range = dataRange();
    const auto colourOf = [&, gradient = gradient()](double value) mutable
    { return qUnpremultiply(gradient.color(std::clamp(value, range.lower, range.upper), range, dataScale())); };
    const_cast<QCPContourOverlay&>(mContours).draw(context, colourOf);
}

void QCPContoured::setContourLevels(const QVector<double>& levels)
{
    editContours<true>([&] { return mContours.setLevels(levels); },
                       &QCPContoured::contourLevelsChanged, levels);
}

void QCPContoured::setContourFill(QCP::ContourFill fill)
{
    editContours<true>([&] { return mContours.setFill(fill); }, &QCPContoured::contourFillChanged, fill);
}

void QCPContoured::setContourPen(const QPen& pen)
{
    editContours([&] { return mContours.setPen(pen); }, &QCPContoured::contourPenChanged, pen);
}

void QCPContoured::setContourStyles(const QVector<QCPContourStyle>& styles)
{
    const qcp::MisuseSite site(std::source_location::current());
    editContours([&] { return mContours.setStyles(styles); }, &QCPContoured::contourStylesChanged);
}

void QCPContoured::setContourLabelFormat(const QCPContourLabelFormat& format)
{
    const qcp::MisuseSite site(std::source_location::current());
    editContours([&] { return mContours.setLabelFormat(format); },
                 &QCPContoured::contourLabelFormatChanged);
}

void QCPContoured::setContourLabelEnabled(bool enabled)
{
    editContours([&] { return mContours.setLabelsEnabled(enabled); },
                 &QCPContoured::contourLabelEnabledChanged, enabled);
}

void QCPContoured::setAutoContourLevels(int count)
{
    editContours<true>([&] { return mContours.setAutoLevels(count); },
                       &QCPContoured::contourLevelsChanged, QVector<double>());
}
