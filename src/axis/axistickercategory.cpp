#include "axistickercategory.h"

#include <algorithm>
#include <cmath>

QCPAxisTickerCategory::QCPAxisTickerCategory() = default;

QCPAxisTickerCategory::QCPAxisTickerCategory(const QStringList& names) : mNames(names) { }

void QCPAxisTickerCategory::setCategories(const QStringList& names)
{
    mNames = names;
}

qsizetype QCPAxisTickerCategory::categoryIndex(const QString& name) const
{
    return mNames.indexOf(name);
}

QString QCPAxisTickerCategory::categoryName(qsizetype index) const
{
    return index >= 0 && index < mNames.size() ? mNames.at(index) : QString();
}

qsizetype QCPAxisTickerCategory::addCategory(const QString& name)
{
    const qsizetype existing = categoryIndex(name);
    if (existing >= 0)
        return existing;
    mNames.append(name);
    return mNames.size() - 1;
}

void QCPAxisTickerCategory::generate(const QCPRange& range, const QLocale&, QChar, int,
                                     QVector<double>& ticks, QVector<double>* subTicks,
                                     QVector<QString>* tickLabels)
{
    ticks.clear();
    if (subTicks)
        subTicks->clear();
    if (tickLabels)
        tickLabels->clear();
    if (mNames.isEmpty() || std::isnan(range.lower) || std::isnan(range.upper))
        return;
    const double maxIndex = double(mNames.size() - 1);
    const double firstValue = std::clamp(std::ceil(range.lower), 0.0, maxIndex);
    const double lastValue = std::clamp(std::floor(range.upper), -1.0, maxIndex);
    if (!(firstValue <= lastValue))
        return;
    const qsizetype first = qsizetype(firstValue);
    const qsizetype last = qsizetype(lastValue);
    ticks.reserve(last - first + 1);
    if (tickLabels)
        tickLabels->reserve(last - first + 1);
    for (qsizetype index = first; index <= last; ++index)
    {
        ticks.append(double(index));
        if (tickLabels)
            tickLabels->append(mNames.at(index));
    }
}
