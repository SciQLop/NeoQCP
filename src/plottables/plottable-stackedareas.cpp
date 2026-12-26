#include "plottable-stackedareas.h"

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
#include <QHashFunctions>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <typeinfo>

namespace
{
struct Band
{
    double low = 0;
    double high = 0;
};

using Bands = std::vector<Band>;

constexpr int kSwatchWidth = 16, kSwatchGap = 6;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

void bandsAt(const QCPDataSource& source, qsizetype row, QCPStackedAreas::Baseline baseline,
             Bands& bands)
{
    const int columns = source.columnCount();
    bands.assign(static_cast<std::size_t>(std::max(0, columns)), Band { });
    double up = 0;
    double down = 0;
    if (baseline == QCPStackedAreas::Baseline::Centered)
    {
        double positive = 0;
        double negative = 0;
        for (int c = 0; c < columns; ++c)
        {
            const double value = source.valueAt(c, row);
            if (!std::isfinite(value))
                continue;
            if (value > 0)
                positive += value;
            else if (value < 0)
                negative += value;
        }
        up = down = -(positive + negative) / 2.0;
    }
    for (int c = 0; c < columns; ++c)
    {
        double value = source.valueAt(c, row);
        if (!std::isfinite(value))
            value = 0;
        Band& band = bands[static_cast<std::size_t>(c)];
        if (value >= 0)
        {
            band.low = up;
            band.high = up + value;
            up = band.high;
        }
        else
        {
            band.low = down + value;
            band.high = down;
            down = band.low;
        }
    }
}

Band interpolate(const Band& a, const Band& b, double t)
{
    return { a.low + (b.low - a.low) * t, a.high + (b.high - a.high) * t };
}

bool inDomain(QCP::SignDomain domain, double value)
{
    return domain == QCP::sdBoth || (domain == QCP::sdNegative ? value < 0 : value > 0);
}

} // namespace

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPStackedAreasLegendItem
////////////////////////////////////////////////////////////////////////////////////////////////////

QCPStackedAreasLegendItem::QCPStackedAreasLegendItem(QCPLegend* parent, QCPStackedAreas* areas,
                                                     int column)
        : QCPLegendItem(parent)
        , mAreas(areas)
        , mRepresented(areas)
        , mColumn(column)
{
    leaveLegendWhenDestroyed(areas);
}

qcp::HandleFor<QCPStackedAreas> QCPStackedAreasLegendItem::stackedAreas() const
{
    return qcp::makeHandle<qcp::HandleFor<QCPStackedAreas>>(mAreas);
}

QFont QCPStackedAreasLegendItem::effectiveFont() const
{
    const QFont font = mSelected ? mSelectedFont : mFont;
    return font.pointSize() > 0 || !legend() ? font : legend()->font();
}

QSize QCPStackedAreasLegendItem::minimumOuterSizeHint() const
{
    const QFontMetrics fm = QCP::paintedMetrics(effectiveFont());
    const QString name = mAreas ? mAreas->columnName(mColumn) : QString();
    return { mMargins.left() + kSwatchWidth + kSwatchGap + fm.horizontalAdvance(name)
                 + mMargins.right(),
             mMargins.top() + fm.height() + 4 + mMargins.bottom() };
}

void QCPStackedAreasLegendItem::draw(QCPPainter* painter)
{
    if (!mAreas)
        return;
    const QFont font = effectiveFont();
    const QFontMetrics fm = QCP::paintedMetrics(font);
    const int rowHeight = fm.height() + 4;
    painter->setFont(font);
    const QRectF swatch(mRect.left() + mMargins.left(), mRect.top() + mMargins.top() + rowHeight / 4.0,
                        kSwatchWidth, rowHeight / 2.0);
    painter->fillRect(swatch, mAreas->columnColor(mColumn));
    painter->setPen(mSelected ? mSelectedTextColor : mTextColor);
    painter->drawText(QRectF(swatch.right() + kSwatchGap, mRect.top() + mMargins.top(),
                             mRect.width() - swatch.width() - kSwatchGap, rowHeight),
                      Qt::AlignLeft | Qt::AlignVCenter, mAreas->columnName(mColumn));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
//////////////////// QCPStackedAreas
////////////////////////////////////////////////////////////////////////////////////////////////////

QCPStackedAreas::QCPStackedAreas() : QCPPlottable()
{
    mSource = std::make_shared<QCPGrowableDataSource>();
    mOwned = std::static_pointer_cast<QCPGrowableDataSource>(mSource);
    setPen(QPen(Qt::NoPen));
}

QCPStackedAreas::~QCPStackedAreas()
{
    beginTeardown(this);
    closeFeed();
}

QCPRowsFeed<QCPStackedAreas> QCPStackedAreas::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return { feedChannel(), this };
}

