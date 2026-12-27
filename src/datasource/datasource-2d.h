#pragma once
#include "numeric-ranges.h"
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
    //! For z kept row by row instead: the value of column i, row j is at j * xSize() + i.
    [[nodiscard]] virtual const double* rawZRows() const { return nullptr; }
    //! The alpha of the cells, in the order of rawZRows(). Null when all are opaque.
    [[nodiscard]] virtual const unsigned char* rawAlphaRows() const { return nullptr; }

    //! Whether nobody can change the values once the source is made. What was read of them is then kept:
    //! say so only for numbers the source owns, and not for a view of memory that is written to.
    [[nodiscard]] virtual bool isImmutable() const { return false; }

    //! What the column covers when there is only one, which has no neighbour to tell its width.
    //! Empty when the source does not know: that column is not drawn.
    [[nodiscard]] virtual QCPRange loneColumn() const { return {}; }
    //! The same for a single row.
    [[nodiscard]] virtual QCPRange loneRow() const { return {}; }

    //! True when xAt() are cell centres and xEdge(0..xSize()) the cells' explicit edges.
    [[nodiscard]] virtual bool hasXEdges() const { return false; }
    [[nodiscard]] virtual double xEdge(qsizetype edge) const
    {
        Q_UNUSED(edge);
        return 0.0;
    }
    //! True when yAt() are cell centres and yEdge(column, 0..ySize()) the cells' explicit edges.
    [[nodiscard]] virtual bool hasYEdges() const { return false; }
    [[nodiscard]] virtual double yEdge(qsizetype column, qsizetype edge) const
    {
        Q_UNUSED(column);
        Q_UNUSED(edge);
        return 0.0;
    }
};
