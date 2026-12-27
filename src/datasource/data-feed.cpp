#include "data-feed.h"
#include "../misuse.h"

void qcp::detail::postToPlottable(const QCPDataFeed& feed, std::function<void(QCPPlottable&)> call,
                                  const std::source_location& where)
{
    if (!feed.mPlottable)
        return qcp::reportMisuse(where.function_name(), "the feed names no plottable");
    if (!feed.mChannel)
        return;
    feed.mChannel->push(
        [plottable = feed.mPlottable, call = std::move(call), where]
        {
            if (goingAway(plottable))
                return;
            // Thread-local, so opened here and not by the caller.
            const qcp::MisuseSite site(where, qcp::SeparateCall());
            call(*plottable);
        });
}

QCPDataFeed::QCPDataFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPPlottable* plottable)
        : mChannel(std::move(channel)), mPlottable(plottable)
{
}

bool QCPDataFeed::connected() const
{
    return mChannel && mChannel->isOpen();
}

QCPGraphFeed::QCPGraphFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPGraph* graph)
        : QCPDataFeed(std::move(channel), graph)
{
}

void QCPGraphFeed::addData(double key, double value) const
{
    qcp::detail::postEdit(
        *this, 1, [key, value](QCPGraph& graph) { graph.addData(key, value); },
        std::source_location::current());
}

void QCPGraphFeed::addData(double key, std::span<const double> values) const
{
    qcp::detail::postEdit(
        *this, 1,
        [key, row = std::vector<double>(values.begin(), values.end())](QCPGraph& graph)
        { graph.addData(key, std::span<const double>(row)); },
        std::source_location::current());
}

void QCPGraphFeed::removeDataBefore(double key) const
{
    qcp::detail::postEdit(
        *this, 0, [key](QCPGraph& graph) { graph.removeDataBefore(key); },
        std::source_location::current());
}

void QCPGraphFeed::removeDataAfter(double key) const
{
    qcp::detail::postEdit(
        *this, 0, [key](QCPGraph& graph) { graph.removeDataAfter(key); },
        std::source_location::current());
}

void QCPGraphFeed::removeData(double fromKey, double toKey) const
{
    qcp::detail::postEdit(
        *this, 0, [fromKey, toKey](QCPGraph& graph) { graph.removeData(fromKey, toKey); },
        std::source_location::current());
}

void QCPGraphFeed::setDataSource(std::unique_ptr<QCPDataSource> source) const
{
    setDataSource(std::shared_ptr<QCPDataSource>(std::move(source)));
}

void QCPGraphFeed::setDataSource(std::shared_ptr<QCPDataSource> source) const
{
    qcp::detail::post<QCPGraph>(
        *this,
        [source = std::move(source)](QCPGraph& graph) mutable
        { graph.setDataSource(std::move(source)); },
        std::source_location::current());
}

QCPHistogram2DFeed::QCPHistogram2DFeed(std::shared_ptr<qcp::detail::FeedChannel> channel,
                                       QCPHistogram2D* histogram)
        : QCPDataFeed(std::move(channel), histogram)
{
}

void QCPHistogram2DFeed::setDataSource(std::shared_ptr<QCPDataSource> source) const
{
    qcp::detail::post<QCPHistogram2D>(
        *this,
        [source = std::move(source)](QCPHistogram2D& histogram) mutable
        { histogram.setDataSource(std::move(source)); },
        std::source_location::current());
}

void QCPHistogram2DFeed::setDataSource(std::unique_ptr<QCPDataSource> source) const
{
    setDataSource(std::shared_ptr<QCPDataSource>(std::move(source)));
}

QCPColorMapFeed::QCPColorMapFeed(std::shared_ptr<qcp::detail::FeedChannel> channel, QCPColorMap* map)
        : QCPDataFeed(std::move(channel), map)
{
}

void QCPColorMapFeed::setData(const QCPColorMapData& cells) const
{
    qcp::detail::post<QCPColorMap>(
        *this, [cells](QCPColorMap& map) { map.setData(cells); }, std::source_location::current());
}

void QCPColorMapFeed::setDataSource(std::shared_ptr<QCPDataSource2D> source) const
{
    qcp::detail::post<QCPColorMap>(
        *this,
        [source = std::move(source)](QCPColorMap& map) mutable
        { map.setDataSource(std::move(source)); },
        std::source_location::current());
}

void QCPColorMapFeed::setDataSource(std::unique_ptr<QCPDataSource2D> source) const
{
    setDataSource(std::shared_ptr<QCPDataSource2D>(std::move(source)));
}