int QCPStackedAreas::columnCount() const
{
    return mSource ? mSource->columnCount() : 0;
}

qsizetype QCPStackedAreas::rowCount() const
{
    return mSource ? mSource->size() : 0;
}

qsizetype QCPStackedAreas::dataCount() const
{
    return rowCount();
}

double QCPStackedAreas::keyAt(qsizetype row) const
{
    return mSource && row >= 0 && row < mSource->size() ? mSource->keyAt(row) : kNaN;
}

double QCPStackedAreas::valueAt(qsizetype row, int column) const
{
    if (!mSource || row < 0 || row >= mSource->size() || column < 0 || column >= mSource->columnCount())
        return kNaN;
    return mSource->valueAt(column, row);
}

QCPRange QCPStackedAreas::columnValueRange(int column, bool& found, QCP::SignDomain inSignDomain,
                                           const QCPRange& inKeyRange) const
{
    if (!mSource || column < 0 || column >= mSource->columnCount())
    {
        found = false;
        return QCPRange();
    }
    return mSource->valueRange(column, found, inSignDomain, inKeyRange);
}

QString QCPStackedAreas::columnName(int column) const
{
    if (column >= 0 && column < mNames.size())
        return mNames.at(column);
    return QStringLiteral("series %1").arg(column + 1);
}

QColor QCPStackedAreas::columnColor(int column) const
{
    return cycleColor(std::max(0, column));
}

int QCPStackedAreas::cycleSlots() const
{
    return std::max(1, columnCount());
}

QVector<double> QCPStackedAreas::stickyValues(QCPDrawnSide) const
{
    return { 0.0 };
}

bool QCPStackedAreas::validShape(const std::vector<double>& keys,
                                 const std::vector<std::vector<double>>& columns) const
{
    if (!std::all_of(keys.begin(), keys.end(), [](double key) { return std::isfinite(key); }))
    {
        qcp::reportMisuse(Q_FUNC_INFO, "keys must be finite");
        return false;
    }
    if (columns.empty() && !keys.empty())
    {
        qcp::reportMisuse(Q_FUNC_INFO, "stacked areas need at least one column");
        return false;
    }
    for (const std::vector<double>& column : columns)
        if (column.size() != keys.size())
        {
            qcp::reportMisuse(Q_FUNC_INFO, "keys and every column need the same length");
            return false;
        }
    return true;
}

std::shared_ptr<QCPGrowableDataSource> QCPStackedAreas::ownedSource() const
{
    if (!mOwned)
        qcp::reportMisuse(Q_FUNC_INFO, "the rows are not owned: setData() or setDataSource() with a growable source");
    return mOwned;
}

void QCPStackedAreas::announceDataChange()
{
    if (columnCount() > 0)
        reserveCycleSlots(columnCount());
    ++mRevision;
    update();
    refreshLegendRows();
    emitDataCommitted();
}

void QCPStackedAreas::setData(std::vector<double> keys, std::vector<std::vector<double>> columns,
                              bool alreadySorted)
{
    if (!validShape(keys, columns))
        return;
    auto source = std::make_shared<QCPGrowableDataSource>(std::move(keys), std::move(columns),
                                                          alreadySorted);
    mSource = source;
    mOwned = std::move(source);
    announceDataChange();
}

void QCPStackedAreas::setData(const QVector<double>& keys,
                              const std::vector<QVector<double>>& columns, bool alreadySorted)
{
    std::vector<std::vector<double>> copied;
    copied.reserve(columns.size());
    for (const QVector<double>& column : columns)
        copied.emplace_back(column.begin(), column.end());
    setData(std::vector<double>(keys.begin(), keys.end()), std::move(copied), alreadySorted);
}

