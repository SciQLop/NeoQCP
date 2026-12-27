#include "plottable-bubbles.h"

#include "../axis/axis.h"
#include "../core.h"
#include "../layoutelements/layoutelement-legend.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../painting/painter.h"
#include "../selection.h"
#include "../signal-delivery.h"
#include "../teardown.h"

#include <QFontMetrics>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace
{
constexpr int kSwatchGap = 6;

QString sizeText(double size)
{
    return QString::number(size, 'g', 6);
}

std::vector<double> noColors(std::size_t rows)
{
    return std::vector<double>(rows, std::numeric_limits<double>::quiet_NaN());
}
} // namespace

QCPBubblesData::QCPBubblesData() : key(0), value(0), size(0), color(0) { }

QCPBubblesData::QCPBubblesData(double key, double value, double size, double color)
        : key(key), value(value), size(size), color(color)
{
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPBubbles
////////////////////////////////////////////////////////////////////////////////////////////////////

QCPBubbles::QCPBubbles()
        : QCPPlottable1D<QCPBubblesData, QCPColorMapped>(QCP::Capabilities { })
{
}

QCPBubbles::~QCPBubbles()
{
    beginTeardown(this);
    closeFeed();
}

QCPRowsFeed<QCPBubbles> QCPBubbles::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return { feedChannel(), this };
}

void QCPBubbles::setData(std::vector<double> keys, std::vector<double> values,
                         std::vector<double> sizes, std::vector<double> colors,
                         bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, sizes, colors),
                        "keys, values, sizes and colours have different sizes");
    setColumns(std::move(keys),
               qcp::detail::listOf(std::move(values), std::move(sizes), std::move(colors)),
               alreadySorted);
}

void QCPBubbles::setData(std::vector<double> keys, std::vector<double> values,
                         std::vector<double> sizes, bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, sizes),
                        "keys, values and sizes have different sizes");
    auto colors = noColors(keys.size());
    setColumns(std::move(keys),
               qcp::detail::listOf(std::move(values), std::move(sizes), std::move(colors)),
               alreadySorted);
}

void QCPBubbles::addData(std::vector<double> keys, std::vector<double> values,
                         std::vector<double> sizes, std::vector<double> colors,
                         bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, sizes, colors),
                        "keys, values, sizes and colours have different sizes");
    addColumns(keys,
               qcp::detail::listOf(std::move(values), std::move(sizes), std::move(colors)),
               alreadySorted);
}

void QCPBubbles::addData(std::vector<double> keys, std::vector<double> values,
                         std::vector<double> sizes, bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, values, sizes),
                        "keys, values and sizes have different sizes");
    auto colors = noColors(keys.size());
    addColumns(keys, qcp::detail::listOf(std::move(values), std::move(sizes), std::move(colors)),
               alreadySorted);
}

void QCPBubbles::addData(double key, double value, double size, double color)
{
    addRow(QCPBubblesData(key, value, size, color));
}

void QCPBubbles::setMinimumDiameter(QCP::PixelLength diameter)
{
    QCP_CHECK_OR_RETURN(std::isfinite(diameter.px) && diameter.px >= 0.0,
                        "a diameter must be finite and not negative");
    setDiameters(diameter, mMaximumDiameter);
}

void QCPBubbles::setMaximumDiameter(QCP::PixelLength diameter)
{
    QCP_CHECK_OR_RETURN(std::isfinite(diameter.px) && diameter.px >= 0.0,
                        "a diameter must be finite and not negative");
    setDiameters(mMinimumDiameter, diameter);
}

void QCPBubbles::setDiameters(QCP::PixelLength minimum, QCP::PixelLength maximum)
{
    const QCPEmissionScope scope;
    QCP_CHECK_OR_RETURN(std::isfinite(minimum.px) && std::isfinite(maximum.px) && minimum.px >= 0.0
                            && maximum.px >= minimum.px,
                        "diameters need 0 <= minimum <= maximum");
    if (minimum == mMinimumDiameter && maximum == mMaximumDiameter)
        return;
    mMinimumDiameter = minimum;
    mMaximumDiameter = maximum;
    update();
    markLegendRows();
    qcpEmit(this, mParentPlot, &QCPBubbles::diametersChanged, mMinimumDiameter, mMaximumDiameter);
}

