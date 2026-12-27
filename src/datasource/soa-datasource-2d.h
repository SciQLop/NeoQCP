#pragma once
#include "datasource-2d.h"
#include "algorithms-2d.h"
#include "keeper.h"
#include <QtGlobal>
#include <algorithm>
#include <memory>
#include <ranges>
#include <span>

template <IndexableNumericRange XC, IndexableNumericRange YC, IndexableNumericRange ZC>
class QCPSoADataSource2D final : public QCPDataSource2D
{
public:
    using X = std::ranges::range_value_t<XC>;
    using Y = std::ranges::range_value_t<YC>;
    using Z = std::ranges::range_value_t<ZC>;

    QCPSoADataSource2D(XC x, YC y, ZC z)
        requires qcp::OwnStorage<XC, YC, ZC>
        : mKeeper(qcp::unowned), mX(std::move(x)), mY(std::move(y)), mZ(std::move(z))
    {
        dropInconsistentShapes();
    }

    QCPSoADataSource2D(XC x, YC y, ZC z, bool xEdges, bool yEdges)
        requires qcp::OwnStorage<XC, YC, ZC>
        : mKeeper(qcp::unowned), mX(std::move(x)), mY(std::move(y)), mZ(std::move(z))
        , mXAreEdges(xEdges), mYAreEdges(yEdges)
    {
        dropInconsistentShapes();
    }

    QCPSoADataSource2D(XC x, YC y, ZC z, qcp::Keeper keeper)
        requires (!qcp::OwnStorage<XC, YC, ZC>)
        : mKeeper(std::move(keeper)), mX(std::move(x)), mY(std::move(y)), mZ(std::move(z))
    {
        dropInconsistentShapes();
    }

    QCPSoADataSource2D(XC x, YC y, ZC z, bool xEdges, bool yEdges, qcp::Keeper keeper)
        requires (!qcp::OwnStorage<XC, YC, ZC>)
        : mKeeper(std::move(keeper)), mX(std::move(x)), mY(std::move(y)), mZ(std::move(z))
        , mXAreEdges(xEdges), mYAreEdges(yEdges)
    {
        dropInconsistentShapes();
    }

    [[nodiscard]] const XC& x() const { return mX; }
    [[nodiscard]] const YC& y() const { return mY; }
    [[nodiscard]] const ZC& z() const { return mZ; }

    [[nodiscard]] qsizetype xSize() const override { return mXSize; }
    [[nodiscard]] qsizetype ySize() const override { return mYSize; }
    [[nodiscard]] bool yIs2D() const override { return mYIs2D; }

    [[nodiscard]] double xAt(qsizetype i) const override
    {
        if (mXAreEdges)
            return (static_cast<double>(mX[i]) + static_cast<double>(mX[i + 1])) * 0.5;
        return static_cast<double>(mX[i]);
    }

    [[nodiscard]] double yAt(qsizetype i, qsizetype j) const override
    {
        if (mYAreEdges)
            return (static_cast<double>(mY[j]) + static_cast<double>(mY[j + 1])) * 0.5;
        return mYIs2D ? static_cast<double>(mY[i * mYSize + j])
                      : static_cast<double>(mY[j]);
    }

    [[nodiscard]] double zAt(qsizetype i, qsizetype j) const override
    {
        return static_cast<double>(mZ[i * mYSize + j]);
    }

    [[nodiscard]] QCPRange xRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const override
    {
        return qcp::algo2d::xRange(mX, found, sd);
    }

    [[nodiscard]] QCPRange yRange(bool& found, QCP::SignDomain sd = QCP::sdBoth) const override
    {
        return qcp::algo2d::yRange(mY, found, sd);
    }

    [[nodiscard]] QCPRange zRange(bool& found, qsizetype xBegin = 0,
                                  qsizetype xEnd = -1) const override
    {
        return qcp::algo2d::zRange(mZ, mYSize, found, xBegin, xEnd);
    }

    [[nodiscard]] bool isImmutable() const override { return qcp::OwnStorage<XC, YC, ZC>; }