void QCPStackedAreas::addData(std::vector<double> keys, std::vector<std::vector<double>> columns,
                              bool alreadySorted)
{
    if (!validShape(keys, columns))
        return;
    const auto source = ownedSource();
    if (!source)
        return;
    if (keys.empty())
        return;
    if (columnCount() > 0 && static_cast<int>(columns.size()) != columnCount())
    {
        qcp::reportMisuse(Q_FUNC_INFO, "the column count does not match the stacked areas");
        return;
    }
    QVector<double> qKeys(keys.begin(), keys.end());
    std::vector<QVector<double>> qColumns;
    qColumns.reserve(columns.size());
    for (std::vector<double>& column : columns)
        qColumns.emplace_back(column.begin(), column.end());
    if (source->append(qKeys, std::move(qColumns), alreadySorted))
        announceDataChange();
}

void QCPStackedAreas::addData(const QVector<double>& keys,
                              const std::vector<QVector<double>>& columns, bool alreadySorted)
{
    std::vector<std::vector<double>> copied;
    copied.reserve(columns.size());
    for (const QVector<double>& column : columns)
        copied.emplace_back(column.begin(), column.end());
    addData(std::vector<double>(keys.begin(), keys.end()), std::move(copied), alreadySorted);
}

void QCPStackedAreas::removeDataBefore(double sortKey)
{
    QCP_CHECK_OR_RETURN(!std::isnan(sortKey), "a NaN key bounds no rows: nothing to remove");
    const auto source = ownedSource();
    if (!source)
        return;
    if (source->removeBefore(sortKey))
        announceDataChange();
}

void QCPStackedAreas::removeDataAfter(double sortKey)
{
    QCP_CHECK_OR_RETURN(!std::isnan(sortKey), "a NaN key bounds no rows: nothing to remove");
    const auto source = ownedSource();
    if (!source)
        return;
    if (source->removeAfter(sortKey))
        announceDataChange();
}

void QCPStackedAreas::removeData(double from, double to)
{
    QCP_CHECK_OR_RETURN(!std::isnan(from) && !std::isnan(to),
                        "a NaN key bounds no rows: nothing to remove");
    const auto source = ownedSource();
    if (!source)
        return;
    if (source->removeBetween(from, to))
        announceDataChange();
}

void QCPStackedAreas::setDataSource(std::shared_ptr<QCPDataSource> source)
{
    if (mSource.get() == source.get())
        return;
    mSource = source;
    mOwned = std::dynamic_pointer_cast<QCPGrowableDataSource>(mSource);
    announceDataChange();
}

void QCPStackedAreas::setNames(const QStringList& names)
{
    const QCPEmissionScope scope;
    if (mNames == names)
        return;
    mNames = names;
    update();
    markLegendRowsDirty();
    qcpEmit(this, mParentPlot, &QCPStackedAreas::namesChanged, mNames);
}

void QCPStackedAreas::setBaseline(Baseline baseline)
{
    const QCPEmissionScope scope;
    if (mBaseline == baseline)
        return;
    mBaseline = baseline;
    update();
    qcpEmit(this, mParentPlot, &QCPStackedAreas::baselineChanged, mBaseline);
}

double QCPStackedAreas::dataMainKey(qsizetype index) const
{
    return keyAt(index);
}

double QCPStackedAreas::dataSortKey(qsizetype index) const
{
    return keyAt(index);
}

double QCPStackedAreas::dataMainValue(qsizetype index) const
{
    const double value = valueAt(index, 0);
    return std::isfinite(value) ? value : 0.0;
}

QCPRange QCPStackedAreas::dataValueRange(qsizetype index) const
{
    bool found = false;
    double lower = 0, upper = 0;
    for (int column = 0; column < columnCount(); ++column)
    {
        const double value = valueAt(index, column);
        if (!std::isfinite(value))
            continue;
        if (!found)
        {
            lower = upper = value;
            found = true;
        }
        else
        {
            lower = std::min(lower, value);
            upper = std::max(upper, value);
        }
    }
    return found ? QCPRange(lower, upper) : QCPRange();
}

QPointF QCPStackedAreas::dataPixelPosition(qsizetype index) const
{
    return rowCount() > 0 ? coordsToPixels(keyAt(index), dataMainValue(index)) : QPointF();
}