QCPRange QCPBubbles::sizeRange() const
{
    if (mFixedSizeRange)
        return *mFixedSizeRange;
    if (!mAutoSizeValid)
    {
        double lower = 0, upper = 0;
        bool found = false;
        const Rows rows = currentRows();
        for (const QCPBubblesData& row : rows)
        {
            if (!std::isfinite(row.size))
                continue;
            if (!found)
            {
                lower = upper = row.size;
                found = true;
            }
            else
            {
                lower = std::min(lower, row.size);
                upper = std::max(upper, row.size);
            }
        }
        mAutoSizeRange = found ? QCPRange(lower, upper) : QCPRange(0, 0);
        mAutoSizeValid = true;
    }
    return mAutoSizeRange;
}

void QCPBubbles::setSizeRange(double minimum, double maximum)
{
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || !(minimum <= maximum))
    {
        qcp::reportMisuse(Q_FUNC_INFO, "a size range needs finite ends with minimum <= maximum");
        return;
    }
    mFixedSizeRange = QCPRange(minimum, maximum);
    update();
    markLegendRows();
}

void QCPBubbles::setSizeRange(const QCPRange& range)
{
    setSizeRange(range.lower, range.upper);
}

double QCPBubbles::diameterForSize(double size) const
{
    if (!std::isfinite(size))
        return 0.0;
    const QCPRange range = sizeRange();
    const double span = range.size();
    const double t = span > 0.0 ? std::clamp((size - range.lower) / span, 0.0, 1.0) : 0.5;
    const double minArea = mMinimumDiameter.px * mMinimumDiameter.px;
    const double maxArea = mMaximumDiameter.px * mMaximumDiameter.px;
    return std::sqrt(std::max(0.0, minArea + t * (maxArea - minArea)));
}

QCPRange QCPBubbles::colorDataBounds(bool& found) const
{
    found = false;
    double lower = 0, upper = 0;
    const Rows rows = currentRows();
    for (const QCPBubblesData& row : rows)
    {
        if (!std::isfinite(row.color))
            continue;
        if (!found)
        {
            lower = upper = row.color;
            found = true;
        }
        else
        {
            lower = std::min(lower, row.color);
            upper = std::max(upper, row.color);
        }
    }
    return found ? QCPRange(lower, upper) : QCPRange();
}

QCPRange QCPBubbles::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    foundRange = false;
    double lower = 0, upper = 0;
    const Rows rows = currentRows();
    for (const QCPBubblesData& row : rows)
    {
        if (!std::isfinite(row.key) || !std::isfinite(row.value) || !std::isfinite(row.size))
            continue;
        const bool inDomain = inSignDomain == QCP::sdBoth
            || (inSignDomain == QCP::sdNegative ? row.key < 0 : row.key > 0);
        if (!inDomain)
            continue;
        if (!foundRange)
        {
            lower = upper = row.key;
            foundRange = true;
        }
        else
        {
            lower = std::min(lower, row.key);
            upper = std::max(upper, row.key);
        }
    }
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

