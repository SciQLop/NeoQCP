#include "test-events.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "qcustomplot.h"

#include <painting/draw-commands.h>

#include <QCoreApplication>
#include <cmath>
#include <limits>
#include <variant>
#include <vector>

using qcp::detail::Internals;

namespace
{
QCPHandle<QCPEvents> eventSample(QCPAxisRect* rect)
{
    return rect->events(std::vector<std::vector<double>> { { 0.2, 0.5 }, { 0.3 } },
                        { .offsets = { 0.0, 2.0 }, .length = 0.8, .name = QStringLiteral("bursts") });
}
} // namespace

void TestEvents::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setRange(-1, 3);
}

void TestEvents::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mEvents = nullptr;
}

void TestEvents::recordedTicksStandOnTheirLines()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    mPlot->replot();
    int ticks = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mEvents->mCore).commands)
        if (const auto* line = std::get_if<qcp::LineCmd>(&command))
        {
            ++ticks;
            const auto* a = std::get_if<QCP::Data>(&line->a);
            const auto* b = std::get_if<QCP::Data>(&line->b);
            QVERIFY(a && b);
            QCOMPARE(a->x, b->x);
            QCOMPARE(b->y - a->y, 0.8);
            QCOMPARE(line->pen.color(), mEvents->pen().color());
        }
    QCOMPARE(ticks, 3);
}

void TestEvents::clickSelectsTheEventRow()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    mPlot->setInteractions(QCP::iSelectPlottables);
    mPlot->replot();
    const QPointF pixel = mEvents->coordsToPixels(0.2, 0.4);
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, pixel.toPoint());
    QVERIFY(mEvents->selected());
    QVERIFY(mEvents->selection().contains(0));
}

void TestEvents::rectangleSelectsRowsInTheRect()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    mPlot->replot();
    const QPointF topLeft = mEvents->coordsToPixels(0.25, 2.5);
    const QPointF bottomRight = mEvents->coordsToPixels(0.6, -0.5);
    const QCPDataSelection selection
        = mEvents->interface1D()->selectTestRect(QRectF(topLeft, bottomRight), false);
    QVERIFY(selection.contains(1));
    QVERIFY(selection.contains(2));
    QVERIFY(!selection.contains(0));
}

void TestEvents::rangesCoverTheTicks()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    bool found = false;
    QCOMPARE(mEvents->getKeyRange(found), QCPRange(0.2, 0.5));
    QVERIFY(found);
    const QCPRange values = mEvents->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(values.lower, 0.0);
    QCOMPARE(values.upper, 2.8);
}

void TestEvents::nanLineIsIgnored()
{
    mEvents = mPlot->axisRect()
                   ->events(std::vector<std::vector<double>> { { 0.2, 0.4 }, { 0.3 } }, { .length = 0.5 })
                   .get();
    QVERIFY(mEvents);
    mEvents->setData(QVector<double> { 0.2, 0.4, 0.3 }, QVector<double> { std::nan(""), std::nan(""), 0.0 });
    bool found = false;
    QCOMPARE(mEvents->getValueRange(found), QCPRange(0.0, 0.5));
    QVERIFY(found);
    mPlot->replot();
}

void TestEvents::emptyDataHasNoRange()
{
    mEvents = mPlot->axisRect()->events(std::vector<std::vector<double>> { }).get();
    QVERIFY(mEvents);
    bool found = true;
    (void)mEvents->getKeyRange(found);
    QVERIFY(!found);
    found = true;
    (void)mEvents->getValueRange(found);
    QVERIFY(!found);
}

void TestEvents::oneEventHasItsTickRange()
{
    mEvents = mPlot->axisRect()
                   ->events(std::vector<double> { 1.0 }, { .offsets = { 2.0 }, .length = 0.5 })
                   .get();
    QVERIFY(mEvents);
    bool found = false;
    QCOMPARE(mEvents->getKeyRange(found), QCPRange(1, 1));
    QVERIFY(found);
    QCOMPARE(mEvents->getValueRange(found), QCPRange(2.0, 2.5));
    QVERIFY(found);
    mPlot->replot();
}

void TestEvents::logKeyAxisRangeStaysPositive()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(0.1, 10);
    mEvents = mPlot->axisRect()
                   ->events(std::vector<double> { 0.2, 5.0 }, { .length = 0.5 })
                   .get();
    QVERIFY(mEvents);
    bool found = false;
    const QCPRange keys = mEvents->getKeyRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(keys.lower > 0.0);
    mPlot->replot();
}

void TestEvents::legendHasARow()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    QCPLegend* legend = mPlot->legend.get();
    bool found = false;
    for (int i = 0; i < legend->itemCount(); ++i)
        if (auto* item = qobject_cast<QCPPlottableLegendItem*>(legend->item(i));
            item && item->plottable().get() == mEvents)
            found = true;
    QVERIFY(found);
}

