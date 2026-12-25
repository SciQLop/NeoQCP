#include "test-selection-model.h"
#include "../misuse-recorder.h"
#include "polar/angularaxis.h"
#include "polar/polar-area.h"
#include "polar/polargraph.h"
#include "polar/radialaxis.h"
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <algorithm>
#include <functional>
#include <vector>

namespace
{
// What one selectable object exposes to the data-driven tests, so every row is exercised by the
// same assertions instead of nine near-identical bodies.
struct Target
{
    QObject* object = nullptr;
    std::function<bool()> selected;
    std::function<void()> select;
    std::function<QCP::SelectionType()> selectable;
    std::function<void(QCP::SelectionType)> setSelectable;
};

QStringList targetNames()
{
    return { QStringLiteral("plottable"),      QStringLiteral("item"),
             QStringLiteral("axis"),           QStringLiteral("legend"),
             QStringLiteral("legendItem"),     QStringLiteral("textElement"),
             QStringLiteral("polarGraph"),     QStringLiteral("polarAxisAngular"),
             QStringLiteral("polarAxisRadial") };
}

void addTargetRows()
{
    QTest::addColumn<QString>("name");
    for (const QString& name : targetNames())
        QTest::newRow(qPrintable(name)) << name;
}

// The item, legend-row and text-element rows: bool state, stNone or stWhole.
template <typename T>
Target wholeObjectTarget(T* object)
{
    return { object, [object] { return object->selected(); },
             [object] { object->setSelected(true); }, [object] { return object->selectable(); },
             [object](QCP::SelectionType type) { object->setSelectable(type); } };
}

// The axis and legend rows: parts underneath, one whole above.
template <typename T>
Target partsTarget(T* object, typename T::SelectableParts part)
{
    return {
        object, [object] { return object->selected(); },
        [object, part] { object->setSelectedParts(part); },
        [object] { return object->selectable(); }, [object, part](QCP::SelectionType type)
        { object->setSelectableParts(type == QCP::stNone ? typename T::SelectableParts() : part); }
    };
}

QCPGraph* addGraph(QCustomPlot* plot)
{
    QCPGraph* graph = plot->addGraph();
    graph->setData(QVector<double> { 0, 5, 10 }, QVector<double> { 0, 5, 10 });
    return graph;
}

Target targetFor(QCustomPlot* plot, const QString& name)
{
    if (name == QLatin1String("plottable"))
    {
        QCPGraph* graph = addGraph(plot);
        return { graph, [graph] { return graph->selected(); },
                 [graph] { graph->setSelection(QCPDataSelection(QCPDataRange(0, 2))); },
                 [graph] { return graph->selectable(); },
                 [graph](QCP::SelectionType type) { graph->setSelectable(type); } };
    }
    if (name == QLatin1String("item"))
        return wholeObjectTarget(plot->add<QCPItemLine>().get());
    if (name == QLatin1String("axis"))
        return partsTarget(plot->xAxis.get(), QCPAxis::spAxis);
    if (name == QLatin1String("legend"))
        return partsTarget(plot->legend.get(), QCPLegend::spLegendBox);
    if (name == QLatin1String("legendItem"))
    {
        addGraph(plot);
        return wholeObjectTarget(plot->legend->item(0).get());
    }
    if (name == QLatin1String("textElement"))
        return wholeObjectTarget(new QCPTextElement(plot, QStringLiteral("title")));
    if (name == QLatin1String("polarGraph"))
    {
        QCPPolarArea* area = plot->add<QCPPolarArea>(1, 0).get();
        area->radialAxis(0)->setRange(0, 10);
        QCPPolarGraph* graph
            = area->add<QCPPolarGraph>(QVector<double> { 0, 90, 180 }, QVector<double> { 1, 2, 3 })
                  .get();
        return { graph, [graph] { return graph->selected(); },
                 [graph] { graph->setSelection(QCPDataSelection(QCPDataRange(0, 2))); },
                 [graph] { return graph->selectable(); },
                 [graph](QCP::SelectionType type) { graph->setSelectable(type); } };
    }
    if (name == QLatin1String("polarAxisAngular"))
    {
        QCPPolarArea* area = plot->add<QCPPolarArea>(1, 0).get();
        return partsTarget(area->angularAxis().get(), QCPPolarAxisAngular::spAxis);
    }
    Q_ASSERT(name == QLatin1String("polarAxisRadial"));
    QCPPolarArea* area = plot->add<QCPPolarArea>(1, 0).get();
    return partsTarget(area->radialAxis(0).get(), QCPPolarAxisRadial::spAxis);
}

QPoint pixelOf(QCustomPlot* plot, double key, double value)
{
    return QPoint(qRound(plot->xAxis->coordToPixel(key)), qRound(plot->yAxis->coordToPixel(value)));
}

void clickAt(QCustomPlot* plot, const QPoint& pos)
{
    QMouseEvent press(QEvent::MouseButtonPress, pos, plot->mapToGlobal(pos), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(plot, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, plot->mapToGlobal(pos), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(plot, &release);
}
} // namespace

void TestSelectionModel::init()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->show();
    mPlot->replot();
}

void TestSelectionModel::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    qcp::setMisuseHandler(nullptr);
}

