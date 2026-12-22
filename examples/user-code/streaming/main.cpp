// A worker thread feeds a graph: 100 rows of a noisy sine every 20 ms, the last 10 seconds kept.

#include <qcustomplot.h>

#include <QApplication>
#include <QThread>

#include <cmath>
#include <memory>
#include <numbers>
#include <random>

namespace
{
constexpr int rowsPerBatch = 100;
constexpr double keyStep = 0.0002; // in seconds: a batch every 20 ms runs at about real time
constexpr double keptSeconds = 10;

// The worker's loop. It ends once the plot is deleted: the feed is then no longer connected.
void stream(const QCPGraphFeed& feed)
{
    std::mt19937 rng(1);
    std::normal_distribution<double> noise(0.0, 0.1);
    for (qint64 row = 0; feed.connected();)
    {
        QVector<double> keys(rowsPerBatch), values(rowsPerBatch);
        for (int i = 0; i < rowsPerBatch; ++i, ++row)
        {
            keys[i] = row * keyStep;
            values[i] = std::sin(std::numbers::pi * keys[i]) + noise(rng);
        }
        feed.addData(keys, values, true); // queued: the plot's thread runs it later
        feed.removeDataBefore(keys.last() - keptSeconds);
        QThread::msleep(20); // without a pause the queue grows without end
    }
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    std::unique_ptr<QThread> worker;
    int status = 0;
    {
        QCustomPlot plot;
        plot.resize(640, 480);
        auto graph = plot.add<QCPGraph>();
        auto ax = plot.axisRect();
        ax->xAxis()->setLabel("Time (s)");
        ax->yAxis()->setRange(-1.5, 1.5);
        QObject::connect(graph, &QCPGraph::dataCommitted, &plot, [graph] { graph->rescaleKeyAxis(); });

        worker.reset(QThread::create(stream, graph->feed())); // feed() on the GUI thread
        worker->start();
        plot.show();
        status = app.exec();
    } // the plot is destroyed here, which ends the worker's loop
    worker->wait(); // only now: while the plot lives, the worker does not stop
    return status;
}