void TestEvents::feedReplacesRows()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    const QCPEventsFeed feed = mEvents->feed();
    feed.setData(std::vector<double> { 0.1, 0.9 }, std::vector<double> { 1.0, 1.0 });
    QCOMPARE(mEvents->dataCount(), 3);
    QCoreApplication::processEvents();
    QCOMPARE(mEvents->dataCount(), 2);
    QCOMPARE(mEvents->at(1).key, 0.9);
}

void TestEvents::setDataReplacesRows()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    mEvents->setData(std::vector<double> { 0.1, 0.9 }, std::vector<double> { 1.0, 2.0 });
    QCOMPARE(mEvents->dataCount(), 2);
    QCOMPARE(mEvents->at(0).key, 0.1);
    QCOMPARE(mEvents->at(1).line, 2.0);
}

void TestEvents::aPanKeepsTheRecording()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    mPlot->replot();
    mPlot->replot();
    const int recorded = mEvents->mCore.recordingCount();
    mPlot->xAxis->setRange(0.05, 1.05);
    mPlot->replot();
    QCOMPARE(mEvents->mCore.recordingCount(), recorded);
}

void TestEvents::aZoomRecordsAgain()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    mPlot->replot();
    mPlot->replot();
    const int recorded = mEvents->mCore.recordingCount();
    mPlot->xAxis->setRange(0.0, 0.5);
    mPlot->replot();
    QVERIFY(mEvents->mCore.recordingCount() > recorded);
}

void TestEvents::manyEventsCostThePlotWidth()
{
    std::vector<double> times;
    times.reserve(50000);
    for (int i = 0; i < 50000; ++i)
        times.push_back(double(i) / 50000.0);
    const auto events = mPlot->axisRect()->events(times);
    QVERIFY(events);
    mEvents = events.get();
    mPlot->replot();
    const int width = mPlot->xAxis->axisRect()->width();
    QVERIFY(Internals::recordedCommandCount(mEvents->mCore) > 0);
    QVERIFY(Internals::recordedCommandCount(mEvents->mCore) <= 4 * width + 4);
}

void TestEvents::selectedEventUsesTheSelectionDecorator()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    mEvents->selectionDecorator()->setPen(QPen(Qt::red, 3.0));
    mEvents->setSelection(QCPDataSelection(QCPDataRange(0, 1)));
    mPlot->replot();
    int selectedTicks = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mEvents->mCore).commands)
        if (const auto* line = std::get_if<qcp::LineCmd>(&command))
        {
            const auto* a = std::get_if<QCP::Data>(&line->a);
            QVERIFY(a);
            if (a->x == 0.2)
            {
                ++selectedTicks;
                QCOMPARE(line->pen.color(), QColor(Qt::red));
                QCOMPARE(line->pen.width(), 3.0);
            }
        }
    QCOMPARE(selectedTicks, 1);
}

void TestEvents::selectedEventSharesItsPixelWithAnUnselectedOne()
{
    mEvents = mPlot->axisRect()
                  ->events(std::vector<double> { 0.2, 0.201 },
                           { .offsets = { 0.0 }, .length = 0.8 })
                  .get();
    QVERIFY(mEvents);
    mEvents->selectionDecorator()->setPen(QPen(Qt::red, 3.0));
    mEvents->setSelection(QCPDataSelection(QCPDataRange(1, 2)));
    mPlot->replot();
    std::vector<QPen> pens;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mEvents->mCore).commands)
        if (const auto* line = std::get_if<qcp::LineCmd>(&command))
            pens.push_back(line->pen);
    QCOMPARE(pens.size(), std::size_t(2));
    QCOMPARE(pens[0].color(), mEvents->pen().color());
    QCOMPARE(pens[1].color(), QColor(Qt::red));
}

void TestEvents::mismatchedOffsetsAreRefusedAndAddNothing()
{
    const test_misuse::Scoped misuse;
    const int before = mPlot->plottableCount();
    const auto events = mPlot->axisRect()->events(
        std::vector<std::vector<double>> { { 0.2 }, { 0.3 } }, { .offsets = { 0.0 } });
    QVERIFY(!events);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mPlot->plottableCount(), before);
}

void TestEvents::mismatchedDataIsRefusedAndChangesNothing()
{
    const auto events = eventSample(mPlot->axisRect());
    QVERIFY(events);
    mEvents = events.get();
    const test_misuse::Scoped misuse;
    mEvents->setData(QVector<double> { 0.1, 0.2 }, QVector<double> { 0.0 });
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mEvents->dataCount(), 3);
}

void TestEvents::aNegativeLogAxisDrawsItsEvents()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(QCPRange(-1000, -1));
    mEvents = mPlot->axisRect()
                  ->events(std::vector<std::vector<double>> { { -500.0, -50.0, -5.0 } })
                  .get();
    QVERIFY(mEvents);
    mPlot->replot();
    int ticks = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mEvents->mCore).commands)
        ticks += std::holds_alternative<qcp::LineCmd>(command);
    QCOMPARE(ticks, 3);
}