QCPRange QCPBubbles::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                   const QCPRange& inKeyRange) const
{
    foundRange = false;
    const bool restricted = inKeyRange != QCPRange();
    double lower = 0, upper = 0;
    const Rows rows = currentRows();
    for (const QCPBubblesData& row : rows)
    {
        if (!std::isfinite(row.key) || !std::isfinite(row.value) || !std::isfinite(row.size))
            continue;
        if (restricted && !inKeyRange.contains(row.key))
            continue;
        const bool inDomain = inSignDomain == QCP::sdBoth
            || (inSignDomain == QCP::sdNegative ? row.value < 0 : row.value > 0);
        if (!inDomain)
            continue;
        if (!foundRange)
        {
            lower = upper = row.value;
            foundRange = true;
        }
        else
        {
            lower = std::min(lower, row.value);
            upper = std::max(upper, row.value);
        }
    }
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

void QCPBubbles::rowsChanged()
{
    mAutoSizeValid = false;
    const bool hadColors = std::exchange(
        mHasColors, std::ranges::any_of(currentRows(), [](const QCPBubblesData& row)
                                        { return std::isfinite(row.color); }));
    // Bubbles that lose their colours keep the scale, to hear of its changes. It hides without a user
    // that shows it.
    if (mHasColors && !namedColorScale())
        followKeyAxisRectScale();
    else if (hadColors != mHasColors)
        scaleUseChanged();
    markLegendRows();
}

void QCPBubbles::cycleColorsChanged()
{
    update();
    markLegendRows();
}

void QCPBubbles::setPen(const QPen& pen)
{
    QCPPlottable1D<QCPBubblesData, QCPColorMapped>::setPen(pen);
    markLegendRows();
}

void QCPBubbles::draw(QCPDrawContext& context) const
{
    if (!hasRows())
        return;
    struct Disc
    {
        qsizetype index;
        double key, value, radius;
        double colorValue;
        QColor fill;
    };
    const Rows rows = currentRows();
    auto begin = rows.begin();
    auto end = rows.end();
    const QCPKeyWindow window = context.keyWindow();
    if (window.keys.size() > 0.0)
    {
        const QCPRange keys = window.widened(std::max(mMinimumDiameter.px, mMaximumDiameter.px) * 0.5);
        begin = rows.findBegin(keys.lower, false);
        end = rows.findEnd(keys.upper, false);
    }
    std::vector<Disc> discs;
    discs.reserve(static_cast<std::size_t>(std::max<qsizetype>(0, end.index() - begin.index())));
    QCPColorGradient gradient = this->gradient();
    const QCPRange colorRange = dataRange();
    const QCPScale colorScale = dataScale();
    for (auto it = begin; it != end; ++it)
    {
        const QCPBubblesData row = *it;
        if (!std::isfinite(row.key) || !std::isfinite(row.value) || !std::isfinite(row.size))
            continue;
        const double radius = diameterForSize(row.size) / 2.0;
        if (!(radius > 0.0))
            continue;
        Disc disc { it.index(), row.key, row.value, radius, row.color, QColor() };
        if (std::isfinite(row.color))
            disc.fill = QColor::fromRgba(qUnpremultiply(gradient.color(row.color, colorRange, colorScale)));
        else
            disc.fill = mPen.color();
        discs.push_back(std::move(disc));
    }
    std::stable_sort(discs.begin(), discs.end(), [](const Disc& a, const Disc& b)
                     { return a.radius > b.radius; });
    const bool selectedAny = selected();
    const bool ownPen = mThemedColors.claimed(qcp::detail::ThemedColor::Pen);
    for (const Disc& disc : discs)
    {
        const bool selectedRow = selectedAny && selection().contains(disc.index);
        QBrush brush = disc.fill;
        QPen pen = std::isfinite(disc.colorValue) && !ownPen ? QPen(Qt::NoPen) : mPen;
        if (selectedRow && mSelectionDecorator)
        {
            pen = mSelectionDecorator->pen();
            if (mSelectionDecorator->brush().style() != Qt::NoBrush)
                brush = mSelectionDecorator->brush();
        }
        context.setDataIndex(disc.index);
        context.circle(QCP::Data { disc.key, disc.value }, QCP::PixelLength { disc.radius }, pen,
                       brush);
    }
    context.setDataIndex(-1);
}

void QCPBubbles::drawLegendIcon(QCPDrawContext& icon) const
{
    const QColor fill = mPen.color();
    const QCP::Position centre { QCP::AxisRatio { 0.5, 0.5 } };
    icon.circle(centre, QCP::PixelLength { 6.0 }, QPen(Qt::NoPen), QBrush(fill));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPBubbleSizeLegendItem
////////////////////////////////////////////////////////////////////////////////////////////////////

namespace
{
//! Three pixels more than the disc: a layer clips one pixel higher and antialiasing draws half a
//! pixel lower, which would cut its bottom.
int rowHeight(const QFontMetrics& font, double disc)
{
    return std::max(font.height() + 4, int(std::ceil(disc)) + 3);
}
}

QCPBubbleSizeLegendItem::QCPBubbleSizeLegendItem(QCPLegend* parent, QCPBubbles* bubbles,
                                                 double size)
        : QCPLegendItem(parent)
        , mBubbles(bubbles)
        , mRepresented(bubbles)
        , mSize(size)
{
    leaveLegendWhenDestroyed(bubbles);
}

qcp::HandleFor<QCPBubbles> QCPBubbleSizeLegendItem::bubbles() const
{
    return qcp::makeHandle<qcp::HandleFor<QCPBubbles>>(mBubbles);
}

QCP::PixelLength QCPBubbleSizeLegendItem::diameter() const
{
    return mBubbles ? QCP::PixelLength { mBubbles->diameterForSize(mSize) } : QCP::PixelLength { };
}

QFont QCPBubbleSizeLegendItem::effectiveFont() const
{
    const QFont font = mSelected ? mSelectedFont : mFont;
    return font.pointSize() > 0 || !legend() ? font : legend()->font();
}

QSize QCPBubbleSizeLegendItem::minimumOuterSizeHint() const
{
    const QFontMetrics fm = QCP::paintedMetrics(effectiveFont());
    const double disc = diameter().px;
    const int iconWidth = int(std::ceil(std::max(1.0, disc)));
    const int height = rowHeight(fm, disc);
    return { mMargins.left() + iconWidth + kSwatchGap + fm.horizontalAdvance(sizeText(mSize))
                 + mMargins.right(),
             mMargins.top() + height + mMargins.bottom() };
}

void QCPBubbleSizeLegendItem::draw(QCPPainter* painter)
{
    if (!mBubbles)
        return;
    const QFont font = effectiveFont();
    const QFontMetrics fm = QCP::paintedMetrics(font);
    const double disc = diameter().px;
    const int iconWidth = int(std::ceil(std::max(1.0, disc)));
    const int height = rowHeight(fm, disc);
    const QRectF box(mRect.left(), mRect.top(), iconWidth, height);
    const QPointF centre(box.left() + box.width() / 2.0, box.top() + box.height() / 2.0);
    painter->setPen(Qt::NoPen);
    painter->setBrush(mBubbles->pen().color());
    painter->drawEllipse(centre, disc / 2.0, disc / 2.0);
    painter->setFont(font);
    painter->setPen(mSelected ? mSelectedTextColor : mTextColor);
    painter->drawText(QRectF(box.right() + kSwatchGap, mRect.top(),
                             mRect.width() - box.width() - kSwatchGap, height),
                      Qt::AlignLeft | Qt::AlignVCenter, sizeText(mSize));
}

void QCPLegend::addSizes(const QCPHandle<QCPBubbles>& bubblesHandle, const QVector<double>& sizes)
{
    QCPBubbles* const bubbles
        = bubblesHandle.read("no bubbles given", "the bubbles handle is dead").live();
    if (!bubbles)
        return;
    QCP_CHECK_OR_RETURN(bubbles->parentPlot() == parentPlot(),
                        "the bubbles belong to another plot", );
    QList<QCPBubbleSizeLegendItem*> old;
    for (int i = 0; i < itemCount(); ++i)
        if (auto* rowItem = qobject_cast<QCPBubbleSizeLegendItem*>(item(i));
            rowItem && rowItem->bubbles().get() == bubbles)
            old.append(rowItem);
    for (QCPBubbleSizeLegendItem* rowItem : old)
        removeItem(QCPHandle<QCPLegendItem>(rowItem));
    for (double size : sizes)
    {
        if (!std::isfinite(size))
        {
            qcp::reportMisuse(Q_FUNC_INFO, "legend sizes must be finite");
            continue;
        }
        addItem(std::make_unique<QCPBubbleSizeLegendItem>(this, bubbles, size));
    }
}
