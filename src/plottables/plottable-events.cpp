#include "plottable-events.h"

#include "../axis/axis.h"
#include "../misuse.h"
#include "../painting/draw-context.h"
#include "../painting/painter.h"
#include "../selection.h"
#include "../signal-delivery.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

QCPEventsData::QCPEventsData() : key(0), line(0) { }

QCPEventsData::QCPEventsData(double key, double line) : key(key), line(line) { }

QCPEvents::QCPEvents() : QCPPlottable1D<QCPEventsData>() { }

QCPEvents::~QCPEvents()
{
    beginTeardown(this);
    closeFeed();
}

QCPRowsFeed<QCPEvents> QCPEvents::feed()
{
    QCP_CHECK_ON_OBJECT_THREAD_OR_RETURN(*this, { });
    return { feedChannel(), this };
}

void QCPEvents::setLength(double length)
{
    const QCPEmissionScope scope;
    if (mLength == length)
        return;
    mLength = length;
    update();
    qcpEmit(this, mParentPlot, &QCPEvents::lengthChanged, mLength);
}

void QCPEvents::setData(const QVector<double>& keys, const QVector<double>& lines, bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, lines), "keys and lines have different sizes");
    setColumns(keys, { lines }, alreadySorted);
}

void QCPEvents::addData(const QVector<double>& keys, const QVector<double>& lines, bool alreadySorted)
{
    QCP_CHECK_OR_RETURN(qcp::sameSize(keys, lines), "keys and lines have different sizes");
    addColumns(keys, { lines }, alreadySorted);
}

void QCPEvents::addData(double key, double line)
{
    addRow(QCPEventsData(key, line));
}

QCPRange QCPEvents::dataValueRange(qsizetype index) const
{
    if (index < 0 || index >= dataCount())
        return QCPRange();
    const QCPEventsData row = at(index);
    const double low = std::min(row.line, row.line + mLength);
    const double high = std::max(row.line, row.line + mLength);
    return QCPRange(low, high);
}

QCPDataSelection QCPEvents::selectTestRect(const QRectF& rect, bool onlySelectable) const
{
    QCPDataSelection result;
    if ((onlySelectable && mSelectable == QCP::stNone) || !hasRows() || !keyAxisRaw() || !valueAxisRaw())
        return result;
    double key1, value1, key2, value2;
    pixelsToCoords(rect.topLeft(), key1, value1);
    pixelsToCoords(rect.bottomRight(), key2, value2);
    const QCPRange keyRange(key1, key2);
    const QCPRange valueRange(value1, value2);
    const Rows rows = currentRows();
    for (auto it = rows.findBegin(keyRange.lower, false); it != rows.findEnd(keyRange.upper, false);
         ++it)
    {
        const QCPEventsData row = *it;
        if (!std::isfinite(row.line) || !keyRange.contains(row.key))
            continue;
        const double low = std::min(row.line, row.line + mLength);
        const double high = std::max(row.line, row.line + mLength);
        if (high >= valueRange.lower && low <= valueRange.upper)
            result.addDataRange(QCPDataRange(it.index(), it.index() + 1), false);
    }
    result.simplify();
    return result;
}

QCPRange QCPEvents::getKeyRange(bool& foundRange, QCP::SignDomain inSignDomain) const
{
    return currentRows().keyRange(foundRange, inSignDomain);
}

QCPRange QCPEvents::getValueRange(bool& foundRange, QCP::SignDomain inSignDomain,
                                  const QCPRange& inKeyRange) const
{
    foundRange = false;
    const Rows rows = currentRows();
    if (rows.isEmpty())
        return QCPRange();
    const bool restricted = inKeyRange != QCPRange();
    const auto begin = restricted ? rows.findBegin(inKeyRange.lower, false) : rows.begin();
    const auto end = restricted ? rows.findEnd(inKeyRange.upper, false) : rows.end();
    double lower = 0, upper = 0;
    bool found = false;
    for (auto it = begin; it != end; ++it)
    {
        const QCPEventsData row = *it;
        if (!std::isfinite(row.line)
            || (restricted && !inKeyRange.contains(row.key))
            || (!std::isfinite(row.line + mLength)))
            continue;
        double low = std::min(row.line, row.line + mLength);
        double high = std::max(row.line, row.line + mLength);
        if (inSignDomain == QCP::sdPositive)
        {
            if (high <= 0)
                continue;
            low = std::max(low, 0.0);
        }
        else if (inSignDomain == QCP::sdNegative)
        {
            if (low >= 0)
                continue;
            high = std::min(high, 0.0);
        }
        if (!found)
        {
            lower = low;
            upper = high;
            found = true;
        }
        else
        {
            lower = std::min(lower, low);
            upper = std::max(upper, high);
        }
    }
    foundRange = found;
    return found ? QCPRange(lower, upper) : QCPRange();
}

void QCPEvents::draw(QCPDrawContext& context) const
{
    if (!hasRows() || !keyAxisRaw() || !valueAxisRaw())
        return;
    const Rows rows = currentRows();
    const QCPKeyWindow window = context.keyWindow();
    const bool binned = window.keys.size() > 0.0 && window.pixelsPerScale > 0.0;
    const QCPScale scale = binned ? window.scale : QCPScale::linear();
    const double windowLow = binned ? scale.toScale(window.keys.lower) : 0.0;
    auto begin = rows.begin();
    auto end = rows.end();
    if (binned)
    {
        begin = rows.findBegin(window.keys.lower, false);
        end = rows.findEnd(window.keys.upper, false);
    }
    const auto drawPass = [&](bool selectedPass)
    {
        std::unordered_map<double, qint64> lastColumn;
        for (auto it = begin; it != end; ++it)
        {
            const QCPEventsData row = *it;
            if (!std::isfinite(row.key) || !std::isfinite(row.line))
                continue;
            const bool selectedRow = selected() && selection().contains(it.index());
            if (selectedRow != selectedPass)
                continue;
            if (binned)
            {
                const double position = scale.toScale(row.key);
                if (!std::isfinite(position))
                    continue;
                const double column = (position - windowLow) * window.pixelsPerScale;
                if (column < -1.0)
                    continue;
                const qint64 bucket = qint64(std::floor(column));
                const auto found = lastColumn.find(row.line);
                if (found != lastColumn.end() && found->second == bucket)
                    continue;
                lastColumn[row.line] = bucket;
            }
            const QPen pen = selectedPass && mSelectionDecorator
                ? mSelectionDecorator->pen()
                : mPen;
            context.setDataIndex(it.index());
            context.line(QCP::Data { row.key, row.line },
                         QCP::Data { row.key, row.line + mLength }, pen);
        }
    };
    drawPass(false);
    drawPass(true);
    context.setDataIndex(-1);
}

void QCPEvents::drawLegendIcon(QCPDrawContext& icon) const
{
    for (double x : { 0.2, 0.5, 0.8 })
        icon.line(QCP::AxisRatio { x, 0.25 }, QCP::AxisRatio { x, 0.75 }, mPen);
}