QCPDataSelection QCPStackedAreas::selectTestRect(const QRectF& rect, bool onlySelectable) const
{
    QCPDataSelection result;
    if ((onlySelectable && mSelectable == QCP::stNone) || rowCount() == 0 || !keyAxisRaw()
        || !valueAxisRaw())
        return result;
    double key1, value1, key2, value2;
    pixelsToCoords(rect.topLeft(), key1, value1);
    pixelsToCoords(rect.bottomRight(), key2, value2);
    const QCPRange keyRange(key1, key2);
    const QCPRange valueRange(value1, value2);
    const qsizetype begin = mSource->findBegin(keyRange.lower, false);
    const qsizetype end = mSource->findEnd(keyRange.upper, false);
    Bands bands;
    for (qsizetype row = begin; row < end; ++row)
    {
        if (!keyRange.contains(keyAt(row)))
            continue;
        bandsAt(*mSource, row, mBaseline, bands);
        for (const Band& band : bands)
            if (band.high >= valueRange.lower && band.low <= valueRange.upper)
            {
                result.addDataRange(QCPDataRange(row, row + 1), false);
                break;
            }
    }
    result.simplify();
    return result;
}

qsizetype QCPStackedAreas::findBegin(double sortKey, bool expandedRange) const
{
    return mSource ? mSource->findBegin(sortKey, expandedRange) : 0;
}

qsizetype QCPStackedAreas::findEnd(double sortKey, bool expandedRange) const
{
    return mSource ? mSource->findEnd(sortKey, expandedRange) : 0;
}

std::optional<double> QCPStackedAreas::hitTest(QCP::Pixels at, QVariant* details) const
{
    if (!mSource || rowCount() == 0 || columnCount() <= 0 || !keyAxisRaw() || !valueAxisRaw())
        return std::nullopt;
    const QPointF pixel(at.x, at.y);
    double key, value;
    pixelsToCoords(pixel, key, value);
    const qsizetype count = rowCount();
    const double tol = mParentPlot ? mParentPlot->selectionTolerance() : 5.0;
    qsizetype row = 0;
    double t = 0;
    if (key <= keyAt(0))
        row = 0;
    else if (key >= keyAt(count - 1))
        row = count - 1;
    else
    {
        const qsizetype upper = std::clamp(mSource->findBegin(key, false), qsizetype{0}, count);
        if (upper > 0 && keyAt(upper) == key)
            row = upper;
        else
        {
            row = std::max<qsizetype>(0, upper - 1);
            const double k0 = keyAt(row), k1 = keyAt(std::min(row + 1, count - 1));
            t = k1 > k0 ? std::clamp((key - k0) / (k1 - k0), 0.0, 1.0) : 0.0;
        }
    }
    const double rowKey = keyAt(row);
    const double keyPixel = keyAxisRaw()->orientation() == Qt::Horizontal
        ? coordsToPixels(rowKey, value).x()
        : coordsToPixels(rowKey, value).y();
    const double clickKeyPixel = keyAxisRaw()->orientation() == Qt::Horizontal ? pixel.x() : pixel.y();
    if (row == 0 && key < rowKey && std::abs(clickKeyPixel - keyPixel) > tol)
        return std::nullopt;
    if (row == count - 1 && key > rowKey && std::abs(clickKeyPixel - keyPixel) > tol)
        return std::nullopt;
    Bands a, b;
    bandsAt(*mSource, row, mBaseline, a);
    bandsAt(*mSource, std::min(row + 1, count - 1), mBaseline, b);
    const double valuePixel = valueAxisRaw()->coordToPixel(value);
    double bestGap = std::numeric_limits<double>::infinity();
    int bestColumn = -1;
    for (int c = 0; c < columnCount(); ++c)
    {
        const Band band = interpolate(a[static_cast<std::size_t>(c)], b[static_cast<std::size_t>(c)], t);
        const double p1 = valueAxisRaw()->coordToPixel(band.low);
        const double p2 = valueAxisRaw()->coordToPixel(band.high);
        const double low = std::min(p1, p2), high = std::max(p1, p2);
        const double gap = valuePixel < low ? low - valuePixel : valuePixel > high ? valuePixel - high : 0.0;
        if (gap < bestGap)
        {
            bestGap = gap;
            bestColumn = c;
        }
    }
    if (bestGap > tol)
        return std::nullopt;
    if (details)
    {
        QVariantMap map;
        map.insert(QStringLiteral("dataIndex"), qlonglong(row));
        if (bestColumn >= 0)
            map.insert(QStringLiteral("part"), bestColumn);
        *details = map;
    }
    return bestGap;
}

