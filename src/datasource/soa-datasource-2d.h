#pragma once
#include "datasource-2d.h"
#include "algorithms-2d.h"
#include "keeper.h"
#include <QtGlobal>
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

    QCPSoADataSource2D(XC x, YC y, ZC z, qcp::Keeper keeper)
        requires (!qcp::OwnStorage<XC, YC, ZC>)
        : mKeeper(std::move(keeper)), mX(std::move(x)), mY(std::move(y)), mZ(std::move(z))
    {
        dropInconsistentShapes();
    }

    [[nodiscard]] const XC& x() const { return mX; }
    [[nodiscard]] const YC& y() const { return mY; }
    [[nodiscard]] const ZC& z() const { return mZ; }

    [[nodiscard]] qsizetype xSize() const override
    {
        return static_cast<qsizetype>(std::ranges::size(mX));
    }
    [[nodiscard]] qsizetype ySize() const override { return mYSize; }
    [[nodiscard]] bool yIs2D() const override { return mYIs2D; }

    [[nodiscard]] double xAt(qsizetype i) const override { return static_cast<double>(mX[i]); }

    [[nodiscard]] double yAt(qsizetype i, qsizetype j) const override
    {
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

    [[nodiscard]] qsizetype findXBegin(double sortKey) const override
    {
        return qcp::algo2d::findXBegin(mX, sortKey);
    }

    [[nodiscard]] qsizetype findXEnd(double sortKey) const override
    {
        return qcp::algo2d::findXEnd(mX, sortKey);
    }

    [[nodiscard]] const double* rawX() const override
    {
        if constexpr (std::is_same_v<X, double> && ContiguousNumericRange<XC>)
            return std::ranges::data(mX);
        else
            return nullptr;
    }

    [[nodiscard]] QCPRawColumn rawY() const override
    {
        if constexpr (ContiguousNumericRange<YC>)
            return QCPRawColumn::of(std::ranges::data(mY));
        else
            return {};
    }

    [[nodiscard]] QCPRawColumn rawZ() const override
    {
        if constexpr (ContiguousNumericRange<ZC>)
            return QCPRawColumn::of(std::ranges::data(mZ));
        else
            return {};
    }

private:
    void dropInconsistentShapes()
    {
        const auto nx = std::ranges::size(mX);
        const auto ny = std::ranges::size(mY);
        const auto nz = std::ranges::size(mZ);
        // Shape lies from callers must degrade to an empty source, not become
        // OOB reads (release) or aborts (debug) — this is a public entry point.
        const bool valid = nx > 0 && nz > 0 && nz % nx == 0
            && (ny == nz || ny == nz / nx);
        if (valid)
        {
            mYSize = static_cast<qsizetype>(nz / nx);
            mYIs2D = (ny == nz);
        }
        else
        {
            if (nx != 0 || ny != 0 || nz != 0)
                qWarning("QCPSoADataSource2D: inconsistent shapes (nx=%zu, ny=%zu, nz=%zu) — dropping data",
                         static_cast<std::size_t>(nx), static_cast<std::size_t>(ny),
                         static_cast<std::size_t>(nz));
            mX = {};
            mY = {};
            mZ = {};
            mYSize = 0;
            mYIs2D = false;
        }
    }

    qcp::Keeper mKeeper;
    XC mX;
    YC mY;
    ZC mZ;
    qsizetype mYSize = 0;
    bool mYIs2D = false;
};
