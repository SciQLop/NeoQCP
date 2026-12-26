#pragma once
#include "../handle-fwd.h"
#include "datasource.h"

/*!
  The data source a plottable shows: its rows, columns and key gaps. A part handle of the \a Owner that
  holds it, so a source read after the plottable is gone reports one misuse instead of a crash.
*/
template <typename Owner, typename Part>
class QCPDataSourceOps : public QCPPartHandle<Owner, Part>
{
public:
    using Base = QCPPartHandle<Owner, Part>;
    using Base::Base;

    [[nodiscard]] int columnCount() const
    {
        return this->read(0, [](const Part& source) { return source.columnCount(); });
    }

    [[nodiscard]] qsizetype size() const
    {
        return this->read(qsizetype{0}, [](const Part& source) { return source.size(); });
    }

    [[nodiscard]] bool empty() const
    {
        return this->read(true, [](const Part& source) { return source.empty(); });
    }

    [[nodiscard]] double keyAt(qsizetype i) const
    {
        return this->read(0.0, [&](const Part& source) { return source.keyAt(i); });
    }

    [[nodiscard]] QCPRange keyRange(bool& found,
                                    QCP::SignDomain sd = QCP::sdBoth) const
    {
        found = false;
        return this->read(QCPRange(), [&](const Part& source) { return source.keyRange(found, sd); });
    }

    [[nodiscard]] double valueAt(int column, qsizetype i) const
    {
        return this->read(0.0, [&](const Part& source) { return source.valueAt(column, i); });
    }

    [[nodiscard]] QCPRange valueRange(int column, bool& found, QCP::SignDomain sd = QCP::sdBoth,
                                      const QCPRange& inKeyRange = QCPRange()) const
    {
        found = false;
        return this->read(QCPRange(), [&](const Part& source) {
            return source.valueRange(column, found, sd, inKeyRange);
        });
    }

    [[nodiscard]] qsizetype findBegin(double sortKey, bool expandedRange = true) const
    {
        return this->read(qsizetype{ -1 }, [&](const Part& source) {
            return source.findBegin(sortKey, expandedRange);
        });
    }

    [[nodiscard]] qsizetype findEnd(double sortKey, bool expandedRange = true) const
    {
        return this->read(qsizetype{ -1 }, [&](const Part& source) {
            return source.findEnd(sortKey, expandedRange);
        });
    }

    [[nodiscard]] double gapThreshold() const
    {
        return this->read(0.0, [](const Part& source) { return source.gapThreshold(); });
    }

    QCPDataSourceOps& setGapThreshold(double threshold)
    {
        this->change([&](Part& source) { source.setGapThreshold(threshold); });
        return *this;
    }
};