QCPRange QCPStackedAreas::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    if (!mSource)
    {
        foundRange = false;
        return QCPRange();
    }
    return mSource->keyRange(foundRange, inSignDomain);
}

QCPRange QCPStackedAreas::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                        const QCPRange& inKeyRange) const
{
    foundRange = false;
    if (!mSource || rowCount() == 0 || columnCount() <= 0)
        return QCPRange();
    const bool restricted = inKeyRange != QCPRange();
    const qsizetype begin = restricted ? mSource->findBegin(inKeyRange.lower, false) : 0;
    const qsizetype end = restricted ? mSource->findEnd(inKeyRange.upper, false) : rowCount();
    double lower = 0, upper = 0;
    bool anyFinite = false;
    Bands bands;
    for (qsizetype row = begin; row < end; ++row)
    {
        if (restricted && !inKeyRange.contains(keyAt(row)))
            continue;
        for (int c = 0; c < columnCount(); ++c)
            if (std::isfinite(valueAt(row, c)))
                anyFinite = true;
        bandsAt(*mSource, row, mBaseline, bands);
        for (const Band& band : bands)
        {
            double low = band.low, high = band.high;
            if (!std::isfinite(low) || !std::isfinite(high))
                continue;
            if (inSignDomain == QCP::sdPositive)
                low = std::max(low, 0.0);
            else if (inSignDomain == QCP::sdNegative)
                high = std::min(high, 0.0);
            if (!inDomain(inSignDomain, low) && !inDomain(inSignDomain, high))
                continue;
            if (!foundRange)
            {
                lower = low;
                upper = high;
                foundRange = true;
            }
            else
            {
                lower = std::min(lower, low);
                upper = std::max(upper, high);
            }
        }
    }
    if (!anyFinite)
        foundRange = false;
    return foundRange ? QCPRange(lower, upper) : QCPRange();
}

