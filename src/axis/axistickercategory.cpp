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
    const qsizetype first = std::max<qsizetype>(0, qsizetype(std::ceil(range.lower)));
    const qsizetype last = std::min<qsizetype>(mNames.size() - 1, qsizetype(std::floor(range.upper)));
    if (first > last)
        return;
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
