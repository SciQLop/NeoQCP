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
            plottable->runFeedCall(call);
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

void QCPGraphFeed::setData(const QVector<double>& keys, const QVector<double>& values,
                           bool alreadySorted) const
{
    setData(std::vector<double>(keys.begin(), keys.end()),
            std::vector<double>(values.begin(), values.end()), alreadySorted);
}

void QCPGraphFeed::setData(std::vector<double> keys, std::vector<double> values,
                           bool alreadySorted) const
{
    qcp::detail::post<QCPGraph>(
        *this,
        [keys = std::move(keys), values = std::move(values), alreadySorted](QCPGraph& graph) mutable
        { graph.setData(std::move(keys), std::move(values), alreadySorted); },
        std::source_location::current());
}

void QCPGraphFeed::setData(std::initializer_list<double> keys, std::initializer_list<double> values,
                           bool alreadySorted) const
{
    setData(std::vector<double>(keys), std::vector<double>(values), alreadySorted);
}

void QCPGraphFeed::addData(const QVector<double>& keys, const QVector<double>& values,
                           bool alreadySorted) const
{
    qcp::detail::postAppend(
        *this, keys.size(),
        [keys = qcp::detail::owned(keys), values = qcp::detail::owned(values),
         alreadySorted](QCPGraph& graph) { graph.addData(keys, values, alreadySorted); },
        std::source_location::current());
}

void QCPGraphFeed::addData(double key, double value) const
{
    qcp::detail::postAppend(
        *this, 1, [key, value](QCPGraph& graph) { graph.addData(key, value); },
        std::source_location::current());
}

void QCPGraphFeed::addData(const QVector<double>& keys, std::vector<QVector<double>> columns,
                           bool alreadySorted) const
{
    qcp::detail::postAppend(
        *this, keys.size(),
        [keys = qcp::detail::owned(keys),
         columns = qcp::detail::ownedColumns(std::move(columns)),
         alreadySorted](QCPGraph& graph) mutable
        { graph.addData(keys, std::move(columns), alreadySorted); },
        std::source_location::current());
}

void QCPGraphFeed::addData(double key, std::span<const double> values) const
{
    qcp::detail::postAppend(
        *this, 1,
        [key, row = std::vector<double>(values.begin(), values.end())](QCPGraph& graph)
        { graph.addData(key, std::span<const double>(row)); },
        std::source_location::current());
}

void QCPGraphFeed::removeDataBefore(double key) const
{
    qcp::detail::post<QCPGraph>(
        *this, [key](QCPGraph& graph) { graph.removeDataBefore(key); },
        std::source_location::current());
}

void QCPGraphFeed::removeDataAfter(double key) const
{
    qcp::detail::post<QCPGraph>(
        *this, [key](QCPGraph& graph) { graph.removeDataAfter(key); },
        std::source_location::current());
}

void QCPGraphFeed::removeData(double fromKey, double toKey) const
{
    qcp::detail::post<QCPGraph>(
        *this, [fromKey, toKey](QCPGraph& graph) { graph.removeData(fromKey, toKey); },
        std::source_location::current());
}

void QCPGraphFeed::setDataSource(std::unique_ptr<QCPMultiDataSource> source) const
{
    setDataSource(std::shared_ptr<QCPMultiDataSource>(std::move(source)));
}

void QCPGraphFeed::setDataSource(std::shared_ptr<QCPMultiDataSource> source) const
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
