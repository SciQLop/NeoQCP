#pragma once
#include "algorithms-2d.h"
#include "colormap-data.h"
#include "datasource-2d.h"

#include <utility>
#include <vector>

//! The cells of a QCPColorMapData as a source: column i and row j lie where cellToCoord(i, j) puts
//! them. The cells are shared, so later edits of the grid it was made from do not reach it.
class QCPGridSource2D final : public QCPDataSource2D
{
public:
    //! Bins side by side, all as wide on \a keyScale and as high on \a valueScale: the ranges of \a cells
    //! are their outer edges, and each bin lies at its centre.
    QCPGridSource2D(QCPColorMapData cells, const QCPScale& keyScale, const QCPScale& valueScale)
        : mCells(std::move(cells))
        , mX(centresOf(mCells.keyRange(), mCells.keySize(), keyScale))
        , mY(centresOf(mCells.valueRange(), mCells.valueSize(), valueScale))
    {
    }

    explicit QCPGridSource2D(QCPColorMapData cells)
        : mCells(std::move(cells)), mX(mCells.keySize()), mY(mCells.valueSize())
    {
        for (int i = 0; i < mCells.keySize(); ++i)
            mX[static_cast<std::size_t>(i)] = mCells.cellToCoord(QCP::CellIndex { int(i), 0 }).x;
        for (int j = 0; j < mCells.valueSize(); ++j)
            mY[static_cast<std::size_t>(j)] = mCells.cellToCoord(QCP::CellIndex { 0, int(j) }).y;
    }

    [[nodiscard]] const QCPColorMapData& cells() const { return mCells; }

    [[nodiscard]] qsizetype xSize() const override { return mCells.keySize(); }
    [[nodiscard]] qsizetype ySize() const override { return mCells.valueSize(); }
    [[nodiscard]] bool yIs2D() const override { return false; }

    [[nodiscard]] double xAt(qsizetype i) const override { return mX[static_cast<std::size_t>(i)]; }
    [[nodiscard]] double yAt(qsizetype, qsizetype j) const override
    {
        return mY[static_cast<std::size_t>(j)];
    }
    [[nodiscard]] double zAt(qsizetype i, qsizetype j) const override
    {
        return mCells.rawData()[j * mCells.keySize() + i];
    }

    [[nodiscard]] QCPRange xRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const override
    {
        return qcp::algo2d::xRange(endsOf(mX, mCells.keyRange()), found, sd);
    }
    [[nodiscard]] QCPRange yRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const override
    {
        return qcp::algo2d::yRange(endsOf(mY, mCells.valueRange()), found, sd);
    }
    [[nodiscard]] QCPRange zRange(bool& found, qsizetype xBegin = 0,
                                  qsizetype xEnd = -1) const override
    {
        return qcp::algo2d::zRangeOfRows(mCells.rawData(), xSize(), ySize(), found, xBegin, xEnd);
    }

    [[nodiscard]] bool isImmutable() const override { return true; }

    [[nodiscard]] qsizetype findXBegin(double sortKey) const override
    {
        return qcp::algo2d::findXBegin(mX, sortKey);
    }
    [[nodiscard]] qsizetype findXEnd(double sortKey) const override
    {
        return qcp::algo2d::findXEnd(mX, sortKey);
    }

    [[nodiscard]] const double* rawX() const override { return mX.data(); }
    [[nodiscard]] QCPRawColumn rawY() const override { return QCPRawColumn::of(mY.data()); }
    [[nodiscard]] const double* rawZRows() const override { return mCells.rawData(); }
    [[nodiscard]] const unsigned char* rawAlphaRows() const override { return mCells.rawAlpha(); }

    [[nodiscard]] QCPRange loneColumn() const override { return mCells.keyRange(); }
    [[nodiscard]] QCPRange loneRow() const override { return mCells.valueRange(); }

private:
    [[nodiscard]] static std::vector<double> centresOf(const QCPRange& edges, int bins, const QCPScale& scale)
    {
        const double lower = scale.toScale(edges.lower), upper = scale.toScale(edges.upper);
        std::vector<double> centres(static_cast<std::size_t>(bins));
        for (int i = 0; i < bins; ++i)
            centres[static_cast<std::size_t>(i)] = scale.fromScale(lower + (i + 0.5) / bins * (upper - lower));
        return centres;
    }

    //! A lone cell covers its whole range, so a fit takes the range and not the centre.
    [[nodiscard]] static std::vector<double> endsOf(const std::vector<double>& centres, const QCPRange& range)
    {
        return centres.size() == 1 ? std::vector<double> { range.lower, range.upper } : centres;
    }

    QCPColorMapData mCells;
    std::vector<double> mX;
    std::vector<double> mY;
};
