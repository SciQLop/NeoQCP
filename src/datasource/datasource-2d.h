#pragma once
#include "datasource.h" // for IndexableNumericRange concept, QCPRange
#include "global.h"              // for QCP::SignDomain

class QCPDataSource2D
{
public:
    virtual ~QCPDataSource2D() = default;

    [[nodiscard]] virtual qsizetype xSize() const = 0;
    [[nodiscard]] virtual qsizetype ySize() const = 0;
    [[nodiscard]] virtual bool yIs2D() const = 0;

    [[nodiscard]] virtual double xAt(qsizetype i) const = 0;
    [[nodiscard]] virtual double yAt(qsizetype i, qsizetype j) const = 0;
    [[nodiscard]] virtual double zAt(qsizetype i, qsizetype j) const = 0;

    [[nodiscard]] virtual QCPRange xRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const = 0;
    [[nodiscard]] virtual QCPRange yRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const = 0;
    [[nodiscard]] virtual QCPRange zRange(bool& found, qsizetype xBegin = 0, qsizetype xEnd = -1) const = 0;

    [[nodiscard]] virtual qsizetype findXBegin(double sortKey) const = 0;
    [[nodiscard]] virtual qsizetype findXEnd(double sortKey) const = 0;

    // Raw array access for hot loops (avoids virtual dispatch per element).
    // Empty by default; concrete sources override to expose raw arrays.
    [[nodiscard]] virtual const double* rawX() const { return nullptr; }
    [[nodiscard]] virtual QCPRawColumn rawY() const { return {}; }
    [[nodiscard]] virtual QCPRawColumn rawZ() const { return {}; }
};
