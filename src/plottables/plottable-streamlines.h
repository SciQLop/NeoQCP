#pragma once

#include "../datasource/async-pipeline.h"
#include "../handle-fwd.h"
#include "../axis/range.h"
#include "../data-adapters.h"
#include "../datasource/datasource-2d.h"
#include "../global.h"
#include "../misuse.h"
#include "plottable.h"

#include <QPointF>
#include <memory>
#include <optional>
#include <vector>

class QCPStreamlines;

class QCP_LIB_DECL QCPStreamlines : public QCPPlottable
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPStreamlines)
    /// \cond INCLUDE_QPROPERTIES
    Q_PROPERTY(double density READ density WRITE setDensity NOTIFY densityChanged)
    /// \endcond

public:
    template <typename T>
    using OpsFor = QCPStreamlinesOps<T>;

    QCPStreamlines();
    ~QCPStreamlines() override;

    //! The field on a grid: two sources of a colour map, one for u and one for v, with the same
    //! x and y grid. Both null clears the field; mismatched shapes are misuse and change nothing.
    void setDataSource(std::shared_ptr<const QCPDataSource2D> u,
                       std::shared_ptr<const QCPDataSource2D> v);
    //! The field of \a x and \a y coordinates with \a u and \a v flat x-major over the grid,
    //! u[i * y.size() + j] at x[i], y[j].
    template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly U, QCPNumbersOnly V>
    void setData(X&& x, Y&& y, U&& u, V&& v);
    template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly U, QCPNumbersOnly V>
    QCPStreamlines(X&& x, Y&& y, U&& u, V&& v) : QCPStreamlines()
    {
        setData(std::forward<X>(x), std::forward<Y>(y), std::forward<U>(u), std::forward<V>(v));
    }

    [[nodiscard]] double density() const { return mDensity; }
    //! About 30 * density lines fit side by side along each axis. Above 0, at most 10.
    void setDensity(double density);
    //! The lines in data coordinates. A worker computes them for the screen; a call that comes
    //! before it is done computes them now. Valid until the next change or event.
    [[nodiscard]] const std::vector<std::vector<QPointF>>& lines() const;
    [[nodiscard]] qsizetype lineCount() const { return qsizetype(lines().size()); }

    [[nodiscard]] const void* dataSourceIdentity() const override { return mU.get(); }
    [[nodiscard]] quint64 dependencyRevision() const override;
    [[nodiscard]] QCPRange getKeyRange(bool& foundRange,
                                       QCP::SignDomain inSignDomain = QCP::sdBoth) const override;
    [[nodiscard]] QCPRange getValueRange(bool& foundRange, QCP::SignDomain inSignDomain = QCP::sdBoth,
                                         const QCPRange& inKeyRange = QCPRange()) const override;

signals:
    void densityChanged(double density);

protected:
    void draw(QCPDrawContext& context) const override;
    void drawLegendIcon(QCPDrawContext& icon) const override;
    [[nodiscard]] bool prepareExport() override;
    bool pipelineBusy() const override { return mPipeline.isBusy(); }
    void retireParts() override;
    void doSetPipelineScheduler(QCPPipelineScheduler* scheduler) override
    {
        if (scheduler)
            mPipeline.setScheduler(scheduler);
        else
            mPipeline.deferJobs();
    }

private:
    friend class TestStreamlines;
    using Lines = std::vector<std::vector<QPointF>>;
    struct Field
    {
        std::shared_ptr<const QCPDataSource2D> u, v;
    };
    //! Halfway along a line on screen, and the line's direction there, a unit vector in pixels.
    struct Middle
    {
        QPointF at;
        QPointF direction;
    };
    [[nodiscard]] std::optional<Middle> middleOf(const std::vector<QPointF>& line) const;
    void installTransform();
    [[nodiscard]] static Lines linesOf(const Field& field, double density);
    //! The lines that are there now, none before the first ones.
    [[nodiscard]] std::shared_ptr<const Lines> currentLines() const;

    std::shared_ptr<const QCPDataSource2D> mU;
    std::shared_ptr<const QCPDataSource2D> mV;
    double mDensity = 1.0;
    //! The result is shared once more: a recording keeps the lines it draws.
    mutable QCPAsyncPipeline<Field, std::shared_ptr<const Lines>> mPipeline;
};

template <typename T, typename Self>
class QCPStreamlinesOps
        : public QCPPlottableOps<T, qcp::OpsRet<Self, QCPStreamlinesOps<T>>>
{
    using Base = QCPPlottableOps<T, qcp::OpsRet<Self, QCPStreamlinesOps<T>>>;

public:
    using typename Base::Ret;
    using Base::Base;

    Ret setDensity(double density)
    {
        return this->apply([&](T& s) { s.setDensity(density); });
    }
};

#include "../datasource/soa-datasource-2d.h"

template <QCPNumberRange X, QCPNumberRange Y, QCPNumbersOnly U, QCPNumbersOnly V>
void QCPStreamlines::setData(X&& x, Y&& y, U&& u, V&& v)
{
    std::vector<double> xs = qcp::toDoubles(std::forward<X>(x));
    std::vector<double> ys = qcp::toDoubles(std::forward<Y>(y));
    std::vector<double> us = qcp::toDoubles(std::forward<U>(u));
    std::vector<double> vs = qcp::toDoubles(std::forward<V>(v));
    if (xs.empty() && ys.empty() && us.empty() && vs.empty())
    {
        setDataSource(nullptr, nullptr);
        return;
    }
    if (xs.empty() || ys.empty() || us.size() != xs.size() * ys.size()
        || vs.size() != xs.size() * ys.size())
    {
        qcp::reportMisuse(Q_FUNC_INFO, "u and v need one value per grid point: x.size() * y.size()");
        return;
    }
    auto uSource = std::make_shared<QCPSoADataSource2D<std::vector<double>, std::vector<double>,
                                                       std::vector<double>>>(
        xs, ys, std::move(us));
    auto vSource = std::make_shared<QCPSoADataSource2D<std::vector<double>, std::vector<double>,
                                                       std::vector<double>>>(
        std::move(xs), std::move(ys), std::move(vs));
    setDataSource(std::move(uSource), std::move(vSource));
}