void QCPStackedAreas::draw(QCPDrawContext& context) const
{
    if (!mSource || rowCount() < 2 || columnCount() <= 0 || !keyAxisRaw() || !valueAxisRaw())
        return;
    const QCPDataSource& source = *mSource;
    const qsizetype count = source.size();
    qsizetype begin = 0;
    qsizetype end = count;
    const QCPKeyWindow window = context.keyWindow();
    if (window.keys.size() > 0.0)
    {
        begin = std::clamp(source.findBegin(window.keys.lower, true), qsizetype{0}, count);
        end = std::clamp(source.findEnd(window.keys.upper, true), qsizetype{0}, count);
    }
    if (end - begin < 2)
        return;
    const QCPAxis* const keyAxis = keyAxisRaw();
    const QCPScale keyScale = keyAxis->scale();
    const QCPRange keyRange = keyAxis->range();
    const double scaleLow = keyScale.toScale(keyRange.lower);
    const double scaleHigh = keyScale.toScale(keyRange.upper);
    const double scaleSpan = std::abs(scaleHigh - scaleLow);
    const double scalePixels = qcpKeyPixelsPerScaleUnit(*keyAxis);
    const qsizetype pixelColumns = scalePixels > 0.0 && scaleSpan > 0.0
        ? std::max<qsizetype>(1, qsizetype(std::floor(scaleSpan * scalePixels)))
        : 0;
    const int columns = columnCount();
    const bool dense = !selected() && pixelColumns >= 1 && end - begin > pixelColumns;
    if (dense)
    {
        context.noteTransformDependency();
        const double scaleMinimum = std::min(scaleLow, scaleHigh);
        const double binWidth = scaleSpan / double(pixelColumns);
        struct ColumnPoints
        {
            std::vector<QPointF> high;
            std::vector<QPointF> low;
        };
        std::vector<ColumnPoints> columnsOut(static_cast<std::size_t>(columns));
        std::vector<double> low(static_cast<std::size_t>(columns),
                                std::numeric_limits<double>::infinity());
        std::vector<double> high(static_cast<std::size_t>(columns),
                                 -std::numeric_limits<double>::infinity());
        qint64 currentBin = -1;
        bool hasBin = false;
        Bands bands;
        const auto flushBin = [&]()
        {
            if (!hasBin)
                return;
            const double key = keyScale.fromScale(scaleMinimum
                                                  + (double(currentBin) + 0.5) * binWidth);
            if (std::isfinite(key))
                for (int c = 0; c < columns; ++c)
                    if (std::isfinite(low[std::size_t(c)]) && std::isfinite(high[std::size_t(c)]))
                    {
                        columnsOut[std::size_t(c)].high.emplace_back(key, high[std::size_t(c)]);
                        columnsOut[std::size_t(c)].low.emplace_back(key, low[std::size_t(c)]);
                        low[std::size_t(c)] = std::numeric_limits<double>::infinity();
                        high[std::size_t(c)] = -std::numeric_limits<double>::infinity();
                    }
            hasBin = false;
        };
        for (qsizetype row = begin; row < end; ++row)
        {
            const double position = keyScale.toScale(source.keyAt(row));
            if (!std::isfinite(position) || position < scaleMinimum
                || position > scaleMinimum + scaleSpan)
                continue;
            const qint64 bin = std::clamp<qint64>(
                qint64(std::floor((position - scaleMinimum) / binWidth)), 0, pixelColumns - 1);
            if (bin != currentBin)
            {
                flushBin();
                currentBin = bin;
                hasBin = true;
            }
            bandsAt(source, row, mBaseline, bands);
            for (int c = 0; c < columns; ++c)
            {
                const Band& band = bands[std::size_t(c)];
                low[std::size_t(c)] = std::min(low[std::size_t(c)], band.low);
                high[std::size_t(c)] = std::max(high[std::size_t(c)], band.high);
            }
        }
        flushBin();
        for (int c = 0; c < columns; ++c)
        {
            ColumnPoints& points = columnsOut[std::size_t(c)];
            if (points.high.size() < 2)
                continue;
            const QBrush brush(columnColor(c));
            if (brush.style() == Qt::NoBrush || brush.color().alpha() == 0)
                continue;
            auto upper = std::make_shared<const std::vector<QPointF>>(std::move(points.high));
            auto lower = std::make_shared<const std::vector<QPointF>>(std::move(points.low));
            context.fillBetween(upper, lower, brush);
            if (mPen.style() != Qt::NoPen)
                context.polyline(upper, mPen);
        }
    }
    else
    {
        struct OpenRun
        {
            bool open = false;
            bool selected = false;
            QBrush brush;
            QPen pen;
            std::vector<QPointF> upper;
            std::vector<QPointF> lower;
        };
        std::vector<OpenRun> runs(static_cast<std::size_t>(columns));
        const auto flushRun = [&](int c)
        {
            OpenRun& run = runs[std::size_t(c)];
            if (!run.open)
                return;
            if (run.upper.size() >= 2)
            {
                auto upper = std::make_shared<const std::vector<QPointF>>(std::move(run.upper));
                auto lower = std::make_shared<const std::vector<QPointF>>(std::move(run.lower));
                context.fillBetween(upper, lower, run.brush);
                if (run.pen.style() != Qt::NoPen)
                    context.polyline(upper, run.pen);
            }
            run = OpenRun();
        };
        Bands previous, next;
        bandsAt(source, begin, mBaseline, previous);
        for (qsizetype row = begin; row + 1 < end; ++row)
        {
            bandsAt(source, row + 1, mBaseline, next);
            const bool selectedRow = selection().contains(row) || selection().contains(row + 1);
            const double k0 = source.keyAt(row), k1 = source.keyAt(row + 1);
            for (int c = 0; c < columns; ++c)
            {
                const Band& a = previous[std::size_t(c)];
                const Band& b = next[std::size_t(c)];
                if (!(a.high > a.low) && !(b.high > b.low))
                {
                    flushRun(c);
                    continue;
                }
                QBrush brush(columnColor(c));
                if (selectedRow && mSelectionDecorator
                    && mSelectionDecorator->brush().style() != Qt::NoBrush)
                    brush = mSelectionDecorator->brush();
                const QPen pen = selectedRow && mSelectionDecorator ? mSelectionDecorator->pen()
                                                                     : mPen;
                if (brush.style() == Qt::NoBrush || brush.color().alpha() == 0)
                {
                    flushRun(c);
                    continue;
                }
                OpenRun& run = runs[std::size_t(c)];
                if (run.open
                    && (run.selected != selectedRow || run.brush != brush || run.pen != pen))
                    flushRun(c);
                if (!run.open)
                {
                    run.open = true;
                    run.selected = selectedRow;
                    run.brush = brush;
                    run.pen = pen;
                    run.upper.emplace_back(k0, a.high);
                    run.lower.emplace_back(k0, a.low);
                }
                run.upper.emplace_back(k1, b.high);
                run.lower.emplace_back(k1, b.low);
            }
            std::swap(previous, next);
        }
        for (int c = 0; c < columns; ++c)
            flushRun(c);
    }
    if (mSelectionDecorator && !selection().isEmpty()
        && typeid(*mSelectionDecorator) != typeid(QCPSelectionDecorator))
    {
        context.painter(
            [this](QCPPainter& painter, const QCPTransform&)
            {
                if (mSelectionDecorator)
                    mSelectionDecorator->drawDecoration(&painter, selection());
            });
    }
}