    [[nodiscard]] qsizetype findXBegin(double sortKey) const override
    {
        if (!mXAreEdges)
            return qcp::algo2d::findXBegin(mX, sortKey);
        const auto it = std::lower_bound(
            std::ranges::begin(mX), std::ranges::end(mX), sortKey,
            [](const auto& value, double key) { return static_cast<double>(value) < key; });
        qsizetype index = static_cast<qsizetype>(it - std::ranges::begin(mX));
        if (index > 0)
            --index;
        return std::min(index, mXSize);
    }

    [[nodiscard]] qsizetype findXEnd(double sortKey) const override
    {
        if (!mXAreEdges)
            return qcp::algo2d::findXEnd(mX, sortKey);
        const auto it = std::upper_bound(std::ranges::begin(mX), std::ranges::end(mX), sortKey,
                                         [](double key, const auto& value)
                                         { return key < static_cast<double>(value); });
        qsizetype index = static_cast<qsizetype>(it - std::ranges::begin(mX));
        if (index < static_cast<qsizetype>(std::ranges::size(mX)))
            ++index;
        return std::min(index, mXSize);
    }

    [[nodiscard]] const double* rawX() const override
    {
        if (!mXAreEdges && std::is_same_v<X, double> && ContiguousNumericRange<XC>)
            return std::ranges::data(mX);
        return nullptr;
    }

    [[nodiscard]] QCPRawColumn rawY() const override
    {
        if (!mYAreEdges && ContiguousNumericRange<YC>)
            return QCPRawColumn::of(std::ranges::data(mY));
        return {};
    }

    [[nodiscard]] QCPRawColumn rawZ() const override
    {
        if constexpr (ContiguousNumericRange<ZC>)
            return QCPRawColumn::of(std::ranges::data(mZ));
        else
            return {};
    }

    [[nodiscard]] bool hasXEdges() const override { return mXAreEdges && mXSize > 0; }
    [[nodiscard]] double xEdge(qsizetype edge) const override
    {
        return static_cast<double>(mX[edge]);
    }
    [[nodiscard]] bool hasYEdges() const override { return mYAreEdges && mYSize > 0; }
    [[nodiscard]] double yEdge(qsizetype, qsizetype edge) const override
    {
        return static_cast<double>(mY[edge]);
    }

private:
    void dropInconsistentShapes()
    {
        const auto rawX = static_cast<qsizetype>(std::ranges::size(mX));
        const auto rawY = static_cast<qsizetype>(std::ranges::size(mY));
        const qsizetype nz = static_cast<qsizetype>(std::ranges::size(mZ));
        const qsizetype nx = mXAreEdges ? rawX - (rawX > 0 ? 1 : 0) : rawX;
        qsizetype rows = 0;
        bool yIs2D = false;
        bool valid = false;
        if (nx > 0 && nz > 0)
        {
            if (mYAreEdges)
            {
                const qsizetype cells = rawY - (rawY > 0 ? 1 : 0);
                valid = rawY >= 2 && cells > 0 && nz == nx * cells;
                rows = cells;
            }
            else if (rawY > 0 && nz % nx == 0)
            {
                rows = static_cast<qsizetype>(nz / nx);
                valid = rawY == rows || rawY == static_cast<qsizetype>(nz);
                yIs2D = rawY == static_cast<qsizetype>(nz);
            }
        }
        if (valid)
        {
            mXSize = nx;
            mYSize = rows;
            mYIs2D = yIs2D;
        }
        else
        {
            if (rawX != 0 || rawY != 0 || nz != 0)
                qWarning("QCPSoADataSource2D: inconsistent shapes (nx=%zu, ny=%zu, nz=%zu) — dropping data",
                         static_cast<std::size_t>(rawX), static_cast<std::size_t>(rawY),
                         static_cast<std::size_t>(nz));
            mX = {};
            mY = {};
            mZ = {};
            mXSize = 0;
            mYSize = 0;
            mYIs2D = false;
        }
    }

    qcp::Keeper mKeeper;
    XC mX;
    YC mY;
    ZC mZ;
    qsizetype mXSize = 0;
    qsizetype mYSize = 0;
    bool mYIs2D = false;
    bool mXAreEdges = false;
    bool mYAreEdges = false;
};