void TestSelectionModel::everySelectableHasOneShape_data()
{
    addTargetRows();
}

void TestSelectionModel::everySelectableHasOneShape()
{
    QFETCH(QString, name);
    const Target target = targetFor(mPlot, name);
    QVERIFY(target.object);
    QVERIFY2(!target.selected(), qPrintable(name + QStringLiteral(" starts unselected")));

    QSignalSpy spy(target.object, SIGNAL(selectionChanged()));
    QVERIFY2(spy.isValid(), qPrintable(name + QStringLiteral(" has one selectionChanged()")));
    target.select();
    QVERIFY(target.selected());
    QCOMPARE(spy.count(), 1);

    target.select();
    QVERIFY(target.selected());
    QCOMPARE(spy.count(), 1);
}

void TestSelectionModel::selectableChangeIsOneSignal_data()
{
    addTargetRows();
}

void TestSelectionModel::selectableChangeIsOneSignal()
{
    QFETCH(QString, name);
    const Target target = targetFor(mPlot, name);
    QVERIFY(target.object);

    QSignalSpy spy(target.object, SIGNAL(selectableChanged()));
    QVERIFY2(spy.isValid(), qPrintable(name + QStringLiteral(" has one selectableChanged()")));
    const bool initiallyOn = target.selectable() != QCP::stNone;

    target.setSelectable(QCP::stNone);
    QCOMPARE(spy.count(), initiallyOn ? 1 : 0);
    QCOMPARE(target.selectable(), QCP::stNone);

    target.setSelectable(QCP::stNone);
    QCOMPARE(spy.count(), initiallyOn ? 1 : 0);

    target.setSelectable(QCP::stWhole);
    QCOMPARE(spy.count(), initiallyOn ? 2 : 1);
    QCOMPARE(target.selectable(), QCP::stWhole);
}

void TestSelectionModel::itemRefusesAPartialSelectionType()
{
    auto item = mPlot->add<QCPItemLine>();
    QCOMPARE(item->selectable(), QCP::stWhole);
    QSignalSpy spy(item, SIGNAL(selectableChanged()));

    item->setSelectable(QCP::stDataRange);

    QCOMPARE(item->selectable(), QCP::stWhole);
    QCOMPARE(spy.count(), 0);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
}

void TestSelectionModel::userSelectionStillAnnounced()
{
    QCPGraph* graph = addGraph(mPlot);
    graph->setData(QVector<double> { 0, 5, 10 }, QVector<double> { 5, 5, 5 });
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->setInteractions(QCP::iSelectPlottables);
    mPlot->replot();

    QStringList order;
    connect(graph, &QCPPlottable::selectionChanged, mPlot,
            [&order] { order << QStringLiteral("graph"); });
    connect(mPlot, &QCustomPlot::selectionChangedByUser, mPlot,
            [&order] { order << QStringLiteral("user"); });

    clickAt(mPlot, pixelOf(mPlot, 5, 5));

    QVERIFY2(graph->selected(), "the click selects the graph");
    QCOMPARE(order, (QStringList { QStringLiteral("graph"), QStringLiteral("user") }));
}

void TestSelectionModel::containsOneIndex()
{
    const QCPDataSelection selection(QCPDataRange(2, 5));
    QVERIFY2(selection.contains(4), "an index inside the range is in the selection");
    QVERIFY2(!selection.contains(5), "the range's end is not in it");
    QVERIFY2(!selection.contains(1), "an index below it is not in it");

    QCPDataSelection twoRanges(QCPDataRange(2, 3));
    twoRanges += QCPDataRange(6, 7);
    QVERIFY(twoRanges.contains(2));
    QVERIFY(twoRanges.contains(6));
    QVERIFY2(!twoRanges.contains(4), "the gap between the ranges is not in the selection");
}