void QCPStackedAreas::drawLegendIcon(QCPDrawContext& icon) const
{
    const QCP::AxisRatio lowerLeft { 0.165, 0.165 };
    const QCP::AxisRatio upperRight { 0.835, 0.835 };
    icon.rect(lowerLeft, upperRight, QPen(Qt::NoPen), QBrush(columnColor(0)));
}

void QCPStackedAreas::removeLegendRows(QCPLegend* legend) const
{
    QList<QCPStackedAreasLegendItem*> rows;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPStackedAreasLegendItem*>(legend->item(i));
            item && item->stackedAreas().get() == this)
            rows.append(item);
    for (QCPStackedAreasLegendItem* item : rows)
        legend->removeItem(QCPHandle<QCPLegendItem>(item));
}

void QCPStackedAreas::doAddToLegend(QCPLegend* legend)
{
    QCP_CHECK_OR_RETURN(legendAllowed(), "the stacked areas are grouped or do not want a legend row");
    QCP_CHECK_OR_RETURN(legend->parentPlot() == mParentPlot,
                        "the legend isn't in the same QCustomPlot as these areas");
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPStackedAreasLegendItem*>(legend->item(i));
            item && item->stackedAreas().get() == this)
            return;
    for (int column = 0; column < columnCount(); ++column)
        legend->addItem(std::make_unique<QCPStackedAreasLegendItem>(legend, const_cast<QCPStackedAreas*>(this),
                                                                    column));
}

void QCPStackedAreas::doRemoveFromLegend(QCPLegend* legend) const
{
    removeLegendRows(legend);
    QCPPlottable::doRemoveFromLegend(legend);
}

void QCPStackedAreas::refreshLegendRowsIn(QCPLayoutElement* element)
{
    if (!element)
        return;
    if (auto* legend = qobject_cast<QCPLegend*>(element))
    {
        bool hasRows = false;
        for (int i = 0; i < legend->itemCount(); ++i)
            if (auto* item = qobject_cast<QCPStackedAreasLegendItem*>(legend->item(i));
                item && item->stackedAreas().get() == this)
            {
                hasRows = true;
                break;
            }
        if (hasRows && !qcp::detail::goingAway(legend))
        {
            removeLegendRows(legend);
            doAddToLegend(legend);
        }
        return;
    }
    for (QCPLayoutElement* child : element->elementsRaw(false))
        refreshLegendRowsIn(child);
}

void QCPStackedAreas::refreshLegendRows()
{
    if (!mParentPlot)
        return;
    refreshLegendRowsIn(mParentPlot->plotLayout());
}

void QCPStackedAreas::markLegendRowsDirty() const
{
    if (!mParentPlot)
        return;
    QCPPlottable::markLegendRows(mParentPlot->plotLayout(), const_cast<QCPStackedAreas*>(this));
}

void QCPStackedAreas::cycleColorsChanged()
{
    update();
    markLegendRowsDirty();
}