namespace
{
constexpr int kRows = 60;

std::vector<bool> rowsOf(const QCPDataSelection& selection)
{
    std::vector<bool> rows(kRows, false);
    for (const QCPDataRange& range : selection.dataRanges())
        for (int row = range.begin(); row < range.end(); ++row)
            rows[std::size_t(row)] = true;
    return rows;
}

//! Ranges in no order, some empty, some touching or overlapping.
QCPDataSelection scatteredRanges(QRandomGenerator& random)
{
    QCPDataSelection selection;
    for (int i = random.bounded(8); i > 0; --i)
    {
        const int begin = random.bounded(kRows - 10);
        selection.addDataRange(QCPDataRange(begin, begin + random.bounded(10)), false);
    }
    return selection;
}

//! Sorted, with a hole between any two ranges and no empty one.
bool isSimplified(const QCPDataSelection& selection)
{
    const QList<QCPDataRange> ranges = selection.dataRanges();
    const bool noneEmpty = std::ranges::none_of(ranges, [](const QCPDataRange& r) { return r.isEmpty(); });
    return noneEmpty
        && std::ranges::adjacent_find(ranges, [](const QCPDataRange& a, const QCPDataRange& b)
                                      { return a.end() >= b.begin(); }) == ranges.end();
}

template <typename Keep>
std::vector<bool> combined(const std::vector<bool>& a, const std::vector<bool>& b, Keep keep)
{
    std::vector<bool> rows(a.size());
    for (std::size_t i = 0; i < a.size(); ++i)
        rows[i] = keep(a[i], b[i]);
    return rows;
}
} // namespace

void TestSelectionModel::selectionArithmeticKeepsTheRightRows()
{
    QRandomGenerator random(7);
    for (int round = 0; round < 2000; ++round)
    {
        const QCPDataSelection a = scatteredRanges(random);
        const QCPDataSelection b = scatteredRanges(random);
        QCPDataSelection simplified = a;
        simplified.simplify();
        const QCPDataSelection sum = a + b;
        const QCPDataSelection difference = a - b;
        const QCPDataSelection common = a.intersection(b);

        QVERIFY(rowsOf(simplified) == rowsOf(a));
        QVERIFY(rowsOf(sum) == combined(rowsOf(a), rowsOf(b), std::logical_or<>()));
        QVERIFY(rowsOf(difference)
                == combined(rowsOf(a), rowsOf(b), [](bool x, bool y) { return x && !y; }));
        QVERIFY(rowsOf(common) == combined(rowsOf(a), rowsOf(b), std::logical_and<>()));
        QVERIFY(isSimplified(simplified) && isSimplified(sum));
        QVERIFY(isSimplified(difference) && isSimplified(common));
    }
}

void TestSelectionModel::subtractingASelectionFromItselfLeavesNothing()
{
    QCPDataSelection selection(QCPDataRange(0, 5));
    selection += QCPDataRange(8, 10);
    selection += QCPDataRange(20, 30);
    QCPDataSelection& same = selection;
    selection -= same;
    QVERIFY(selection.isEmpty());
}

// A rect over a noisy line with many rows selects about as many ranges. Work that grows with their square
// takes minutes here.
void TestSelectionModel::aMillionRangesAreQuick()
{
    constexpr int count = 1'000'000;
    QCPDataSelection oneRowEach, everyThird;
    for (int i = 0; i < count; ++i)
    {
        if (i % 10 != 9)
            oneRowEach.addDataRange(QCPDataRange(i, i + 1), false);
        if (i % 3 == 0)
            everyThird.addDataRange(QCPDataRange(i, i + 1), false);
    }
    QElapsedTimer timer;
    timer.start();
    oneRowEach.simplify();
    QCOMPARE(oneRowEach.dataRangeCount(), count / 10);
    const QCPDataSelection difference = oneRowEach - everyThird;
    const QCPDataSelection common = oneRowEach.intersection(everyThird);
    QCOMPARE(difference.dataPointCount() + common.dataPointCount(), oneRowEach.dataPointCount());
    QVERIFY2(timer.elapsed() < 5'000, qPrintable(QString::number(timer.elapsed())));
}
