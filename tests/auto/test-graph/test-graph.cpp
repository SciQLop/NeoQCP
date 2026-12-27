#include "test-graph.h"
#include "../expect-debug.h"
#include "../misuse-recorder.h"
#include "../plain-row-summary.h"
#include "../test-user-system/skew-system.h"
#include "datasource/data-feed.h"
#include "datasource/growable-datasource.h"
#include "datasource/row-major-datasource.h"
#include "datasource/soa-datasource.h"
#include "layoutelements/layoutelement-legend-group.h"
#include "plottables/plottable-draw-utils.h"
#include "plottables/plottable-waterfall.h"
#include "misuse.h"
#include "qcustomplot.h"
#include <painting/draw-commands.h>
#include <painting/line-extruder.h>
#include <concepts>
#include <type_traits>
#include <utility>
#include <QDeadlineTimer>
#include <QSemaphore>
#include <QThread>
#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <set>
#include <new>
#include <numeric>
#include <optional>
#include <ranges>
#include <source_location>
#include <span>
#include <thread>
#include <vector>

void TestGraph::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
}

void TestGraph::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

static QImage renderOf(QCustomPlot* plot);
static QPoint pixelOf(QCustomPlot* plot, double key, double value);
static QColor colourAt(const QImage& img, QPoint p);

namespace
{
// Defined further down, next to the pixel helpers.
bool isRed(const QColor& color);
bool isBlue(const QColor& color);

//! Installs the misuse recorder for one test and restores the previous handler on the way out.
struct MisuseScope
{
    MisuseScope()
    {
        test_misuse::calls.clear();
        previous = qcp::setMisuseHandler(test_misuse::record);
    }
    ~MisuseScope() { qcp::setMisuseHandler(previous); }
    MisuseScope(const MisuseScope&) = delete;
    MisuseScope& operator=(const MisuseScope&) = delete;

    static std::size_t count() { return test_misuse::calls.size(); }

private:
    qcp::MisuseHandler previous = nullptr;
};

// A pixel band holding something darker than the light grid: a drawn line.
bool inkAt(const QImage& image, int x, int y, int radius = 2)
{
    if (x < 0 || x >= image.width())
        return false;
    for (int dy = -radius; dy <= radius; ++dy)
    {
        const int row = y + dy;
        if (row < 0 || row >= image.height())
            continue;
        if (QColor::fromRgb(image.pixel(x, row)).lightness() < 190)
            return true;
    }
    return false;
}

bool inkNear(const QImage& image, const QPoint& at, int radius = 3)
{
    for (int dy = -radius; dy <= radius; ++dy)
        for (int dx = -radius; dx <= radius; ++dx)
        {
            const QPoint probe = at + QPoint(dx, dy);
            if (image.rect().contains(probe)
                && QColor::fromRgb(image.pixel(probe)).lightness() < 190)
                return true;
        }
    return false;
}

template <typename Match>
bool draws(const QImage& image, const QRect& rect, Match match)
{
    for (int y = rect.top(); y <= rect.bottom(); ++y)
        for (int x = rect.left(); x <= rect.right(); ++x)
            if (match(image.pixelColor(x, y)))
                return true;
    return false;
}
} // namespace

void TestGraph::creation()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    QVERIFY(mg);
    QCOMPARE(mg->componentCount(), 0);
    QCOMPARE(mg->dataCount(), 0);
    QVERIFY(mg->dataSource() == nullptr);
}

void TestGraph::setDataSourceShared()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    auto src = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{1.0, 2.0, 3.0},
        std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});
    mg->setDataSource(src);
    QCOMPARE(mg->componentCount(), 2);
    QCOMPARE(mg->dataCount(), 3);
}

void TestGraph::setDataSourceUnique()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    std::unique_ptr<QCPDataSource> src =
        std::make_unique<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
            std::vector<double>{1.0, 2.0},
            std::vector<std::vector<double>>{{10.0, 20.0}});
    mg->setDataSource(std::move(src));
    QCOMPARE(mg->componentCount(), 1);
    QCOMPARE(mg->dataCount(), 2);
}

void TestGraph::setDataConvenience()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});
    QCOMPARE(mg->componentCount(), 2);
    QCOMPARE(mg->dataCount(), 3);
}

namespace
{
QVector<double> keysOf(const QCPGraph& graph)
{
    QVector<double> keys;
    const auto rows = graph.editedDataSource();
    for (qsizetype i = 0; rows && i < rows.size(); ++i)
        keys.append(rows.keyAt(i));
    return keys;
}

QVector<double> valuesOf(const QCPGraph& graph, int column = 0)
{
    QVector<double> values;
    const auto rows = graph.editedDataSource();
    for (qsizetype i = 0; rows && i < rows.size(); ++i)
        values.append(rows.valueAt(column, i));
    return values;
}

using GraphCall = std::function<void(QCPGraph&)>;
} // namespace

void TestGraph::movedColumnsOfAnyTypeAreSorted_data()
{
    QTest::addColumn<GraphCall>("setData");
    QTest::newRow("float values") << GraphCall([](QCPGraph& g) {
        g.setData(std::vector<double> { 3, 1, 2 }, std::vector<std::vector<float>> { { 30, 10, 20 }, { 3, 1, 2 } });
    });
    QTest::newRow("float keys") << GraphCall([](QCPGraph& g) {
        g.setData(std::vector<float> { 3, 1, 2 }, std::vector<std::vector<double>> { { 30, 10, 20 }, { 3, 1, 2 } });
    });
    QTest::newRow("integers") << GraphCall([](QCPGraph& g) {
        g.setData(std::vector<qint64> { 3, 1, 2 }, std::vector<QVector<int>> { { 30, 10, 20 }, { 3, 1, 2 } });
    });
    QTest::newRow("std::array") << GraphCall([](QCPGraph& g) {
        g.setData(std::array<float, 3> { 3, 1, 2 },
                  std::vector<std::array<float, 3>> { { 30, 10, 20 }, { 3, 1, 2 } });
    });
    QTest::newRow("doubles") << GraphCall([](QCPGraph& g) {
        g.setData(std::vector<double> { 3, 1, 2 }, std::vector<std::vector<double>> { { 30, 10, 20 }, { 3, 1, 2 } });
    });
}

void TestGraph::movedColumnsOfAnyTypeAreSorted()
{
    QFETCH(GraphCall, setData);
    QCPGraph& graph = *mPlot->add<QCPGraph>();
    setData(graph);
    QCOMPARE(keysOf(graph), (QVector<double> { 1, 2, 3 }));
    QCOMPARE(valuesOf(graph, 0), (QVector<double> { 10, 20, 30 }));
    QCOMPARE(valuesOf(graph, 1), (QVector<double> { 1, 2, 3 }));
}

void TestGraph::movedColumnsKeepTheirType()
{
    QCPGraph& graph = *mPlot->add<QCPGraph>();
    std::vector<std::vector<float>> columns { { 10, 20 } };
    const float* const numbers = columns[0].data();
    graph.setData(std::vector<double> { 1, 2 }, std::move(columns));
    const QCPRawColumn column = graph.dataSource()->rawColumn(0);
    QCOMPARE(column.type, QCPRawColumn::Type::Float);
    QCOMPARE(column.data, static_cast<const void*>(numbers));
}

void TestGraph::movedColumnsAreRefusedAsAnyOther_data()
{
    QTest::addColumn<GraphCall>("setData");
    QTest::newRow("a short column") << GraphCall([](QCPGraph& g) {
        g.setData(std::vector<double> { 1, 2, 3 }, std::vector<std::vector<float>> { { 1, 2, 3 }, { 1, 2 } });
    });
    QTest::newRow("a NaN key") << GraphCall([](QCPGraph& g) {
        g.setData(std::vector<float> { 1, std::numeric_limits<float>::quiet_NaN() },
                  std::vector<std::vector<float>> { { 1, 2 } });
    });
    QTest::newRow("an infinite key, said to be sorted") << GraphCall([](QCPGraph& g) {
        g.setData(std::vector<float> { 1, std::numeric_limits<float>::infinity() },
                  std::vector<std::vector<float>> { { 1, 2 } }, true);
    });
}

void TestGraph::movedColumnsAreRefusedAsAnyOther()
{
    QFETCH(GraphCall, setData);
    const MisuseScope misuse;
    QCPGraph& graph = *mPlot->add<QCPGraph>();
    graph.setData(QVector<double> { 7, 8 }, QVector<double> { 70, 80 });
    setData(graph);
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QCOMPARE(QString::fromStdString(test_misuse::calls[0].what),
             QStringLiteral("keys and value columns must have one value per key, and keys must be finite"));
    QCOMPARE(keysOf(graph), (QVector<double> { 7, 8 }));
    QCOMPARE(valuesOf(graph), (QVector<double> { 70, 80 }));
}

void TestGraph::movedColumnsCanBeEdited_data()
{
    QTest::addColumn<GraphCall>("edit");
    QTest::addColumn<QVector<double>>("keys");
    const auto row = [](const char* name, GraphCall edit, const QVector<double>& keys)
    { QTest::newRow(name) << std::move(edit) << keys; };
    row("a point", [](QCPGraph& g) { g.addData(2.5, 25); }, { 1, 2, 2.5, 3 });
    row("rows", [](QCPGraph& g) { g.addData(QVector<double> { 4, 5 }, QVector<double> { 40, 50 }); },
        { 1, 2, 3, 4, 5 });
    row("columns",
        [](QCPGraph& g) { g.addData(QVector<double> { 0 }, std::vector<QVector<double>> { { 0 } }); }, { 0, 1, 2, 3 });
    row("removeDataBefore", [](QCPGraph& g) { g.removeDataBefore(2); }, { 2, 3 });
    row("removeDataAfter", [](QCPGraph& g) { g.removeDataAfter(2); }, { 1, 2 });
    row("removeData", [](QCPGraph& g) { g.removeData(2, 2); }, { 1, 3 });
}

void TestGraph::movedColumnsCanBeEdited()
{
    QFETCH(GraphCall, edit);
    QFETCH(QVector<double>, keys);
    const MisuseScope misuse;
    QCPGraph& graph = *mPlot->add<QCPGraph>();
    graph.setData(std::vector<float> { 1, 2, 3 }, std::vector<std::vector<float>> { { 10, 20, 30 } });
    edit(graph);
    QCOMPARE(keysOf(graph), keys);
    for (qsizetype i = 0; i < keys.size(); ++i)
        QCOMPARE(valuesOf(graph)[i], 10 * keys[i]);

    const QCPDataSource* const own = graph.dataSource().get();
    QCOMPARE(own->rawColumn(0).type, QCPRawColumn::Type::Double);
    graph.addData(9, 90);
    QCOMPARE(graph.dataSource().get(), own); // copied once: later edits go to the same rows
    QCOMPARE(MisuseScope::count(), std::size_t(0));
}

void TestGraph::aStagedSwapOfMovedColumnsCanBeEdited()
{
    const MisuseScope misuse;
    QCPGraph& graph = *mPlot->add<QCPGraph>();
    graph.setData(QVector<double> { 0, 1 }, QVector<double> { 0, 0 });
    mPlot->replot();
    graph.setDeferredDataSwap(true);
    graph.setData(std::vector<float> { 1, 2 }, std::vector<std::vector<float>> { { 10, 20 } });
    QVERIFY(graph.hasPendingData());
    graph.addData(3, 30);
    QCOMPARE(keysOf(graph), (QVector<double> { 1, 2, 3 }));
    QCOMPARE(graph.dataCount(), qsizetype(2)); // the rows on screen are still the old ones
    QCOMPARE(MisuseScope::count(), std::size_t(0));
}

void TestGraph::aSlotDeletesTheGraphDuringTheFirstEditOfMovedColumns()
{
    QPointer<QCPGraph> graph = mPlot->add<QCPGraph>().get();
    graph->setData(std::vector<float> { 1, 2 }, std::vector<std::vector<float>> { { 10, 20 } });
    connect(graph, &QCPGraph::dataCommitted, this, [graph] { delete graph.get(); });
    graph->addData(3, 30);
    QVERIFY(!graph);
}

void TestGraph::movedVectorsAreMovedIntoTheGraph()
{
    std::vector<double> keys { 1, 2, 3 };
    std::vector<double> values { 10, 20, 30 };
    const double* const keyNumbers = keys.data();
    const double* const valueNumbers = values.data();
    const auto graph = mPlot->add<QCPGraph>(std::move(keys), std::move(values));
    QVERIFY(graph);
    QVERIFY(keys.empty());
    QVERIFY(values.empty());
    QCOMPARE(graph->dataSource()->rawKeyData(), keyNumbers);
    QCOMPARE(graph->dataSource()->rawColumn(0).data, static_cast<const void*>(valueNumbers));
}

void TestGraph::copiedVectorsStayAsTheyAre()
{
    std::vector<double> keys { 3, 1, 2 };
    std::vector<double> values { 30, 10, 20 };
    std::vector<std::vector<float>> columns { { 30, 10, 20 } };
    QVERIFY(mPlot->add<QCPGraph>(keys, values));
    QVERIFY(mPlot->add<QCPGraph>(keys, columns));
    mPlot->graph(0)->setData(keys, values);
    mPlot->graph(0)->setData(keys, columns);
    QCOMPARE(keys, (std::vector<double> { 3, 1, 2 }));
    QCOMPARE(values, (std::vector<double> { 30, 10, 20 }));
    QCOMPARE(columns, (std::vector<std::vector<float>> { { 30, 10, 20 } }));
}

namespace
{
struct AddCall
{
    const char* name;
    std::function<void(QCPGraph&)> onGraph;
    std::function<void(qcp::HandleFor<QCPGraph>&)> onHandle;
};

// Each call adds the points (5, 50) and (4, 40), or the same with a second component.
template <typename Add>
AddCall addCall(const char* name, Add add)
{
    return { name, [add](QCPGraph& graph) { add(graph); },
             [add](qcp::HandleFor<QCPGraph>& graph) { add(graph); } };
}

const std::vector<AddCall>& addCalls()
{
    static const std::vector<AddCall> calls {
        addCall("braced lists", [](auto& graph) { graph.addData({ 5, 4 }, { 50, 40 }); }),
        addCall("std::vector", [](auto& graph)
                { graph.addData(std::vector<double> { 5, 4 }, std::vector<double> { 50, 40 }); }),
        addCall("QVector", [](auto& graph)
                { graph.addData(QVector<double> { 5, 4 }, QVector<double> { 50, 40 }); }),
        addCall("mixed numbers", [](auto& graph)
                { graph.addData(std::array<int, 2> { 5, 4 }, std::vector<float> { 50, 40 }); }),
        addCall("a view", [](auto& graph)
                {
                    const std::array tens { 5, 4 };
                    graph.addData(std::vector<double> { 5, 4 },
                                  tens | std::views::transform([](int v) { return v * 10; }));
                }),
        addCall("a list of columns", [](auto& graph)
                { graph.addData(std::vector<double> { 5, 4 }, std::vector<std::vector<double>> { { 50, 40 } }); }),
        addCall("a list of int columns", [](auto& graph)
                { graph.addData(QVector<float> { 5, 4 }, QVector<QVector<int>> { { 50, 40 } }); }),
        addCall("one row at a time", [](auto& graph)
                {
                    graph.addData(5, 50);
                    const double value[] = { 40 };
                    graph.addData(4, std::span<const double>(value));
                }),
    };
    return calls;
}
} // namespace

void TestGraph::addDataTakesWhatSetDataTakes_data()
{
    QTest::addColumn<int>("call");
    for (int i = 0; i < int(addCalls().size()); ++i)
        QTest::newRow(addCalls()[std::size_t(i)].name) << i;
}

void TestGraph::addDataTakesWhatSetDataTakes()
{
    QFETCH(int, call);
    const AddCall& add = addCalls()[std::size_t(call)];
    auto direct = mPlot->add<QCPGraph>();
    direct.setData({ 1, 2 }, { 10, 20 });
    add.onGraph(*direct);
    auto chained = mPlot->add<QCPGraph>(); // no rows yet: the first ones are its own too
    add.onHandle(chained);
    for (const auto& [graph, before] : { std::pair { direct, 2 }, std::pair { chained, 0 } })
    {
        QCOMPARE(graph->dataCount(), qsizetype(before + 2));
        QCOMPARE(graph->dataMainKey(before), 4.0);
        QCOMPARE(graph->dataMainValue(before), 40.0);
        QCOMPARE(graph->dataMainValue(before + 1), 50.0);
    }
}

void TestGraph::viewDataTakesAnyContiguousArray()
{
    auto graph = mPlot->add<QCPGraph>();
    const std::vector<double> keys { 1, 2, 3 };
    const QVector<float> values { 10, 20, 30 };
    graph.viewData(keys, values, qcp::unowned);
    QCOMPARE(graph->dataMainValue(2), 30.0);
    QCOMPARE(graph->dataSource()->rawKeyData(), keys.data());
    QCOMPARE(graph->dataSource()->rawColumn(0).data, static_cast<const void*>(values.constData()));

    const std::vector<std::vector<float>> columns { { 1, 2, 3 }, { 4, 5, 6 } };
    graph.viewData(keys, columns, qcp::unowned);
    QCOMPARE(graph->componentCount(), 2);
    QCOMPARE(graph->dataSource()->rawColumn(1).data, static_cast<const void*>(columns[1].data()));

    graph.viewData(std::span(keys), std::vector { std::span(columns[1]) }, qcp::unowned);
    QCOMPARE(graph->componentCount(), 1);
    QCOMPARE(graph->dataMainValue(0), 4.0);
}

void TestGraph::viewDataConvenience()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<double> v0 = {10.0, 20.0, 30.0};
    std::vector<double> v1 = {-1.0, -2.0, -3.0};
    mg->viewData(std::span<const double>(keys),
                 std::vector<std::span<const double>>{
                     std::span<const double>(v0),
                     std::span<const double>(v1)}, qcp::unowned);
    QCOMPARE(mg->componentCount(), 2);
    QCOMPARE(mg->dataCount(), 3);
}

void TestGraph::addDataAppendsToAnOwnedSource()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{0.0, 1.0},
                std::vector<std::vector<double>>{{10.0, 20.0}});
    QVERIFY2(dynamic_cast<QCPGrowableDataSource*>(mg->dataSource().get()),
             "setData on doubles does not build the growable source");
    mg->addData(QVector<double>{2.0, 3.0}, QVector<double>{30.0, 40.0});
    QCOMPARE(mg->dataCount(), 4);
    QCOMPARE(mg->dataMainKey(2), 2.0);
    QCOMPARE(mg->componentValueAt(0, 3), 40.0);

    // N columns: one column per value column, kept in step.
    mg->setData(std::vector<double>{0.0, 1.0},
                std::vector<std::vector<double>>{{10.0, 20.0}, {1.0, 2.0}, {3.0, 4.0}});
    mg->addData(QVector<double>{2.0},
                std::vector<QVector<double>>{{30.0}, {3.0}, {5.0}});
    QCOMPARE(mg->dataCount(), 3);
    QCOMPARE(mg->componentCount(), 3);
    QCOMPARE(mg->componentValueAt(2, 2), 5.0);

    // A row of one value per component, and an empty graph that addData() starts.
    const double row[] = {40.0, 4.0, 6.0};
    mg->addData(3.0, std::span<const double>(row, 3));
    QCOMPARE(mg->dataCount(), 4);
    QCOMPARE(mg->componentValueAt(1, 3), 4.0);

    auto* fresh = mPlot->add<QCPGraph>().get();
    fresh->addData(QVector<double>{0.0, 1.0}, QVector<double>{2.0, 3.0});
    QCOMPARE(fresh->dataCount(), 2);
    QCOMPARE(fresh->componentCount(), 1);
    QCOMPARE(fresh->componentValueAt(0, 1), 3.0);
}

void TestGraph::addDataInsertsUnsortedKeysInOrder()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{0.0, 2.0, 4.0},
                std::vector<std::vector<double>>{{0.0, 20.0, 40.0}, {0.0, 200.0, 400.0}});
    mg->addData(QVector<double>{3.0, 1.0, 5.0},
                std::vector<QVector<double>>{{30.0, 10.0, 50.0}, {300.0, 100.0, 500.0}});

    const double keys[] = {0.0, 1.0, 2.0, 3.0, 4.0, 5.0};
    const double first[] = {0.0, 10.0, 20.0, 30.0, 40.0, 50.0};
    const double second[] = {0.0, 100.0, 200.0, 300.0, 400.0, 500.0};
    QCOMPARE(mg->dataCount(), 6);
    for (int i = 0; i < 6; ++i)
    {
        QCOMPARE(mg->dataMainKey(i), keys[i]);
        QCOMPARE(mg->componentValueAt(0, i), first[i]);
        QCOMPARE(mg->componentValueAt(1, i), second[i]);
    }
}

void TestGraph::addDataOnAViewIsAMisuse()
{
    MisuseScope misuse;
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> keys = {0.0, 1.0};
    std::vector<double> values = {10.0, 20.0};
    mg->viewData(std::span<const double>(keys),
                 std::vector<std::span<const double>>{std::span<const double>(values)},
                 qcp::unowned);
    mg->addData(QVector<double>{2.0}, QVector<double>{30.0});
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QCOMPARE(mg->dataCount(), 2);
    QCOMPARE(mg->componentValueAt(0, 1), 20.0);
}

void TestGraph::addDataOnASharedSourceIsAMisuse()
{
    MisuseScope misuse;
    auto* mg = mPlot->add<QCPGraph>().get();
    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double>{0.0, 1.0}, std::vector<std::vector<double>>{{10.0, 20.0}});
    mg->setDataSource(source);
    mg->addData(QVector<double>{2.0}, QVector<double>{30.0});
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QCOMPARE(mg->dataCount(), 2);
}

void TestGraph::addDataOnAWaterfallIsAMisuse()
{
    MisuseScope misuse;
    auto* graph = mPlot->add<QCPWaterfallGraph>().get();
    graph->setData(std::vector<double>{0.0, 1.0},
                   std::vector<std::vector<double>>{{10.0, 20.0}});
    graph->addData(QVector<double>{2.0}, QVector<double>{30.0});
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QCOMPARE(graph->dataCount(), 2);
}

void TestGraph::editedDataSourceIsThePendingOneWhileASwapWaits()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{0.0, 1.0}, std::vector<std::vector<double>>{{1.0, 2.0}});
    mPlot->replot();

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    mg->setDeferredDataSwap(true);
    mg->setData(std::vector<double>{10.0, 20.0}, std::vector<std::vector<double>>{{100.0, 200.0}});
    QVERIFY(mg->hasPendingData());
    QVERIFY(mg->mPendingSource);
    QCOMPARE(mg->editedDataSource().get(), mg->mPendingSource.get());
    QCOMPARE(mg->dataSource()->valueAt(0, 0), 1.0); // the displayed data still waits

    QVERIFY(mg->commitPendingData());
    QCOMPARE(mg->editedDataSource().get(), mg->mDataSource.get());
    QCOMPARE(mg->editedDataSource()->valueAt(0, 0), 100.0);
}

void TestGraph::addDataWithAPendingSwapAppendsToTheStagedSource()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{0.0, 1.0}, std::vector<std::vector<double>>{{1.0, 2.0}});
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    mg->setDeferredDataSwap(true);
    mg->setData(std::vector<double>{10.0, 20.0}, std::vector<std::vector<double>>{{100.0, 200.0}});
    QVERIFY(mg->hasPendingData());
    const auto staged = mg->mPendingSource;
    QVERIFY(staged);

    mg->addData(QVector<double>{30.0}, QVector<double>{300.0});
    QCOMPARE(mg->mPendingSource.get(), staged.get());
    QCOMPARE(staged->size(), 3);
    QCOMPARE(staged->valueAt(0, 2), 300.0);
    QCOMPARE(mg->dataSource()->size(), 2); // the displayed geometry waits for the swap

    QVERIFY(mg->commitPendingData());
    QCOMPARE(mg->dataCount(), 3);
    QCOMPARE(mg->componentValueAt(0, 2), 300.0);
}

void TestGraph::addDataColumnCountMismatchIsAMisuse()
{
    MisuseScope misuse;
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{0.0, 1.0},
                std::vector<std::vector<double>>{{10.0, 20.0}, {1.0, 2.0}});

    mg->addData(QVector<double>{2.0}, std::vector<QVector<double>>{{30.0}});
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QCOMPARE(mg->dataCount(), 2);

    mg->addData(QVector<double>{2.0}, QVector<double>{30.0});
    QCOMPARE(MisuseScope::count(), std::size_t(2));
    QCOMPARE(mg->dataCount(), 2);
    QCOMPARE(mg->componentCount(), 2);
}

void TestGraph::theSummarySeesTheAppend()
{
    constexpr int n = 120'000;
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> keys(n), values(n, 0.0);
    for (int i = 0; i < n; ++i)
        keys[i] = i;
    mg->setData(std::move(keys), std::vector<std::vector<double>>{std::move(values)});
    mg->setComponentPens({QPen(Qt::red, 3)});
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1, 15);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const quint64 generation = mg->pipeline().currentGeneration();
    QVector<double> appendedKeys;
    QVector<double> appendedValues;
    appendedKeys.reserve(1'001);
    appendedValues.reserve(1'001);
    for (int i = 0; i <= 1'000; ++i)
    {
        appendedKeys.append(double(n + i));
        appendedValues.append(10.0);
    }
    mg->addData(appendedKeys, appendedValues);
    QCOMPARE(mg->pipeline().currentGeneration(), generation);
    QVERIFY(mg->mL1Cache);
    QCOMPARE(mg->mL1Cache->rowCount, n + 1'001);

    // The appended range is drawn: a red segment that was not there before the append.
    mPlot->xAxis->setRange(n - 1'000, n + 2'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    const QImage image = renderOf(mPlot);
    const QPoint probe(qRound(mPlot->xAxis->coordToPixel(n + 500)),
                       qRound(mPlot->yAxis->coordToPixel(10.0)));
    bool red = false;
    for (int dy = -3; dy <= 3 && !red; ++dy)
        for (int dx = -3; dx <= 3 && !red; ++dx)
        {
            const QPoint at = probe + QPoint(dx, dy);
            if (image.rect().contains(at))
                red = isRed(QColor::fromRgb(image.pixel(at)));
        }
    QVERIFY2(red, "the appended range is not drawn");
}

void TestGraph::oneColumnSetDataTakesQVectors()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(QVector<double>{1.0, 2.0, 3.0}, QVector<double>{4.0, 5.0, 6.0});
    QCOMPARE(mg->componentCount(), 1);
    QCOMPARE(mg->dataCount(), 3);
    QCOMPARE(mg->componentValueAt(0, 2), 6.0);

    auto handle = mPlot->add<QCPGraph>(QVector<double>{1.0, 2.0},
                                            QVector<double>{7.0, 8.0});
    QVERIFY(handle);
    QCOMPARE(handle->dataCount(), 2);
    QCOMPARE(handle->componentCount(), 1);
    QCOMPARE(handle->componentValueAt(0, 1), 8.0);
}

// 2.x's setData({keys}, {values}) took QVectors; the QVector and std::vector overloads must not
// make the braced call ambiguous.
void TestGraph::bracedListsSetOneColumn()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData({3, 1, 2}, {6, 4, 5});
    QCOMPARE(mg->componentCount(), 1);
    QCOMPARE(mg->dataCount(), 3);
    QCOMPARE(mg->dataMainKey(0), 1.0);
    QCOMPARE(mg->componentValueAt(0, 2), 6.0);

    auto handle = mPlot->add<QCPGraph>().setData({1.0, 2.0}, {7.0, 8.0}, true);
    QCOMPARE(handle->componentValueAt(0, 1), 8.0);
}

void TestGraph::addDataSinglePointOnAMultiColumnGraphIsAMisuse()
{
    MisuseScope misuse;
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{0.0, 1.0},
                std::vector<std::vector<double>>{{10.0, 20.0}, {1.0, 2.0}});
    mg->addData(2.0, 30.0);
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QCOMPARE(mg->dataCount(), 2);

    const double one[] = {30.0};
    mg->addData(2.0, std::span<const double>(one, 1));
    QCOMPARE(MisuseScope::count(), std::size_t(2));
    QCOMPARE(mg->dataCount(), 2);
}

void TestGraph::addDataOnAUserSystemRedrawsWithoutPipeline()
{
    mPlot->setBackground(QBrush(Qt::white));
    mPlot->plotLayout()->clear();
    auto* rect = new SkewRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 0, std::unique_ptr<SkewRect>(rect)));
    rect->axis(QCPAxis::atBottom)->setRange(0, 10);
    rect->axis(QCPAxis::atLeft)->setRange(0, 10);
    mPlot->replot();

    auto* mg = rect->axis(QCPAxis::atBottom)->axisRect()->add<QCPGraph>(
            rect->axis(QCPAxis::atBottom), rect->axis(QCPAxis::atLeft)).get();
    QVERIFY(mg->drawsInDataSpace());
    mg->setData(QVector<double>{0.0, 2.0}, QVector<double>{0.0, 2.0});
    mg->setGapThreshold(0.0); // this test is about the append, not a deliberately sparse key step
    mg->setComponentPens({QPen(Qt::red, 5)});
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QPoint before = QPoint(qRound(rect->skew()->pixelOf(8.0, 2.0).x),
                                 qRound(rect->skew()->pixelOf(8.0, 2.0).y));
    const QImage oldFrame = renderOf(mPlot);
    bool wasRed = false;
    for (int dy = -3; dy <= 3 && !wasRed; ++dy)
        for (int dx = -3; dx <= 3 && !wasRed; ++dx)
        {
            const QPoint at = before + QPoint(dx, dy);
            if (oldFrame.rect().contains(at))
                wasRed = isRed(QColor::fromRgb(oldFrame.pixel(at)));
        }
    QVERIFY2(!wasRed, "the appended point existed before the append");

    mg->addData(QVector<double>{8.0}, QVector<double>{2.0});
    QCOMPARE(mg->dataCount(), 3);
    QVERIFY(!mg->hasPendingData());
    QVERIFY2(!mg->mNeedsResampling, "the data-space branch asked for a resample");
    QVERIFY2(mg->mL1Cache == nullptr, "the data-space branch consulted the pipeline");
    QVERIFY2(!mg->pipeline().isBusy(), "the data-space branch started a pipeline job");
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage frame = renderOf(mPlot);
    bool red = false;
    for (int dy = -3; dy <= 3 && !red; ++dy)
        for (int dx = -3; dx <= 3 && !red; ++dx)
        {
            const QPoint at = before + QPoint(dx, dy);
            if (frame.rect().contains(at))
                red = isRed(QColor::fromRgb(frame.pixel(at)));
        }
    QVERIFY2(red, "the appended point is not drawn on the user system");
}

// A user-system frame resolves no cartesian key axis, so the scale it draws in is the system's own
// axis, which is what its reader sees and where a step looks like a step. The line, its fill and its
// error band all measure their gaps there.
void TestGraph::theDataSpaceLineMeasuresItsGapsInTheFrameItDrawsIn()
{
    mPlot->setBackground(QBrush(Qt::white));
    mPlot->plotLayout()->clear();
    auto* rect = new SkewRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 0, std::unique_ptr<SkewRect>(rect)));
    QCPAxis* keyAxis = rect->axis(QCPAxis::atBottom);
    QCPAxis* valueAxis = rect->axis(QCPAxis::atLeft);
    const QCPScale scale = QCPScale::symlog(2);
    keyAxis->setScale(scale);
    valueAxis->setRange(-1.5, 1.5);

    // Keys even on screen and a run of rows dropped in the middle: one real hole, and the key-unit
    // step that jumps at each band edge, which is the sampling rather than a hole.
    std::vector<double> keys;
    std::vector<double> values;
    for (int i = 0; i < 201; ++i)
    {
        keys.push_back(scale.fromScale(-3.0 + 6.0 * i / 200.0));
        values.push_back(std::sin(0.05 * i));
    }
    keys.erase(keys.begin() + 100, keys.begin() + 105);
    values.erase(values.begin() + 100, values.begin() + 105);
    keyAxis->setRange(keys.front(), keys.back());
    mPlot->replot();

    auto* mg = rect->axis(QCPAxis::atBottom)
                   ->axisRect()
                   ->add<QCPGraph>(QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis))
                   .get();
    QVERIFY2(mg->drawsInDataSpace(), "the graph is not drawn on the user system");
    mg->setData(QVector<double>(keys.begin(), keys.end()),
                QVector<double>(values.begin(), values.end()));
    mg->setComponentPens({QPen(Qt::black, 1)});
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::red) });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    int lineBreaks = 0;
    int fillJoins = 0;
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
    {
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& point : *line->points)
                lineBreaks += std::isnan(point.y()) ? 1 : 0;
        if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
            for (std::size_t i = 1; i < fill->upper->size(); ++i)
                fillJoins += (*fill->upper)[i].x() == (*fill->upper)[i - 1].x() ? 1 : 0;
    }

    QVERIFY2(lineBreaks == 1,
             qPrintable(QString("%1 breaks on the line for one dropped run").arg(lineBreaks)));
    QVERIFY2(fillJoins == 2,
             qPrintable(QString("%1 pinches in the fill for one dropped run").arg(fillJoins)));
}

void TestGraph::aSourceStagedInDataSpaceGetsAPipelineJobAfterReturningToCartesian()
{
    // Task 2a's carry: a source staged while the graph was drawing in data space has no L1 job.
    // Committing it after the graph returns to a cartesian frame must still resample it.
    mPlot->plotLayout()->clear();
    auto* skew = new SkewRect(mPlot);
    auto* cartesian = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 0, std::unique_ptr<SkewRect>(skew)));
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(cartesian)));
    for (QCPAxisRect* rect : {static_cast<QCPAxisRect*>(skew), cartesian})
    {
        rect->axis(QCPAxis::atBottom)->setRange(0, 200'000);
        rect->axis(QCPAxis::atLeft)->setRange(-1, 1);
    }
    mPlot->replot();

    auto* mg = skew->axis(QCPAxis::atBottom)->axisRect()->add<QCPGraph>(
            skew->axis(QCPAxis::atBottom), skew->axis(QCPAxis::atLeft)).get();
    QVERIFY(mg->drawsInDataSpace());
    constexpr int n = 120'000;
    std::vector<double> firstKeys(n), firstValues(n);
    for (int i = 0; i < n; ++i)
    {
        firstKeys[i] = i;
        firstValues[i] = qSin(i * 0.001);
    }
    mg->setData(std::move(firstKeys), std::vector<std::vector<double>>{std::move(firstValues)});
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    mg->setDeferredDataSwap(true);
    std::vector<double> secondKeys(n), secondValues(n);
    for (int i = 0; i < n; ++i)
    {
        secondKeys[i] = i;
        secondValues[i] = qCos(i * 0.001);
    }
    secondKeys.push_back(n + 5'000);
    secondValues.push_back(1.0);
    mg->setData(std::move(secondKeys), std::vector<std::vector<double>>{std::move(secondValues)});
    QVERIFY(mg->hasPendingData());
    QVERIFY2(!mg->pipeline().isBusy(), "a data-space staging started a job");

    mg->setSystem(QCPHandle<QCPCoordinateSystem>(cartesian->system(cartesian->axis(QCPAxis::atBottom),
                                    cartesian->axis(QCPAxis::atLeft))));
    QVERIFY(!mg->drawsInDataSpace());
    // Wait for the job the return to cartesian starts: the displayed source's result must not be
    // taken as the pending one's.
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QVERIFY(mg->commitPendingData());
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QVERIFY2(mg->mL1Cache, "the source staged in data space never got a pipeline job");
    QCOMPARE(mg->mL1Cache->rowCount, n + 1);
}

void TestGraph::addDataOnAFreshWaterfallIsAMisuse()
{
    // B6: a waterfall's source is its adapter, never owned: the first addData is refused too.
    MisuseScope misuse;
    auto* graph = mPlot->add<QCPWaterfallGraph>().get();
    graph->addData(QVector<double>{0.0}, QVector<double>{10.0});
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QCOMPARE(graph->dataCount(), 0);
    QVERIFY2(!graph->dataSource(), "a refused addData installed a source on a fresh waterfall");
}

void TestGraph::setDataWithAShortValueColumnIsAMisuse()
{
    // I4 = C1: the N-column forms validate the shape before anything sorts or indexes it.
    MisuseScope misuse;
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{3, 1, 2}, std::vector<std::vector<double>>{{1, 2}});
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QCOMPARE(mg->dataCount(), 0);
    QVERIFY2(!mg->dataSource(), "a short column installed a source");

    // Sorted keys take the same refusal, not the old warn-and-drop path.
    mg->setData(std::vector<double>{1, 2, 3}, std::vector<std::vector<double>>{{1, 2}});
    QCOMPARE(MisuseScope::count(), std::size_t(2));
    QCOMPARE(mg->dataCount(), 0);

    // The public source refuses the same shape on its own.
    QCPGrowableDataSource direct(std::vector<double>{3, 1, 2},
                                      std::vector<std::vector<double>>{{1, 2}});
    QCOMPARE(MisuseScope::count(), std::size_t(3));
    QCOMPARE(direct.size(), 0);
    QCOMPARE(direct.columnCount(), 0);
}

void TestGraph::setDataWithANonFiniteKeyIsAMisuse()
{
    // M2: a NaN key would break std::sort's strict weak ordering; it is refused before any sort.
    MisuseScope misuse;
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{2, 1, qQNaN(), 0},
                std::vector<std::vector<double>>{{1, 2, 3, 4}});
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QCOMPARE(mg->dataCount(), 0);

    QCPGrowableDataSource direct(std::vector<double>{2, 1, qQNaN(), 0},
                                      std::vector<std::vector<double>>{{1, 2, 3, 4}});
    QCOMPARE(MisuseScope::count(), std::size_t(2));
    QCOMPARE(direct.size(), 0);

    // An append with a NaN key changes nothing either.
    mg->setData(std::vector<double>{0, 1}, std::vector<std::vector<double>>{{1, 2}});
    mg->addData(QVector<double>{qQNaN()}, QVector<double>{3.0});
    QCOMPARE(MisuseScope::count(), std::size_t(3));
    QCOMPARE(mg->dataCount(), 2);
}

void TestGraph::aBusyAppendGoesThroughTheDeferredSwap()
{
    // M6: an append while a job reads the staged source must go to that source, not over the
    // displayed geometry.
    auto* mg = mPlot->add<QCPGraph>().get();
    constexpr int n = 120'000;
    std::vector<double> keys(n), values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[std::size_t(i)] = i;
        values[std::size_t(i)] = qSin(i * 0.001);
    }
    mg->setData(std::move(keys), std::vector<std::vector<double>>{std::move(values)});
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(mg->hasRenderedRange(), 10'000);

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    mg->setDeferredDataSwap(true);
    std::vector<double> keys2(n), values2(n);
    for (int i = 0; i < n; ++i)
    {
        keys2[std::size_t(i)] = i;
        values2[std::size_t(i)] = qSin(i * 0.001);
    }
    // A new source stages a job while the old rows stay displayed.
    mg->setData(std::move(keys2), std::vector<std::vector<double>>{std::move(values2)});
    QVERIFY(mg->pipeline().isBusy());

    mg->addData(QVector<double>{double(n)}, QVector<double>{1.0});
    QVERIFY2(mg->hasPendingData(), "a busy append skipped the deferred swap");
    QCOMPARE(mg->dataCount(), n); // the displayed source is untouched until the swap

    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QVERIFY(mg->commitPendingData());
    QCOMPARE(mg->dataCount(), n + 1);
    QCOMPARE(mg->componentValueAt(0, n), 1.0);
}

static QCPGraph* rampGraph(QCustomPlot* plot, int rows, int columns = 1)
{
    const auto rowCount = static_cast<std::size_t>(rows);
    std::vector<double> keys(rowCount, 0.0);
    std::vector<std::vector<double>> values(static_cast<std::size_t>(columns),
                                            std::vector<double>(rowCount, 0.0));
    for (int i = 0; i < rows; ++i)
    {
        keys[std::size_t(i)] = i;
        for (int c = 0; c < columns; ++c)
            values[std::size_t(c)][std::size_t(i)] = 10.0 * i + c;
    }
    auto* graph = plot->add<QCPGraph>().get();
    graph->setData(std::move(keys), std::move(values));
    return graph;
}

static QVector<double> keysOf(const QCPGraph* graph)
{
    QVector<double> keys;
    for (int i = 0; i < graph->dataCount(); ++i)
        keys.append(graph->dataMainKey(i));
    return keys;
}

void TestGraph::removeDataBeforeKeepsTheRest()
{
    auto* mg = rampGraph(mPlot, 6, 2);
    const quint64 revision = mg->dependencyRevision();
    mg->removeDataBefore(2.0); // 2.x: keys below 2 go, 2 stays
    QCOMPARE(keysOf(mg), (QVector<double>{2, 3, 4, 5}));
    QCOMPARE(mg->componentValueAt(0, 0), 20.0);
    QCOMPARE(mg->componentValueAt(1, 3), 51.0);
    QVERIFY2(mg->dependencyRevision() != revision, "the pipeline does not see the removal");

    const quint64 settled = mg->dependencyRevision();
    mg->removeDataBefore(-5.0);
    QCOMPARE(mg->dataCount(), 4);
    QCOMPARE(mg->dependencyRevision(), settled); // nothing removed, nothing new to draw
}

void TestGraph::removeDataAfterKeepsTheRest()
{
    auto* mg = rampGraph(mPlot, 6);
    mg->removeDataAfter(3.0); // 2.x: keys above 3 go, 3 stays
    QCOMPARE(keysOf(mg), (QVector<double>{0, 1, 2, 3}));
    QCOMPARE(mg->componentValueAt(0, 3), 30.0);
    mg->removeDataAfter(-1.0);
    QCOMPARE(mg->dataCount(), 0);
    mg->addData(7.0, 70.0); // the emptied graph still owns its source
    QCOMPARE(keysOf(mg), (QVector<double>{7}));
}

// A NaN key compares with nothing, so it would remove nothing and say nothing.
void TestGraph::removingAtANaNKeyIsAMisuse()
{
    const MisuseScope misuse;
    auto* mg = rampGraph(mPlot, 6);
    mg->removeDataBefore(qQNaN());
    mg->removeDataAfter(qQNaN());
    mg->removeData(qQNaN(), 3.0);
    mg->removeData(1.0, qQNaN());
    QCOMPARE(MisuseScope::count(), std::size_t(4));
    QCOMPARE(mg->dataCount(), 6);
}

void TestGraph::removeDataRangeKeepsTheRest()
{
    auto* mg = rampGraph(mPlot, 6, 2);
    mg->removeData(1.0, 3.0); // 2.x: both bounds included
    QCOMPARE(keysOf(mg), (QVector<double>{0, 4, 5}));
    QCOMPARE(mg->componentValueAt(1, 1), 41.0);
    mg->removeData(4.5, 4.6);
    QCOMPARE(mg->dataCount(), 3);
    mg->removeData(5.0, 0.0); // a reversed range holds nothing
    QCOMPARE(mg->dataCount(), 3);
}

void TestGraph::removeOnAViewIsAMisuse()
{
    MisuseScope misuse;
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> keys = {0.0, 1.0, 2.0};
    std::vector<double> values = {10.0, 20.0, 30.0};
    mg->viewData(std::span<const double>(keys),
                 std::vector<std::span<const double>>{std::span<const double>(values)},
                 qcp::unowned);
    mg->removeDataBefore(1.0);
    mg->removeDataAfter(1.0);
    mg->removeData(0.0, 1.0);
    QCOMPARE(MisuseScope::count(), std::size_t(3));
    QCOMPARE(mg->dataCount(), 3);

    auto* waterfall = mPlot->add<QCPWaterfallGraph>().get();
    waterfall->setData(std::vector<double>{0.0, 1.0}, std::vector<std::vector<double>>{{1.0, 2.0}});
    waterfall->removeDataBefore(1.0);
    QCOMPARE(MisuseScope::count(), std::size_t(4));
    QCOMPARE(waterfall->dataCount(), 2);

    auto* empty = mPlot->add<QCPGraph>().get();
    empty->removeDataBefore(1.0); // nothing to remove: 2.x did nothing either
    QCOMPARE(MisuseScope::count(), std::size_t(4));
}

void TestGraph::aRollingWindowStaysBounded()
{
    // 2.x's real-time demo: append the new point, drop what fell out of the window.
    constexpr int window = 100;
    auto* mg = mPlot->add<QCPGraph>().get();
    for (int i = 0; i < 1'000; ++i)
    {
        mg->addData(double(i), qSin(i * 0.1));
        mg->removeDataBefore(double(i - window + 1));
        QVERIFY(mg->dataCount() <= window);
    }
    QCOMPARE(mg->dataCount(), window);
    QCOMPARE(mg->dataMainKey(0), double(1'000 - window));
    QCOMPARE(mg->dataMainKey(window - 1), 999.0);
}

void TestGraph::aBusyRemoveGoesThroughTheDeferredSwap()
{
    // The removal edits the staged source; the displayed one keeps its rows until the swap.
    auto* mg = mPlot->add<QCPGraph>().get();
    constexpr int n = 120'000;
    std::vector<double> keys(n), values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[std::size_t(i)] = i;
        values[std::size_t(i)] = qSin(i * 0.001);
    }
    mg->setData(std::move(keys), std::vector<std::vector<double>>{std::move(values)});
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(mg->hasRenderedRange(), 10'000);

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    mg->setDeferredDataSwap(true);
    std::vector<double> keys2(n), values2(n);
    for (int i = 0; i < n; ++i)
    {
        keys2[std::size_t(i)] = i;
        values2[std::size_t(i)] = qSin(i * 0.001);
    }
    // A new source stages a job while the old rows stay displayed.
    mg->setData(std::move(keys2), std::vector<std::vector<double>>{std::move(values2)});
    QVERIFY(mg->pipeline().isBusy());
    const auto* displayed = mg->dataSource().get();

    mg->removeDataBefore(1'000.0);
    QVERIFY2(mg->hasPendingData(), "a busy removal skipped the deferred swap");
    QCOMPARE(mg->dataSource(), displayed);
    QCOMPARE(mg->dataCount(), n); // the rows the job reads are untouched until the swap

    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QVERIFY(mg->commitPendingData());
    QCOMPARE(mg->dataCount(), n - 1'000);
    QCOMPARE(mg->dataMainKey(0), 1'000.0);
}

void TestGraph::removeWithAPendingSwapEditsTheStagedSource()
{
    auto* mg = rampGraph(mPlot, 2);
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    mg->setDeferredDataSwap(true);
    mg->setData(std::vector<double>{10.0, 20.0, 30.0}, std::vector<std::vector<double>>{{1.0, 2.0, 3.0}});
    QVERIFY(mg->hasPendingData());
    const auto staged = mg->mPendingSource;

    mg->removeDataAfter(15.0);
    QCOMPARE(staged->size(), 1);
    QCOMPARE(mg->dataSource()->size(), 2); // the displayed geometry waits for the swap

    QVERIFY(mg->commitPendingData());
    QCOMPARE(keysOf(mg), (QVector<double>{10}));
}

namespace {
constexpr int kResampledRows = 120'000;

//! Blocks the pipeline thread (see OnePipelineThread) until open(): the jobs submitted after the
//! gate wait in the queue, which runs jobs and gates in the order they came.
class PipelineGate
{
public:
    explicit PipelineGate(QCustomPlot* plot)
    {
        plot->pipelineScheduler()->submit(QCPPipelineScheduler::Priority::Heavy,
                                          [gate = mGate] { gate->acquire(); });
    }
    ~PipelineGate() { open(); }
    Q_DISABLE_COPY_MOVE(PipelineGate)

    void open()
    {
        if (std::exchange(mClosed, false))
            mGate->release();
    }

private:
    std::shared_ptr<QSemaphore> mGate = std::make_shared<QSemaphore>();
    bool mClosed = true;
};

class OnePipelineThread
{
public:
    OnePipelineThread() { QCustomPlot::setMaxPipelineThreads(1); }
    ~OnePipelineThread() { QCustomPlot::setMaxPipelineThreads(mPrevious); }
    Q_DISABLE_COPY_MOVE(OnePipelineThread)

private:
    const int mPrevious = QCustomPlot::maxPipelineThreads();
};

const QCPGrowableDataSource& ownedRows(const QCPGraph* graph)
{
    return dynamic_cast<const QCPGrowableDataSource&>(*graph->editedDataSource().get());
}

//! Whether \a edit moved the rows: a removal at the front only moves the first one.
bool movesRows(const QCPGraph* graph, const std::function<void()>& edit)
{
    const double* rows = ownedRows(graph).rawKeyData();
    const qsizetype firstRow = ownedRows(graph).firstRowNumber();
    edit();
    return ownedRows(graph).rawKeyData() != rows + (ownedRows(graph).firstRowNumber() - firstRow);
}

} // namespace

// The number of rows of each job's summary once it has landed: those it read, when the graph refused
// it, or those the graph has brought it to.
std::shared_ptr<std::vector<qsizetype>> TestGraph::rowsOfLandedJobs(QCPGraph* graph)
{
    auto counts = std::make_shared<std::vector<qsizetype>>();
    connect(&graph->pipeline(), &QCPGraphPipeline::finished, graph, [graph, counts]
            {
                const auto* left = std::any_cast<qcp::algo::RowSummary>(&graph->pipeline().cache());
                counts->push_back(left ? left->rowCount : graph->mL1Cache->rowCount);
            });
    return counts;
}

void TestGraph::appendsWhileAJobRunsMakeRoomOnce()
{
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    auto* mg = rampGraph(mPlot, kResampledRows);
    QVERIFY(mg->pipeline().isBusy());
    const auto rowsLanded = rowsOfLandedJobs(mg);
    const auto* source = mg->dataSource().get();
    QSignalSpy committed(mg, &QCPGraph::dataCommitted);

    for (int i = 0; i < 100; ++i)
        QCOMPARE(movesRows(mg, [&] { mg->addData(kResampledRows + i, double(i)); }), i == 0);

    QCOMPARE(mg->dataSource().get(), source);
    QCOMPARE(committed.count(), 100);
    QCOMPARE(mg->dataCount(), kResampledRows + 100);
    for (int i = 0; i < 100; ++i)
        QCOMPARE(mg->componentValueAt(0, kResampledRows + i), double(i));

    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QCOMPARE(*rowsLanded, (std::vector<qsizetype> { kResampledRows + 100 }));
}

void TestGraph::frontRemovalsWhileAJobRunsMoveNoRow()
{
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    auto* mg = rampGraph(mPlot, kResampledRows);
    const auto rowsLanded = rowsOfLandedJobs(mg);
    const auto* source = mg->dataSource().get();

    for (int i = 0; i < 100; ++i)
        QVERIFY(!movesRows(mg, [&] { mg->removeDataBefore(i + 1.0); }));

    QCOMPARE(mg->dataSource().get(), source);
    QCOMPARE(mg->dataCount(), kResampledRows - 100);
    QCOMPARE(mg->dataMainKey(0), 100.0);

    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QCOMPARE(*rowsLanded, (std::vector<qsizetype> { kResampledRows - 100 }));
}

void TestGraph::editsInTheMiddleWhileAJobRuns()
{
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    auto* mg = rampGraph(mPlot, kResampledRows);
    const auto rowsLanded = rowsOfLandedJobs(mg);
    const auto* source = mg->dataSource().get();

    mg->addData(0.5, -1.0);
    mg->removeData(1000, 1999);
    mg->removeDataAfter(kResampledRows - 101);

    QCOMPARE(mg->dataSource().get(), source);
    QCOMPARE(mg->dataCount(), kResampledRows - 1099);
    QCOMPARE(mg->componentValueAt(0, 1), -1.0);
    QCOMPARE(mg->dataMainKey(1001), 2000.0);

    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QCOMPARE(*rowsLanded, (std::vector<qsizetype> { kResampledRows, kResampledRows - 1099 }));
}

using GraphEdit = std::function<void(QCPGraph*, int)>;
Q_DECLARE_METATYPE(GraphEdit)

void TestGraph::waitingJobsHoldNoRows_data()
{
    QTest::addColumn<bool>("inAPlot");
    QTest::addColumn<GraphEdit>("edit");
    QTest::addColumn<int>("expectedMoves");
    const GraphEdit lateRow = [](QCPGraph* graph, int i) { graph->addData(i + 0.5, -1.0); };
    const GraphEdit tailCut = [](QCPGraph* graph, int i)
    { graph->removeDataAfter(kResampledRows - 2.0 - i); };
    const GraphEdit removal = [](QCPGraph* graph, int i) { graph->removeData(2.0 * i + 1, 2.0 * i + 2); };
    QTest::newRow("late rows, behind a job") << true << lateRow << 1;
    QTest::newRow("tail cuts, behind a job") << true << tailCut << 1;
    QTest::newRow("removals, behind a job") << true << removal << 1;
    QTest::newRow("late rows, outside a plot") << false << lateRow << 1; // no room behind the rows of setData()
    QTest::newRow("tail cuts, outside a plot") << false << tailCut << 0;
    QTest::newRow("removals, outside a plot") << false << removal << 0;
}

// Only a job that has started reads the rows: an edit moves them once for it, whatever waits.
void TestGraph::waitingJobsHoldNoRows()
{
    QFETCH(bool, inAPlot);
    QFETCH(GraphEdit, edit);
    QFETCH(int, expectedMoves);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    std::vector<double> rows(kResampledRows);
    std::iota(rows.begin(), rows.end(), 0.0);
    auto built = std::make_unique<QCPGraph>();
    auto* mg = built.get();
    if (inAPlot)
        mg = mPlot->add(std::move(built)).get();
    mg->setData(rows, rows);
    QVERIFY(mg->pipeline().isBusy());
    QCOMPARE(mg->pipeline().waitsForScheduler(), !inAPlot);

    int moves = 0;
    for (int i = 0; i < 100; ++i)
        moves += movesRows(mg, [&] { edit(mg, i); });
    QCOMPARE(moves, expectedMoves);
}

namespace {
constexpr int kBigRows = 300'000; // enough for a worker to make the room

//! Appends \a count rows of rampGraph()'s line.
void appendRamp(QCPGraph* graph, int count)
{
    const QCPDataSource& rows = ownedRows(graph);
    const double next = rows.empty() ? 0 : rows.keyAt(rows.size() - 1) + 1;
    QVector<double> keys(count);
    std::iota(keys.begin(), keys.end(), next);
    QVector<double> values(count);
    std::ranges::transform(keys, values.begin(), [](double key) { return 10.0 * key; });
    graph->addData(keys, values, true);
}

//! Whether \a graph holds rampGraph()'s line from key \a first to key \a last.
bool holdsRamp(const QCPGraph* graph, qsizetype first, qsizetype last)
{
    const QCPDataSource& rows = ownedRows(graph);
    if (rows.size() != last - first + 1)
        return false;
    for (qsizetype i = 0; i < rows.size(); ++i)
        if (rows.keyAt(i) != double(first + i) || rows.valueAt(0, i) != 10.0 * double(first + i))
            return false;
    return true;
}

constexpr int kRowsThatNeedRoom = 30'000; // appended to drawnBigRamp(), they start the copy

//! A graph of kBigRows + 1 rows, drawn, with room for less than a quarter more.
QCPGraph* drawnBigRamp(QCustomPlot* plot)
{
    auto* graph = rampGraph(plot, kBigRows);
    appendRamp(graph, 1);
    if (!QTest::qWaitFor([&] { return !graph->pipeline().isBusy(); }, 10'000))
        return nullptr;
    plot->xAxis->setRange(0, kBigRows);
    plot->yAxis->setRange(0, 10.0 * kBigRows);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    return graph;
}
} // namespace

void TestGraph::roomIsMadeAheadOnAWorker()
{
    auto* mg = rampGraph(mPlot, kBigRows);
    QVERIFY(movesRows(mg, [&] { appendRamp(mg, 1000); })); // no room at all: at once

    int blocks = 1;
    const auto append = [&]
    {
        ++blocks;
        return !movesRows(mg, [&] { appendRamp(mg, 1000); });
    };
    for (int copies = 0; copies < 2; ++copies)
    {
        for (int i = 0; i < 1000 && !mg->mRoomCopyRuns; ++i)
            QVERIFY(append());
        QVERIFY(mg->mRoomCopyRuns);
        for (int i = 0; i < 3; ++i)
            QVERIFY(append());
        QVERIFY(movesRows(mg, [&] { QTRY_VERIFY_WITH_TIMEOUT(!mg->mRoomCopyRuns, 10'000); }));
        QVERIFY(mg->mOwnedSource->room() > mg->dataCount() / 5);
    }
    QVERIFY(holdsRamp(mg, 0, kBigRows + 1000 * blocks - 1));
}

void TestGraph::aSmallWindowAtTheEndOfABigBuffer()
{
    constexpr int rows = 1'000'000;
    auto* mg = rampGraph(mPlot, rows);
    appendRamp(mg, 1); // now there is room for a quarter more
    const std::weak_ptr<qcp::RowBuffer> bigBuffer = mg->mOwnedSource->mBuffer;
    mg->removeDataBefore(rows + 1 - 1000);
    QCOMPARE(mg->dataCount(), 1000);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);

    int last = rows;
    for (int i = 0; i < 300; ++i)
    {
        appendRamp(mg, 1000);
        last += 1000;
        mg->removeDataBefore(last - 999);
    }
    QVERIFY(holdsRamp(mg, last - 999, last));
    QTRY_VERIFY_WITH_TIMEOUT(bigBuffer.expired(), 10'000);
    QVERIFY(mg->mOwnedSource->mBuffer->capacity() < 10'000);
}

void TestGraph::oneRoomCopyAtATime()
{
    auto* mg = drawnBigRamp(mPlot);
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    QVERIFY(!mg->mRoomCopyRuns);
    appendRamp(mg, kRowsThatNeedRoom);
    QVERIFY(mg->mRoomCopyRuns);
    const std::weak_ptr<qcp::RowBuffer> copied = mg->mOwnedSource->mBuffer;
    const auto holders = copied.use_count();
    mg->startRoomCopy();
    QCOMPARE(copied.use_count(), holders);

    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->mRoomCopyRuns, 10'000);
    QVERIFY(mg->mOwnedSource->mBuffer != copied.lock());
    QTRY_VERIFY_WITH_TIMEOUT(copied.expired(), 10'000);
}

// The copy was started ahead, with room for a quarter more.
void TestGraph::aFeedThatWaitsForACopyTooSmallAsksAgain()
{
    auto* mg = rampGraph(mPlot, kBigRows);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    mg->startRoomCopy();
    const QVector<double> block(kBigRows, kBigRows);
    mg->feed().addData(block, block);
    QCoreApplication::processEvents();
    QCOMPARE(mg->dataCount(), kBigRows);

    gate.open();
    QTRY_COMPARE_WITH_TIMEOUT(mg->dataCount(), 2 * kBigRows, 10'000);
    QVERIFY(mg->mOwnedSource->room() > kBigRows / 5); // a worker's copy: it has room for more behind the block
}

namespace {
constexpr qsizetype kMoreRowsThanMemoryHolds = std::numeric_limits<qsizetype>::max() / 8;
}

void TestGraph::aFeedDoesNotWaitAgainAfterAFailedCopy()
{
    auto* mg = rampGraph(mPlot, kBigRows);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    expectFailedWork();
    mg->startRoomCopy(kMoreRowsThanMemoryHolds);
    const PipelineGate gateAfterTheCopy(mPlot); // another copy would not be made
    const QCPGraphFeed feed = mg->feed();
    feed.addData(kBigRows, 10.0 * kBigRows);
    feed.addData(kBigRows + 1, 10.0 * (kBigRows + 1));
    QCoreApplication::processEvents();
    QCOMPARE(mg->dataCount(), kBigRows);

    gate.open();
    QTRY_COMPARE_WITH_TIMEOUT(mg->dataCount(), kBigRows + 2, 10'000);
    QVERIFY(holdsRamp(mg, 0, kBigRows + 1)); // the first append copied the rows itself
}

// The copy of the replaced rows fails when the graph has new ones already: theirs has not been tried.
void TestGraph::aFailedCopyOfReplacedRowsIsNotHeldAgainstTheNewOnes()
{
    auto* mg = rampGraph(mPlot, kBigRows);
    QVERIFY(QTest::qWaitFor([&] { return !mg->pipeline().isBusy(); }, 10'000));
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    expectFailedWork();
    mg->startRoomCopy(kMoreRowsThanMemoryHolds);
    const auto copyHasFailed = std::make_shared<QSemaphore>();
    const auto nextGate = std::make_shared<QSemaphore>();
    QCPPipelineScheduler::sharedPool()->start(
        [copyHasFailed, nextGate]
        {
            copyHasFailed->release();
            nextGate->acquire();
        });
    const auto openNextGate = qScopeGuard([nextGate] { nextGate->release(); });

    std::vector<double> rows(kBigRows);
    std::iota(rows.begin(), rows.end(), 0.0);
    mg->setData(rows, rows);
    mg->feed().addData(kBigRows, kBigRows);
    QCoreApplication::processEvents();
    gate.open();
    QVERIFY(copyHasFailed->tryAcquire(1, 10'000));
    for (int i = 0; i < 10; ++i)
        QCoreApplication::processEvents();
    QCOMPARE(mg->dataCount(), kBigRows); // it waits for a copy of the new rows

    nextGate->release();
    QTRY_COMPARE_WITH_TIMEOUT(mg->dataCount(), kBigRows + 1, 10'000);
}

// When the copy could not be started, the graph would else not know the rows it has.
void TestGraph::theGraphFollowsItsRowsBeforeItMakesRoom()
{
    auto* mg = drawnBigRamp(mPlot);
    QVERIFY(mg);
    std::vector<bool> copyRuns;
    connect(mg, &QCPGraph::dataCommitted, mPlot, [&] { copyRuns.push_back(mg->mRoomCopyRuns); });
    appendRamp(mg, kRowsThatNeedRoom);
    QCOMPARE(copyRuns, std::vector<bool> { false });
    QVERIFY(mg->mRoomCopyRuns);
}

using GraphSlot = std::function<void(QCustomPlot*, QCPGraph*)>;
Q_DECLARE_METATYPE(GraphSlot)

void TestGraph::aSlotActsBeforeTheRoomIsMade_data()
{
    QTest::addColumn<GraphSlot>("act");
    QTest::addColumn<qsizetype>("rows"); // -1: the graph is gone
    QTest::newRow("deletes the graph")
        << GraphSlot([](QCustomPlot* plot, QCPGraph* graph) { plot->take(QCPHandle<QCPGraph>(graph)).reset(); })
        << qsizetype(-1);
    QTest::newRow("replaces the data") << GraphSlot([](QCustomPlot*, QCPGraph* graph)
        {
            std::vector<double> rows(kBigRows);
            std::iota(rows.begin(), rows.end(), 0.0);
            graph->setData(rows, rows);
        }) << qsizetype(kBigRows);
    QTest::newRow("removes the data") << GraphSlot([](QCustomPlot*, QCPGraph* graph)
        { graph->setDataSource(std::shared_ptr<QCPDataSource>()); }) << qsizetype(0);
}

void TestGraph::aSlotActsBeforeTheRoomIsMade()
{
    QFETCH(GraphSlot, act);
    QFETCH(qsizetype, rows);
    const QPointer<QCPGraph> mg = drawnBigRamp(mPlot);
    QVERIFY(mg);
    connect(mg, &QCPGraph::dataCommitted, mPlot, [&] { act(mPlot, mg); }, Qt::SingleShotConnection);
    appendRamp(mg, kRowsThatNeedRoom);
    QCOMPARE(mg ? mg->dataCount() : -1, rows);
    QVERIFY2(!mg || !mg->mRoomCopyRuns, "room is made for rows that nothing was appended to");
}

void TestGraph::aUsersSourceNeverMakesItsCopy()
{
    const MisuseScope misuse;
    std::vector<double> rows(kBigRows);
    std::iota(rows.begin(), rows.end(), 0.0);
    auto* mg = mPlot->add<QCPGraph>().get();
    const auto source = std::make_shared<QCPGrowableDataSource>(rows, std::vector<std::vector<double>> { rows }, true);
    mg->setDataSource(source);
    mg->addData(kBigRows, 0.0);
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    mg->feed().addData(kBigRows, 0.0);
    QTRY_COMPARE(MisuseScope::count(), std::size_t(2)); // refused, it does not wait for room
    QVERIFY(!mg->mRoomCopyRuns);
    QCOMPARE(source->size(), kBigRows);
    QCOMPARE(source->room(), 0);
}

using DuringACopy = std::function<void(QCustomPlot*&, QCPGraph*, PipelineGate&)>;
Q_DECLARE_METATYPE(DuringACopy)

void TestGraph::aCopyLandsOnlyOnItsOwnRows_data()
{
    QTest::addColumn<DuringACopy>("act");
    QTest::addColumn<bool>("lands");
    QTest::addColumn<std::vector<double>>("firstValues"); // of the graph, none when it is gone
    QTest::addColumn<int>("rows");
    constexpr int rows = kBigRows + 1 + kRowsThatNeedRoom;
    using Values = std::vector<double>;
    const auto row = [](const char* name, bool lands, const Values& firstValues, int count,
                        const DuringACopy& act)
    { QTest::newRow(name) << act << lands << firstValues << count; };
    const auto newData = [](QCPGraph* graph) { graph->setData({ 0, 1, 2 }, { 5, 6, 7 }); };

    row("nothing", true, { 0, 10 }, rows, [](QCustomPlot*&, QCPGraph*, PipelineGate&) {});
    row("a rolling window", true, { 1000, 1010 }, rows - 99, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        {
            appendRamp(graph, 1);
            graph->removeDataBefore(100);
        });
    row("setData", false, { 5, 6, 7 }, 3,
        [newData](QCustomPlot*&, QCPGraph* graph, PipelineGate&) { newData(graph); });
    row("another source", false, { 8 }, 1, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        {
            graph->setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
                std::vector<double> { 1 }, std::vector<std::vector<double>> { { 8 } }));
        });
    row("a middle insert", false, { 0, -1, 10 }, rows + 1,
        [](QCustomPlot*&, QCPGraph* graph, PipelineGate&) { graph->addData(0.5, -1); });
    row("removeDataAfter", false, { 0, 10 }, 200'001,
        [](QCustomPlot*&, QCPGraph* graph, PipelineGate&) { graph->removeDataAfter(200'000); });
    row("a tail cut, then an append", false, { 0, 10 }, 200'002, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        {
            graph->removeDataAfter(200'000);
            appendRamp(graph, 1);
        });
    row("a swap", false, { 5, 6, 7 }, 3, [newData](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        {
            graph->setDeferredDataSwap(true);
            newData(graph);
            QVERIFY(graph->hasPendingData());
            QVERIFY(graph->commitPendingData());
        });
    row("a staged source", false, { 0, 10 }, rows, [newData](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        {
            graph->setDeferredDataSwap(true);
            newData(graph);
            QVERIFY(graph->hasPendingData()); // the displayed rows stay, but no edit reaches them
        });
    row("moved to another plot", true, { 0, 10 }, rows, [](QCustomPlot*& plot, QCPGraph* graph, PipelineGate&)
        {
            auto* other = new QCustomPlot(plot);
            QVERIFY(other->add(plot->take(QCPHandle<QCPGraph>(graph))));
        });
    row("removed", false, {}, 0, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        { QCPHandle<QCPGraph>(graph).remove(); });
    row("taken and deleted", false, {}, 0, [](QCustomPlot*& plot, QCPGraph* graph, PipelineGate&)
        { plot->take(QCPHandle<QCPGraph>(graph)).reset(); });
    row("plot deleted", false, {}, 0, [](QCustomPlot*& plot, QCPGraph*, PipelineGate& gate)
        {
            std::thread opener([&gate] // the plot waits for its running job, which waits for the gate
                               {
                                   QThread::msleep(20);
                                   gate.open();
                               });
            delete std::exchange(plot, nullptr);
            opener.join();
        });
}

void TestGraph::aCopyLandsOnlyOnItsOwnRows()
{
    QFETCH(DuringACopy, act);
    QFETCH(bool, lands);
    QFETCH(std::vector<double>, firstValues);
    QFETCH(int, rows);
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    const QPointer<QCPGraph> mg = drawnBigRamp(mPlot);
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    appendRamp(mg, kRowsThatNeedRoom);
    QVERIFY(mg->mRoomCopyRuns);
    const std::weak_ptr<qcp::RowBuffer> copied = mg->mOwnedSource->mBuffer;

    act(mPlot, mg, gate);
    auto source = mg ? mg->mOwnedSource : nullptr;
    const double* rowsBefore = source ? source->rawKeyData() : nullptr;
    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg || (!mg->mRoomCopyRuns && !mg->pipeline().isBusy()), 10'000);
    QCPPipelineScheduler::sharedPool()->waitForDone();
    QCoreApplication::processEvents();

    QCOMPARE(!mg, firstValues.empty());
    if (!mg)
    {
        source.reset(); // a removed graph was still there to give it
        QTRY_VERIFY_WITH_TIMEOUT(copied.expired(), 10'000);
        return;
    }
    QCOMPARE(mg->mOwnedSource, source);
    if (source)
        QCOMPARE(source->rawKeyData() != rowsBefore, lands);
    QCOMPARE(mg->dataCount(), rows);
    for (std::size_t i = 0; i < firstValues.size(); ++i)
        QCOMPARE(mg->componentValueAt(0, qsizetype(i)), firstValues[i]);
}

void TestGraph::appendsWhileAStagedJobRunsKeepTheDisplayedSource()
{
    auto* mg = rampGraph(mPlot, kResampledRows);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    mg->setDeferredDataSwap(true);
    const auto* displayed = mg->dataSource().get();
    const auto bins = mg->mL1Cache;
    QVERIFY(bins);
    QSignalSpy committed(mg, &QCPGraph::dataCommitted);

    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    std::vector<double> keys(kResampledRows), values(kResampledRows, 1.0);
    std::iota(keys.begin(), keys.end(), 0.0);
    mg->setData(std::move(keys), std::move(values));
    QVERIFY(mg->hasPendingData());

    const auto* staged = mg->editedDataSource().get();
    for (int i = 0; i < 100; ++i)
        mg->addData(kResampledRows + i, double(i));
    QCOMPARE(mg->editedDataSource().get(), staged);
    QCOMPARE(mg->dataSource().get(), displayed);
    QCOMPARE(mg->dataCount(), kResampledRows);
    QCOMPARE(mg->mL1Cache, bins);
    QCOMPARE(committed.count(), 0);

    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QCOMPARE(mg->dataSource().get(), displayed);
    QVERIFY(mg->commitPendingData());
    QCOMPARE(committed.count(), 1);
    QCOMPARE(mg->dataCount(), kResampledRows + 100);
    QCOMPARE(mg->componentValueAt(0, kResampledRows + 99), 99.0);
    QCOMPARE(mg->mL1Cache->rowCount, kResampledRows + 100);
}

void TestGraph::theJobOfARetiredGraphReadsItsSnapshot()
{
    // A retired pipeline is not busy: nothing it runs will be shown. Its job still reads the rows.
    const OnePipelineThread oneThread;
    auto* mg = rampGraph(mPlot, 100);
    mg->addData(100, 1000); // from here on there is room: the next append writes in place
    auto keysRead = std::make_shared<std::vector<double>>();
    mg->pipeline().setTransform(
        TransformKind::ViewportIndependent,
        [keysRead](const QCPDataSource& source, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource>
        {
            for (qsizetype i = 0; i < source.size(); ++i)
                keysRead->push_back(source.keyAt(i));
            return {};
        });
    PipelineGate gate(mPlot);
    mg->pipeline().setSource(mg->mOwnedSource);
    mg->pipeline().retire();
    QVERIFY(!mg->pipeline().isBusy());

    mg->addData(101, 1010);
    mg->removeDataBefore(10);
    mg->removeDataAfter(50);
    gate.open();
    QCPPipelineScheduler::sharedPool()->waitForDone();

    std::vector<double> expected(101);
    std::iota(expected.begin(), expected.end(), 0.0);
    QCOMPARE(*keysRead, expected);
    QCOMPARE(mg->dataCount(), 41);
}

void TestGraph::columnsAppendedToAnEmptySourceAreDrawn_data()
{
    QTest::addColumn<bool>("whileAJobRuns");
    QTest::newRow("idle") << false;
    QTest::newRow("while a job runs") << true;
}

void TestGraph::columnsAppendedToAnEmptySourceAreDrawn()
{
    QFETCH(bool, whileAJobRuns);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    auto* mg = whileAJobRuns ? rampGraph(mPlot, kResampledRows) : mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{}, std::vector<std::vector<double>>(3));

    const double row[] = { 1.0, 2.0, 3.0 };
    mg->addData(0.0, std::span<const double>(row));
    QCOMPARE(mg->componentCount(), 3);
}

namespace {
//! Whether a red pixel is drawn next to the data point (key, value).
bool drawnInRed(QCustomPlot* plot, double key, double value)
{
    const QImage image = renderOf(plot);
    const QPoint centre(qRound(plot->xAxis->coordToPixel(key)),
                        qRound(plot->yAxis->coordToPixel(value)));
    for (int dy = -3; dy <= 3; ++dy)
        for (int dx = -3; dx <= 3; ++dx)
            if (const QPoint at = centre + QPoint(dx, dy);
                image.rect().contains(at) && isRed(QColor::fromRgb(image.pixel(at))))
                return true;
    return false;
}

void show(QCustomPlot* plot, double lastKey)
{
    plot->xAxis->setRange(0, lastKey);
    plot->yAxis->setRange(0, 10.0 * lastKey); // the slope of rampGraph()
    plot->replot(QCustomPlot::rpImmediateRefresh);
}
} // namespace

namespace {
//! A red graph of kResampledRows rows, its bins on screen. The busy fade is off: it would dim the
//! red of a graph whose job is unfinished.
QCPGraph* shownRamp(QCustomPlot* plot)
{
    auto* graph = rampGraph(plot, kResampledRows);
    graph->setComponentPens({ QPen(Qt::red, 3) });
    graph->setBusyFadeAlpha(1.0);
    plot->show();
    if (!QTest::qWaitForWindowExposed(plot))
        return nullptr;
    if (!QTest::qWaitFor([&] { return !graph->pipeline().isBusy(); }, 10'000))
        return nullptr;
    show(plot, 2 * kResampledRows);
    return graph;
}

using Edit = std::function<void(QCPGraph*)>;

//! An edit the summary cannot follow: a row of rampGraph()'s line between two others.
void insertRow(QCPGraph* graph, int after = 0)
{
    const double key = after + 0.5;
    graph->addData(key, 10.0 * key);
}
} // namespace

Q_DECLARE_METATYPE(Edit)

// Whether the last frame drew the graph, in red next to the data point (key, value). An export
// resamples on the spot, so only the screen tells what is drawn while a job is unfinished. Without
// a QRhi there is no framebuffer to read: the recording the frame was made from answers alone.
bool TestGraph::shownInRed(QCPGraph* graph, double key, double value)
{
    if (graph->mCore.recordedPolylinePointCount() == 0)
        return false;
    QCustomPlot* plot = graph->parentPlot();
    const QImage frame = plot->grabFramebuffer();
    if (frame.isNull())
        return true;
    const QPoint centre(qRound(plot->xAxis->coordToPixel(key)),
                        qRound(plot->yAxis->coordToPixel(value)));
    for (int dy = -3; dy <= 3; ++dy)
        for (int dx = -3; dx <= 3; ++dx)
            if (const QPoint at = centre + QPoint(dx, dy);
                plot->rect().contains(at) && isRed(colourAt(frame, at)))
                return true;
    return false;
}

void TestGraph::theOldBinsAreShownUntilTheJobLands_data()
{
    QTest::addColumn<bool>("swap");
    QTest::addColumn<Edit>("edit");
    const Edit once = [](QCPGraph* graph) { insertRow(graph); };
    const Edit thrice = [](QCPGraph* graph)
    {
        for (int i = 0; i < 3; ++i)
            insertRow(graph, i);
    };
    const Edit fed = [](QCPGraph* graph)
    {
        std::thread([feed = graph->feed()] { feed.addData(0.5, 5.0); }).join();
        QCoreApplication::processEvents();
    };
    const Edit removal = [](QCPGraph* graph) { graph->removeData(100, 200); };
    for (const bool swap : { false, true })
    {
        const char* mode = swap ? "swap on" : "swap off";
        QTest::addRow("one insert, %s", mode) << swap << once;
        QTest::addRow("three inserts, %s", mode) << swap << thrice;
        QTest::addRow("a feed, %s", mode) << swap << fed;
        QTest::addRow("a removal, %s", mode) << swap << removal;
    }
}

void TestGraph::theOldBinsAreShownUntilTheJobLands()
{
    QFETCH(bool, swap);
    QFETCH(Edit, edit);
    constexpr double middle = kResampledRows / 2;
    const OnePipelineThread oneThread;
    rampGraph(mPlot, 2); // a graph that can always draw: its layer never keeps an old picture
    auto* mg = shownRamp(mPlot);
    QVERIFY(mg);
    mg->setDeferredDataSwap(swap);
    QVERIFY(shownInRed(mg, middle, 10.0 * middle));

    PipelineGate gate(mPlot);
    edit(mg);
    QVERIFY(mg->pipeline().isBusy());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!mg->mL1Cache);
    QVERIFY2(shownInRed(mg, middle, 10.0 * middle), "the line left the screen");

    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy() && !mg->hasPendingData(), 10'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL1Cache);
    QVERIFY(shownInRed(mg, middle, 10.0 * middle));
}

void TestGraph::anExportWhileAJobRunsDrawsTheEditedRows()
{
    constexpr double removed = kResampledRows / 4;
    constexpr double kept = 3 * kResampledRows / 4;
    const OnePipelineThread oneThread;
    auto* mg = rampGraph(mPlot, 2 * kResampledRows);
    mg->setComponentPens({ QPen(Qt::red, 3) });
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    show(mPlot, 2 * kResampledRows);
    QVERIFY(mg->mL2Result);

    PipelineGate gate(mPlot);
    mg->removeData(-1, kResampledRows / 2);
    QVERIFY(mg->mL2Result);
    QVERIFY(drawnInRed(mPlot, kept, 10.0 * kept));
    QVERIFY(!drawnInRed(mPlot, removed, 10.0 * removed));
    show(mPlot, 2 * kResampledRows);
    QVERIFY(shownInRed(mg, kept, 10.0 * kept)); // the export took nothing from the screen
}

// The old bins say which rows they came from, and the rows have moved since.
void TestGraph::theOldBinsTakeNoColourFromTheEditedRows()
{
    const OnePipelineThread oneThread;
    auto* mg = shownRamp(mPlot);
    QVERIFY(mg);
    mg->setColorValues(std::vector<double>(kResampledRows, 1.0));
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL2HasOrigin);
    mg->setSelectable(QCP::stDataRange);
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(kResampledRows / 2, kResampledRows)));

    PipelineGate gate(mPlot);
    mg->removeData(-1, kResampledRows / 10);
    mg->setColorValues(std::vector<double>(std::size_t(mg->dataCount()), 1.0));
    QVERIFY(mg->hasColorValues());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL2Result);
    QVERIFY(!mg->mL2HasOrigin);
    QVERIFY(mg->mCore.recordedPolylinePointCount() > 0);

    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL2HasOrigin);
}

void TestGraph::aReplacedSourceTakesItsBinsAway()
{
    const OnePipelineThread oneThread;
    auto* mg = shownRamp(mPlot);
    QVERIFY(mg);
    PipelineGate gate(mPlot);
    insertRow(mg);
    QVERIFY(mg->mL2Result);

    std::vector<double> keys(kResampledRows);
    std::iota(keys.begin(), keys.end(), 0.0);
    mg->setData(std::move(keys), std::vector<double>(kResampledRows, 1.0));
    QVERIFY(!mg->mL2Result);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!mg->canProduceContent());
}

void TestGraph::aFillFollowsItsLinesOnScreenAndInAnExport_data()
{
    QTest::addColumn<bool>("exportFirst");
    QTest::newRow("a frame, then an export") << false;
    QTest::newRow("an export, then a frame") << true;
}

// The band records what its lines draw: the old bins on screen, the edited rows in an export.
void TestGraph::aFillFollowsItsLinesOnScreenAndInAnExport()
{
    QFETCH(bool, exportFirst);
    constexpr int rows = 2 * kResampledRows; // half of them still needs a summary
    constexpr double removed = rows / 4;
    constexpr double kept = 3 * rows / 4;
    const OnePipelineThread oneThread;
    auto* upper = rampGraph(mPlot, rows);
    auto* lower = rampGraph(mPlot, rows);
    for (QCPGraph* line : { upper, lower })
    {
        line->setComponentPens({ QPen(Qt::blue, 1) });
        line->setBusyFadeAlpha(1.0);
    }
    std::vector<double> keys(rows);
    std::iota(keys.begin(), keys.end(), 0.0);
    lower->setData(std::move(keys), std::vector<double>(rows, 0.0));
    const QCPHandle<QCPFillBetween> band = mPlot->axisRect()->fillBetween(
        QCPHandle<QCPGraph>(upper), QCPHandle<QCPGraph>(lower), { .brush = QBrush(Qt::red) });
    QVERIFY(band);
    mPlot->show();
    QVERIFY(QTest::qWaitForWindowExposed(mPlot));
    QTRY_VERIFY_WITH_TIMEOUT(!upper->pipeline().isBusy() && !lower->pipeline().isBusy(), 10'000);
    show(mPlot, rows);

    const auto bandStart = [&]
    {
        for (const qcp::QCPDrawCommand& command : band->mCore.recordedList().commands)
            if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
                return fill->upper->front().x();
        return std::numeric_limits<double>::infinity();
    };
    const auto onScreen = [&](double key)
    {
        const QImage frame = mPlot->grabFramebuffer();
        return frame.isNull() ? bandStart() <= key : isRed(colourAt(frame, pixelOf(mPlot, key, 5.0 * key)));
    };
    QVERIFY(onScreen(removed));
    QVERIFY(onScreen(kept));

    PipelineGate gate(mPlot);
    upper->removeData(-1, rows / 2);
    if (!exportFirst)
    {
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QVERIFY(onScreen(removed));
    }
    QVERIFY(!upper->mL1Cache);

    QCOMPARE(mPlot->size(), QSize(400, 300)); // renderOf() exports at the widget's size
    const QImage exported = renderOf(mPlot);
    QVERIFY2(!isRed(colourAt(exported, pixelOf(mPlot, removed, 5.0 * removed))),
             "the export filled rows that are gone");
    QVERIFY(isRed(colourAt(exported, pixelOf(mPlot, kept, 5.0 * kept))));

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(onScreen(removed), "the export left its band on the screen");
    QVERIFY(onScreen(kept));
}

void TestGraph::rowsAtOneKeyAreDrawnRaw_data()
{
    QTest::addColumn<bool>("swap");
    QTest::addColumn<bool>("removal");
    QTest::newRow("removal, swap off") << false << true;
    QTest::newRow("removal, swap on") << true << true;
    QTest::newRow("setData, swap off") << false << false;
    QTest::newRow("setData, swap on") << true << false;
}

// Rows that all share one key span no range to bin: no summary will ever replace the old bins.
void TestGraph::rowsAtOneKeyAreDrawnRaw()
{
    QFETCH(bool, swap);
    QFETCH(bool, removal);
    constexpr double old = kResampledRows / 2;
    constexpr double wall = kResampledRows;
    std::vector<double> wallKeys(kResampledRows, wall);
    std::vector<double> wallValues(kResampledRows);
    for (int i = 0; i < kResampledRows; ++i)
        wallValues[std::size_t(i)] = 20.0 * i;

    auto* mg = shownRamp(mPlot);
    QVERIFY(mg);
    if (removal)
    {
        mg->addData(QVector<double>(wallKeys.begin(), wallKeys.end()),
                    QVector<double>(wallValues.begin(), wallValues.end()), true);
        QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
    }
    mg->setDeferredDataSwap(swap);
    if (removal)
        mg->removeDataBefore(wall);
    else
        mg->setData(std::move(wallKeys), std::move(wallValues));
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy() && !mg->hasPendingData(), 10'000);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(mg->dataCount(), kResampledRows);
    QVERIFY(!mg->mL2Result);
    QVERIFY(shownInRed(mg, wall, 5.0 * wall));
    if (!mPlot->grabFramebuffer().isNull())
        QVERIFY(!shownInRed(mg, old, 10.0 * old));

    mg->addData(2.0 * wall, 0.0); // a second key: a range to bin again
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy() && !mg->hasPendingData(), 10'000);
    QVERIFY(mg->mL1Cache);
}

// The old bins cover the old view: another view or scale draws what they hold of it.
void TestGraph::theOldBinsSurviveAViewChange()
{
    constexpr double middle = kResampledRows / 2;
    const OnePipelineThread oneThread;
    auto* mg = shownRamp(mPlot);
    QVERIFY(mg);
    PipelineGate gate(mPlot);
    insertRow(mg);
    for (const QCPRange& keys : { QCPRange(middle / 2, 1.5 * middle),
                                  QCPRange(-kResampledRows, 3.0 * kResampledRows) })
    {
        mPlot->xAxis->setRange(keys);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QVERIFY(shownInRed(mg, middle, 10.0 * middle));
    }
    mPlot->xAxis->setRange(1000, 2 * kResampledRows);
    mPlot->yAxis->setRange(1000, 20 * kResampledRows);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(shownInRed(mg, middle, 10.0 * middle));
    mPlot->xAxis->setScale(QCPScale::symlog(10.0)); // these bins mean nothing in another space
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!mg->mL2Result);
}

// --- A stream: rows appended, and removed at the front ---

namespace {
plain_summary::Rows presentRows(const QCPDataSource& source)
{
    plain_summary::Rows rows { {}, std::vector<plain_summary::Doubles>(std::size_t(source.columnCount())) };
    for (qsizetype i = 0; i < source.size(); ++i)
    {
        rows.keys.push_back(source.keyAt(i));
        for (int c = 0; c < source.columnCount(); ++c)
            rows.columns[std::size_t(c)].push_back(source.valueAt(c, i));
    }
    return rows;
}

double newestValue(const QCPGraph* graph)
{
    const QCPDataSource& rows = ownedRows(graph);
    return rows.valueAt(0, rows.size() - 1);
}

//! New data of the same kind, with other values.
void setNewRamp(QCPGraph* graph)
{
    std::vector<double> keys(kResampledRows + 50);
    std::iota(keys.begin(), keys.end(), 0.0);
    std::vector<double> values(keys.size());
    std::ranges::transform(keys, values.begin(), [](double key) { return 10.0 * key + 3; });
    graph->setData(std::move(keys), std::move(values));
}

//! Removes the first \a count rows of rampGraph()'s line.
void removeFront(QCPGraph* graph, int count)
{
    graph->removeDataBefore(ownedRows(graph).keyAt(count));
}

bool settles(const QCPGraph* graph)
{
    return QTest::qWaitFor([&] { return !graph->pipeline().isBusy() && !graph->hasPendingData(); }, 20'000);
}

//! A graph of rampGraph()'s line with its summary ready, on screen with room for as many rows again.
QCPGraph* summarisedRamp(QCustomPlot* plot, int rows)
{
    auto* graph = rampGraph(plot, rows);
    if (!settles(graph))
        return nullptr;
    show(plot, 2.0 * rows);
    return graph;
}
} // namespace

// What the summary on screen gets wrong about the rows the graph has now, or nothing.
QString TestGraph::staleness(const QCPGraph* graph)
{
    if (!graph->mL1Cache)
        return "no summary";
    const QCPGrowableDataSource& rows = ownedRows(graph);
    const QCPScale scale = qcp::algo::gapSpaceOf(graph->keyAxis()->scale());
    return plain_summary::staleness(*graph->mL1Cache, presentRows(rows), qsizetype(rows.firstRowNumber()), scale);
}

// The highest value of the line the last frame recorded, NaN without a line.
double TestGraph::highestDrawn(const QCPGraph* graph)
{
    double highest = qQNaN();
    for (const qcp::QCPDrawCommand& command : graph->mCore.recordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& point : *line->points)
                highest = std::fmax(highest, point.y());
    return highest;
}

double TestGraph::highestInANewFrame(QCPGraph* graph)
{
    graph->parentPlot()->replot(QCustomPlot::rpImmediateRefresh);
    return highestDrawn(graph);
}

void TestGraph::aStreamStartsNoJob()
{
    constexpr int batch = 1000;
    constexpr int batches = 200;
    auto* mg = summarisedRamp(mPlot, 1'000'000);
    QVERIFY(mg);
    const auto generation = mg->pipeline().currentGeneration();
    QSignalSpy committed(mg, &QCPGraph::dataCommitted);
    QSignalSpy busy(mg, &QCPGraph::busyChanged);
    QSignalSpy frames(mPlot, &QCustomPlot::afterReplot);

    for (int i = 0; i < batches; ++i)
        appendRamp(mg, batch);
    QCOMPARE(committed.count(), batches);
    QTRY_COMPARE(highestDrawn(mg), newestValue(mg));
    QVERIFY2(frames.count() <= 2, qPrintable(QString::number(frames.count())));

    for (int i = 0; i < batches; ++i)
    {
        removeFront(mg, batch);
        appendRamp(mg, batch);
        QVERIFY(!mg->pipeline().isBusy());
        QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    }
    QCOMPARE(committed.count(), 3 * batches);
    QCOMPARE(busy.count(), 0);
    QCOMPARE(mg->pipeline().currentGeneration(), generation);
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::aStreamOutsideAPlotStartsNoJob()
{
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    auto taken = mPlot->take(QCPHandle<QCPGraph>(mg));
    QVERIFY(taken);
    const auto generation = taken->pipeline().currentGeneration();
    appendRamp(taken.get(), 1000);
    removeFront(taken.get(), 500);
    QVERIFY(!taken->pipeline().waitsForScheduler());

    mPlot->add(std::move(taken));
    QCOMPARE(mg->pipeline().currentGeneration(), generation);
    QCOMPARE(staleness(mg), QString());
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
}

// The selection says rows, and the front that left moved them all.
void TestGraph::aSelectedRangeIsDrawnAtItsRowsInAStream()
{
    constexpr int removed = 10'000;
    const QCPDataRange selected(50'000, 80'000);
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    mg->setSelectable(QCP::stDataRange);
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 3));
    appendRamp(mg, 1000);
    removeFront(mg, removed);
    mg->setComponentSelection(0, QCPDataSelection(selected));
    show(mPlot, kResampledRows);
    QVERIFY(mg->mL1Cache && mg->mL2Result);

    std::vector<double> keys;
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command);
            line && line->pen.color() == QColor(Qt::blue))
            for (const QPointF& point : *line->points)
                keys.push_back(point.x());
    QVERIFY(!keys.empty());
    const auto [lower, upper] = std::ranges::minmax(keys);
    const double pixel = double(kResampledRows) / mPlot->axisRect()->width();
    QVERIFY(qAbs(lower - (selected.begin() + removed)) <= pixel);
    QVERIFY(qAbs(upper - (selected.end() + removed)) <= pixel);
}

void TestGraph::anEmptyAppendIsNoEdit()
{
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    const quint64 revision = mg->dependencyRevision();
    QSignalSpy committed(mg, &QCPGraph::dataCommitted);
    mg->addData(QVector<double>(), QVector<double>());
    QCOMPARE(committed.count(), 0);
    QCOMPARE(mg->dependencyRevision(), revision);
    QVERIFY(!mg->pipeline().isBusy());
}

void TestGraph::aGrowingGraphIsNeverBlank_data()
{
    QTest::addColumn<bool>("logKeys");
    QTest::newRow("linear") << false;
    QTest::newRow("log") << true;
}

void TestGraph::aGrowingGraphIsNeverBlank()
{
    QFETCH(bool, logKeys);
    constexpr int batch = 1000;
    constexpr int rows = 150'000;
    rampGraph(mPlot, 2); // a graph that can always draw: its layer never keeps an old picture
    if (logKeys)
        mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1, 1.1 * rows);
    mPlot->yAxis->setRange(0, 11.0 * rows);
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->addData(1.0, 10.0);
    while (mg->dataCount() < rows)
    {
        appendRamp(mg, batch);
        QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    }
    QVERIFY(!mg->pipeline().isBusy());
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::editsWhileAJobRuns_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::addColumn<bool>("anotherWaits");
    const Edit append = [](QCPGraph* graph) { appendRamp(graph, 77); };
    const Edit removal = [](QCPGraph* graph) { removeFront(graph, 33); };
    const Edit both = [=](QCPGraph* graph)
    {
        append(graph);
        removal(graph);
    };
    for (const bool waits : { false, true })
    {
        const char* jobs = waits ? "one more waiting" : "one job";
        QTest::addRow("appends, %s", jobs) << append << waits;
        QTest::addRow("front removals, %s", jobs) << removal << waits;
        QTest::addRow("both, %s", jobs) << both << waits;
    }
}

void TestGraph::editsWhileAJobRuns()
{
    QFETCH(Edit, edit);
    QFETCH(bool, anotherWaits);
    const auto editTenTimes = [&](QCPGraph* graph)
    {
        for (int i = 0; i < 10; ++i)
            edit(graph);
    };
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    auto* mg = rampGraph(mPlot, kResampledRows);
    PipelineGate secondGate(mPlot);
    editTenTimes(mg);
    if (anotherWaits)
    {
        setNewRamp(mg);
        editTenTimes(mg);
    }
    const auto generation = mg->pipeline().currentGeneration();
    QSignalSpy landed(&mg->pipeline(), &QCPGraphPipeline::finished);

    gate.open();
    QTRY_COMPARE_WITH_TIMEOUT(landed.count(), 1, 10'000);
    QCOMPARE(bool(mg->mL1Cache), !anotherWaits);
    editTenTimes(mg); // the waiting job has started by now
    secondGate.open();
    QVERIFY(settles(mg));
    QCOMPARE(mg->pipeline().currentGeneration(), generation);
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::anotherKindOfEditWhileAJobRuns()
{
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    auto* mg = rampGraph(mPlot, kResampledRows);
    PipelineGate secondGate(mPlot);
    for (int i = 0; i < 10; ++i)
        appendRamp(mg, 77);
    insertRow(mg);
    QSignalSpy landed(&mg->pipeline(), &QCPGraphPipeline::finished);

    gate.open();
    QTRY_COMPARE_WITH_TIMEOUT(landed.count(), 1, 10'000);
    QVERIFY2(!mg->mL1Cache, "a result from before the insert was used");
    secondGate.open();
    QVERIFY(settles(mg));
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::aBigBlockGoesToAJob_data()
{
    QTest::addColumn<int>("rows");
    QTest::newRow("a graph with a summary") << kResampledRows;
    QTest::newRow("a graph below the threshold") << qcp::algo::kResampleThreshold / 2;
}

void TestGraph::aBigBlockGoesToAJob()
{
    QFETCH(int, rows);
    const OnePipelineThread oneThread;
    rampGraph(mPlot, 2);
    auto* mg = summarisedRamp(mPlot, rows);
    QVERIFY(mg);
    show(mPlot, 500'000);
    const auto generation = mg->pipeline().currentGeneration();
    const double lastBefore = newestValue(mg);

    PipelineGate gate(mPlot);
    appendRamp(mg, 300'000);
    QVERIFY(mg->pipeline().isBusy());
    QCOMPARE(highestInANewFrame(mg), lastBefore);
    appendRamp(mg, 10);
    removeFront(mg, 1000);
    QCOMPARE(highestInANewFrame(mg), lastBefore);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(highestDrawn(mg), newestValue(mg)); // an export has every row
    QCOMPARE(highestInANewFrame(mg), lastBefore);

    gate.open();
    QVERIFY(settles(mg));
    QCOMPARE(mg->pipeline().currentGeneration(), generation + 1);
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::aBigBlockAloneWaitsForItsJob_data()
{
    QTest::addColumn<int>("rowsBefore");
    QTest::addColumn<double>("stillDrawn");
    QTest::newRow("no row before") << 0 << qQNaN();
    QTest::newRow("a few rows that leave") << 100 << 990.0;
    QTest::newRow("a big graph's rows that leave") << kResampledRows << 10.0 * (kResampledRows - 1);
}

// As after setData(): nothing new to draw yet, and the frame on the layer stays.
void TestGraph::aBigBlockAloneWaitsForItsJob()
{
    QFETCH(int, rowsBefore);
    QFETCH(double, stillDrawn);
    const OnePipelineThread oneThread;
    auto* mg = rampGraph(mPlot, rowsBefore);
    QVERIFY(settles(mg));
    show(mPlot, 500'000);
    PipelineGate gate(mPlot);
    appendRamp(mg, 300'000);
    if (rowsBefore > 0)
        removeFront(mg, rowsBefore + 5);
    QVERIFY(mg->pipeline().isBusy());
    QVERIFY2(mg->drawsBins(), "the raw rows are drawn");
    QCOMPARE(highestInANewFrame(mg), stillDrawn);

    gate.open();
    QVERIFY(settles(mg));
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    QCOMPARE(staleness(mg), QString());
}

// They span no range to bin, so no job is to come.
void TestGraph::aBigBlockOnOneKeyIsDrawnRaw()
{
    auto* mg = rampGraph(mPlot, 0);
    show(mPlot, 500'000);
    constexpr int rows = 300'000;
    QVector<double> values(rows);
    std::iota(values.begin(), values.end(), 1.0);
    mg->addData(QVector<double>(rows, 5.0), values, true);
    QVERIFY(!mg->pipeline().isBusy());
    QCOMPARE(highestInANewFrame(mg), double(rows));
}

void TestGraph::aJobWithoutASummaryGivesWayToNewerRows_data()
{
    QTest::addColumn<int>("streamed");
    QTest::addColumn<int>("jobsMore");
    QTest::newRow("read at once") << 1000 << 0;
    QTest::newRow("too many: one more job") << 400'000 << 1;
}

void TestGraph::aJobWithoutASummaryGivesWayToNewerRows()
{
    QFETCH(int, streamed);
    QFETCH(int, jobsMore);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>(kResampledRows, 0.0), std::vector<double>(kResampledRows, 0.0));
    const auto generation = mg->pipeline().currentGeneration();
    for (int i = 0; i < 5; ++i)
        appendRamp(mg, streamed / 5);

    gate.open();
    QVERIFY(settles(mg));
    QCOMPARE(mg->pipeline().currentGeneration(), generation + jobsMore);
    QCOMPARE(staleness(mg), QString());
    show(mPlot, streamed);
    QCOMPARE(highestDrawn(mg), newestValue(mg));
}

namespace {
//! Until the next edit, which sets the transform again.
void letJobsFail(QCPGraph* graph, const std::shared_ptr<std::atomic<int>>& jobs)
{
    graph->pipeline().setTransform(TransformKind::ViewportIndependent,
                                   [jobs](const QCPDataSource&, const ViewportParams&,
                                          std::any&) -> std::shared_ptr<QCPDataSource>
                                   {
                                       ++*jobs;
                                       throw std::bad_alloc();
                                   });
}

using JobLanded = std::function<void()>;

//! Appends 10 rows before each of \a landings failing jobs lands, and calls \a jobLanded while the
//! job after it is held back. The last job is let go too.
bool streamsWhileJobsFail(QCPGraph* graph, int landings,
                          const std::shared_ptr<std::atomic<int>>& jobs, const JobLanded& jobLanded)
{
    QCustomPlot* plot = graph->parentPlot();
    QSignalSpy landed(&graph->pipeline(), &QCPGraphPipeline::finished);
    auto gate = std::make_unique<PipelineGate>(plot);
    letJobsFail(graph, jobs);
    graph->pipeline().onDataChanged();
    for (int i = 1; i <= landings; ++i)
    {
        auto nextGate = std::make_unique<PipelineGate>(plot);
        appendRamp(graph, 10);
        letJobsFail(graph, jobs);
        gate->open();
        if (!QTest::qWaitFor([&] { return landed.count() == i; }, 10'000)
            || !graph->pipeline().isBusy())
            return false;
        gate = std::move(nextGate);
        jobLanded();
    }
    return true;
}
} // namespace

void TestGraph::failingJobsAreTriedAgainForNewerRowsOnly()
{
    constexpr int edits = 5;
    const OnePipelineThread oneThread;
    rampGraph(mPlot, 2); // the layer cannot keep its old frame for one graph
    auto* mg = summarisedRamp(mPlot, 300'000);
    QVERIFY(mg);
    mg->setSummary(nullptr);
    const auto jobs = std::make_shared<std::atomic<int>>(0);
    std::vector<double> drawn;
    std::vector<double> newest;
    const auto look = [&]
    {
        drawn.push_back(highestInANewFrame(mg));
        newest.push_back(newestValue(mg));
    };
    expectFailedWork(1 + edits);
    QVERIFY(streamsWhileJobsFail(mg, edits, jobs, look));
    QVERIFY(settles(mg));
    QTest::qWait(50);
    look();
    QCOMPARE(jobs->load(), 1 + edits);
    QCOMPARE(drawn, newest); // from the raw rows

    appendRamp(mg, 10); // its job works
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    QVERIFY(settles(mg));
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    QCOMPARE(staleness(mg), QString());
}

namespace {
struct Arrays
{
    std::vector<double> keys;
    std::vector<double> values;
};

//! rampGraph()'s line in arrays that somebody else owns, as the bindings give a graph.
std::shared_ptr<Arrays> rampArrays(int rows)
{
    auto arrays = std::make_shared<Arrays>();
    arrays->keys.resize(std::size_t(rows));
    std::iota(arrays->keys.begin(), arrays->keys.end(), 0.0);
    arrays->values.resize(arrays->keys.size());
    std::ranges::transform(arrays->keys, arrays->values.begin(), [](double key) { return 10.0 * key; });
    return arrays;
}

std::shared_ptr<QCPDataSource> viewOf(const std::shared_ptr<Arrays>& arrays)
{
    using Numbers = std::span<const double>;
    return std::make_shared<QCPSoADataSource<Numbers, Numbers>>(
        Numbers(arrays->keys), std::vector<Numbers> { arrays->values }, arrays);
}

//! Its source says itself when it has changed.
class SelfFedGraph final : public QCPGraph
{
public:
    void sourceHasChanged() { dataChanged(); }
};

//! A graph that views \a arrays, on screen. With \a staged, they wait behind the ones on screen.
SelfFedGraph* viewedRamp(QCustomPlot* plot, const std::shared_ptr<Arrays>& arrays, bool staged = false)
{
    auto* graph = plot->add(std::make_unique<SelfFedGraph>()).get();
    graph->setDataSource(viewOf(staged ? rampArrays(kResampledRows) : arrays));
    if (!settles(graph))
        return nullptr;
    show(plot, 2.0 * double(arrays->keys.size()));
    if (!staged)
        return graph;
    plot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    graph->setDeferredDataSwap(true);
    graph->setDataSource(viewOf(arrays));
    const bool isReady = QTest::qWaitFor([&] { return !graph->pipeline().isBusy(); }, 10'000);
    return isReady && graph->hasPendingData() ? graph : nullptr;
}

//! Appends through the feed as the Python bindings do.
void feedRamp(QCPGraph* graph, int count)
{
    qcp::detail::post<QCPGraph>(
        graph->feed(),
        [count](QCPGraph& fed)
        {
            if (qcp::detail::waitForOwnRows(fed, count) || !qcp::detail::ownRowsNow(fed, count))
                return;
            if (!qcp::detail::waitForRoom(fed, count))
                appendRamp(&fed, count);
        },
        std::source_location::current());
}
} // namespace

void TestGraph::theGraphKeepsItsSummaryWhenItTakesOverTheRows_data()
{
    QTest::addColumn<bool>("staged");
    QTest::addColumn<bool>("atOnce");
    QTest::newRow("displayed, by a worker") << false << false;
    QTest::newRow("displayed, at once") << false << true;
    QTest::newRow("staged, by a worker") << true << false;
    QTest::newRow("staged, at once") << true << true;
}

void TestGraph::theGraphKeepsItsSummaryWhenItTakesOverTheRows()
{
    QFETCH(bool, staged);
    QFETCH(bool, atOnce);
    constexpr int waiting = kBigRows; // more than the quarter that a copy has room for anyway
    auto arrays = rampArrays(kBigRows);
    const std::weak_ptr<Arrays> viewed = arrays;
    auto* mg = viewedRamp(mPlot, arrays, staged);
    QVERIFY(mg);
    arrays.reset();
    mg->setGapThreshold(3);
    QVERIFY(QTest::qWaitFor([&] { return !mg->pipeline().isBusy(); }, 10'000));
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(10, 20)));
    const auto summary = staged ? mg->mPendingL1.value() : mg->mL1Cache;
    QVERIFY(summary);
    const auto bins = mg->mL2Result;
    const auto generation = mg->pipeline().currentGeneration();
    QSignalSpy committed(mg, &QCPGraph::dataCommitted);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);

    if (atOnce)
        QVERIFY(qcp::detail::ownRowsNow(*mg, waiting));
    else
    {
        QVERIFY(qcp::detail::waitForOwnRows(*mg, waiting));
        QVERIFY(!mg->mOwnedSource);
        const auto copyHasEnded = std::make_shared<QSemaphore>();
        QCPPipelineScheduler::sharedPool()->start([copyHasEnded] { copyHasEnded->release(); });
        const PipelineGate gateAfterTheCopy(mPlot); // the job for a new summary does not end yet
        gate.open();
        QVERIFY(copyHasEnded->tryAcquire(1, 10'000));
        QTRY_VERIFY_WITH_TIMEOUT(!mg->mRoomCopyRuns, 10'000);
    }

    QVERIFY(mg->mOwnedSource);
    QCOMPARE(mg->editedDataSource().get(), mg->mOwnedSource.get());
    QCOMPARE(staged ? mg->mPendingL1.value() : mg->mL1Cache, summary);
    QCOMPARE(mg->mL2Result, bins);
    QCOMPARE(committed.count(), staged ? 0 : 1);
    QCOMPARE(mg->mOwnedSource->gapThreshold(), 3.0);
    QCOMPARE(mg->componentSelection(0).dataRange(), QCPDataRange(10, 20));
    QVERIFY(holdsRamp(mg, 0, kBigRows - 1));
    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(viewed.expired(), 10'000);
    QTRY_COMPARE(mg->pipeline().currentGeneration(), generation + 1); // the caller may have changed the values

    QVERIFY(!movesRows(mg, [&] { appendRamp(mg, waiting); }));
    QVERIFY(!mg->mRoomCopyRuns);
    if (staged)
    {
        QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
        committed.clear();
        QVERIFY(mg->commitPendingData());
        QCOMPARE(committed.count(), 1);
    }
    QVERIFY(settles(mg));
    QCOMPARE(staleness(mg), QString());
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
}

// Rows that somebody else can still see are copied by a removal at the end.
void TestGraph::theFirstRemovalDoesNotCopyTheRowsAgain()
{
    auto* mg = viewedRamp(mPlot, rampArrays(kBigRows));
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    const PipelineGate gate(mPlot); // no worker lets the copy go before the removal
    QVERIFY(qcp::detail::ownRowsNow(*mg, 0));
    QVERIFY(!movesRows(mg, [&] { mg->removeDataAfter(kBigRows - 11); }));
    QVERIFY(holdsRamp(mg, 0, kBigRows - 11));
}

void TestGraph::aJobOnTheViewedRowsStillCounts()
{
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDataSource(viewOf(rampArrays(kBigRows)));
    QVERIFY(mg->pipeline().isBusy());
    const auto generation = mg->pipeline().currentGeneration();
    QVERIFY(qcp::detail::ownRowsNow(*mg, 10));
    appendRamp(mg, 10);

    gate.open();
    QVERIFY(settles(mg));
    QCOMPARE(mg->pipeline().currentGeneration(), generation + 1); // one more, of the graph's own rows
    QCOMPARE(staleness(mg), QString());
    mg->setColorValues(std::vector<double>(std::size_t(mg->dataCount()), 1.0)); // a job that reads the graph's rows
    QVERIFY(mg->pipeline().isBusy());
    QVERIFY(settles(mg));
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::aJobWithoutASummaryIsNotTriedAgain_data()
{
    QTest::addColumn<bool>("throws");
    QTest::newRow("the job throws") << true;
    QTest::newRow("the rows share one key") << false;
}

void TestGraph::aJobWithoutASummaryIsNotTriedAgain()
{
    QFETCH(bool, throws);
    const auto arrays = rampArrays(kBigRows);
    if (!throws)
        std::ranges::fill(arrays->keys, 5.0);
    auto* mg = viewedRamp(mPlot, arrays);
    QVERIFY(mg);
    mg->setSummary(nullptr);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    const auto jobs = std::make_shared<std::atomic<int>>(0);
    if (throws)
    {
        expectFailedWork(2);
        letJobsFail(mg, jobs);
    }
    mg->pipeline().onDataChanged();
    const auto generation = mg->pipeline().currentGeneration();
    QVERIFY(qcp::detail::ownRowsNow(*mg, 0));
    QTRY_COMPARE(mg->pipeline().currentGeneration(), generation + 1);

    gate.open();
    QVERIFY(settles(mg));
    QTest::qWait(50);
    QCOMPARE(mg->pipeline().currentGeneration(), generation + 1);
    QCOMPARE(jobs->load(), throws ? 2 : 0);
    QCOMPARE(highestInANewFrame(mg), newestValue(mg)); // from the raw rows
}

void TestGraph::aStagedSourceIsTakenOverAfterItsSwap()
{
    auto* mg = viewedRamp(mPlot, rampArrays(kBigRows), true);
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    QVERIFY(qcp::detail::waitForOwnRows(*mg, 1));
    QVERIFY(mg->commitPendingData());
    QSignalSpy committed(mg, &QCPGraph::dataCommitted);

    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->mRoomCopyRuns, 10'000);
    QVERIFY(mg->mOwnedSource);
    QCOMPARE(mg->dataSource().get(), mg->mOwnedSource.get());
    QVERIFY(mg->mL1Cache);
    QCOMPARE(committed.count(), 1);
    QVERIFY(holdsRamp(mg, 0, kBigRows - 1));
}

void TestGraph::aFailedCopyIsNotTriedByAWorkerAgain()
{
    const auto arrays = rampArrays(kBigRows);
    auto* mg = viewedRamp(mPlot, arrays);
    QVERIFY(mg);
    std::swap(arrays->keys[1], arrays->keys[2]); // the caller changed them in place
    const auto* source = mg->dataSource().get();
    QSignalSpy committed(mg, &QCPGraph::dataCommitted);
    int runs = 0;
    qcp::detail::post<QCPGraph>(
        mg->feed(),
        [&runs](QCPGraph& fed)
        {
            if (!qcp::detail::waitForOwnRows(fed, 1))
                ++runs;
        },
        std::source_location::current());
    QTRY_COMPARE_WITH_TIMEOUT(runs, 1, 10'000); // released, and not held again
    QVERIFY(!mg->mRoomCopyRuns);
    QVERIFY(!qcp::detail::ownRowsNow(*mg, 1));
    QCOMPARE(mg->dataSource().get(), source);
    QVERIFY(!mg->mOwnedSource);
    QCOMPARE(committed.count(), 0);

    mg->setDataSource(viewOf(rampArrays(kBigRows)));
    QVERIFY(qcp::detail::waitForOwnRows(*mg, 1)); // other rows: they get their own try
}

// The copy is made of a snapshot, which has the threshold from before.
void TestGraph::aCopyOfAGrowableSourceGetsTheNewGapThreshold()
{
    const auto arrays = rampArrays(kBigRows);
    const auto source = std::make_shared<QCPGrowableDataSource>(
        arrays->keys, std::vector<std::vector<double>> { arrays->values }, true);
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDataSource(source);
    QVERIFY(settles(mg));
    const auto generation = mg->pipeline().currentGeneration();
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    QVERIFY(qcp::detail::waitForOwnRows(*mg, 1));
    mg->setGapThreshold(9);
    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->mRoomCopyRuns, 10'000);
    QVERIFY(mg->mOwnedSource && mg->mOwnedSource != source);
    QCOMPARE(mg->mOwnedSource->gapThreshold(), 9.0);
    QVERIFY(holdsRamp(mg, 0, kBigRows - 1));
    QTRY_COMPARE(mg->pipeline().currentGeneration(), generation + 1); // the owner may have changed the rows
}

void TestGraph::fewViewedRowsAreCopiedWithoutAWait()
{
    auto* mg = viewedRamp(mPlot, rampArrays(1000));
    QVERIFY(mg);
    const auto generation = mg->pipeline().currentGeneration();
    QVERIFY(!qcp::detail::waitForOwnRows(*mg, 1));
    QVERIFY(!mg->mRoomCopyRuns);
    QVERIFY(qcp::detail::ownRowsNow(*mg, 1));
    QVERIFY(mg->mOwnedSource);
    QVERIFY(holdsRamp(mg, 0, 999));
    QCoreApplication::processEvents();
    QCOMPARE(mg->pipeline().currentGeneration(), generation); // the raw rows are drawn: no summary is old
}

void TestGraph::aBigGraphThatDrawsItsRawRowsAsksForNoSummary()
{
    const auto arrays = rampArrays(kBigRows);
    std::ranges::fill(arrays->keys, 5.0); // one key: there is no summary
    auto* mg = viewedRamp(mPlot, arrays);
    QVERIFY(mg);
    const auto generation = mg->pipeline().currentGeneration();
    arrays->values[5] = 4e6;
    QVERIFY(qcp::detail::ownRowsNow(*mg, 0));
    QCoreApplication::processEvents();
    QCOMPARE(mg->pipeline().currentGeneration(), generation);
    QCOMPARE(highestInANewFrame(mg), 4e6);
}

void TestGraph::aGraphWithoutViewedRowsCopiesNothing()
{
    auto* empty = mPlot->add<QCPGraph>().get();
    auto* owner = rampGraph(mPlot, kBigRows);
    auto* waterfall = mPlot->add<QCPWaterfallGraph>().get();
    waterfall->setDataSource(viewOf(rampArrays(kBigRows)));
    for (QCPGraph* graph : { empty, owner, static_cast<QCPGraph*>(waterfall) })
    {
        const auto* source = graph->editedDataSource().get();
        QVERIFY(!qcp::detail::waitForOwnRows(*graph, 1));
        QVERIFY(qcp::detail::ownRowsNow(*graph, 1));
        QCOMPARE(graph->editedDataSource().get(), source);
        QVERIFY(!graph->mRoomCopyRuns);
    }
}

namespace {
//! What a caller may do with the arrays that a graph views: the keys stay sorted.
void changeInPlace(Arrays& arrays)
{
    for (double& key : arrays.keys)
        key += 0.25;
    for (std::size_t i = 0; i < arrays.values.size(); ++i)
        arrays.values[i] = i % 1000 == 500 ? 4e6 : -20.0 * double(i);
}

double highestRow(const QCPGraph* graph)
{
    const auto rows = presentRows(ownedRows(graph));
    return std::ranges::max(rows.columns.front());
}

//! Edits as the Python bindings do, directly or through the feed.
void firstEdit(QCPGraph* graph, bool throughTheFeed, const Edit& edit)
{
    if (!throughTheFeed)
    {
        const QCPEmissionScope scope;
        if (qcp::detail::ownRowsNow(*graph, 10))
            edit(graph);
        return;
    }
    qcp::detail::post<QCPGraph>(
        graph->feed(),
        [edit](QCPGraph& fed)
        {
            if (!qcp::detail::waitForOwnRows(fed, 10) && qcp::detail::ownRowsNow(fed, 10))
                edit(&fed);
        },
        std::source_location::current());
}
} // namespace

void TestGraph::valuesChangedInPlaceShowAfterTheFirstEdit_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::addColumn<bool>("throughTheFeed");
    QTest::addColumn<bool>("staged");
    QTest::addColumn<bool>("coloured");
    const std::vector<std::pair<const char*, Edit>> edits {
        { "an append", [](QCPGraph* graph) { graph->addData(2.0 * kBigRows, 7.0); } },
        { "a removal at the front", [](QCPGraph* graph) { graph->removeDataBefore(10); } },
        { "a removal at the end", [](QCPGraph* graph) { graph->removeDataAfter(kBigRows - 10); } },
        { "a removal of no row", [](QCPGraph* graph) { graph->removeDataBefore(-10); } }
    };
    for (const auto& [name, edit] : edits)
    {
        QTest::addRow("%s", name) << edit << false << false << false;
        QTest::addRow("%s, by feed", name) << edit << true << false << false;
        QTest::addRow("%s, staged", name) << edit << false << true << false;
        QTest::addRow("%s, staged, by feed", name) << edit << true << true << false;
        QTest::addRow("%s, coloured", name) << edit << false << false << true;
    }
}

void TestGraph::valuesChangedInPlaceShowAfterTheFirstEdit()
{
    QFETCH(Edit, edit);
    QFETCH(bool, throughTheFeed);
    QFETCH(bool, staged);
    QFETCH(bool, coloured);
    const auto arrays = rampArrays(kBigRows);
    rampGraph(mPlot, 2); // the layer cannot keep its old frame for one graph
    auto* mg = viewedRamp(mPlot, arrays, staged);
    QVERIFY(mg);
    if (coloured)
        mg->setColorValues(std::vector<double>(kBigRows, 1.0));
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    changeInPlace(*arrays);
    std::vector<double> drawn;
    connect(mPlot, &QCustomPlot::afterReplot, mg, [&] { drawn.push_back(highestDrawn(mg)); });
    firstEdit(mg, throughTheFeed, edit);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(mg->mOwnedSource && !mg->mFirstJobOnOwnRows && !mg->pipeline().isBusy(), 10'000);
    if (staged)
        QVERIFY(mg->commitPendingData());
    QVERIFY(settles(mg));

    QCOMPARE(staleness(mg), QString());
    QCOMPARE(highestInANewFrame(mg), highestRow(mg));
    QVERIFY(std::ranges::none_of(drawn, [](double highest) { return std::isnan(highest); }));
    disconnect(mPlot, nullptr, mg, nullptr);
}

// The copy is of the rows as they are now, the summary of those that a job has read before.
void TestGraph::rowsMergedIntoASharedSourceShowAfterTheFirstEdit()
{
    const auto arrays = rampArrays(kBigRows);
    const auto source = std::make_shared<QCPGrowableDataSource>(
        arrays->keys, std::vector<std::vector<double>> { arrays->values }, true);
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDataSource(source);
    QVERIFY(settles(mg));
    show(mPlot, 2.0 * kBigRows);
    QVERIFY(source->append(5.5, std::vector<double> { 4e6 })); // its owner does not tell the graph

    firstEdit(mg, false, [](QCPGraph* graph) { graph->addData(2.0 * kBigRows, 7.0); });
    QVERIFY(settles(mg));
    QCOMPARE(staleness(mg), QString());
    QCOMPARE(highestInANewFrame(mg), 4e6);
}

// Neither does the first one of a feed: the job for a new summary, which would share the rows, comes after it.
void TestGraph::theFirstRemovalOfAFeedDoesNotCopyTheRowsAgain()
{
    auto* mg = viewedRamp(mPlot, rampArrays(kBigRows));
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    std::optional<bool> moved;
    firstEdit(mg, true, [&](QCPGraph* graph)
        { moved = movesRows(graph, [&] { graph->removeDataAfter(kBigRows - 11); }); });
    QTRY_VERIFY(mg->mRoomCopyRuns);
    const PipelineGate gateAfterTheCopy(mPlot); // no job ends, and lets go of the rows, before the removal
    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(moved, 10'000);
    QCOMPARE(moved, std::optional(false));
    QVERIFY(holdsRamp(mg, 0, kBigRows - 11));
}

void TestGraph::anExportShowsTheChangedValuesAtOnce()
{
    const auto arrays = rampArrays(kBigRows);
    auto* mg = viewedRamp(mPlot, arrays);
    QVERIFY(mg);
    const auto highest = [&]
    {
        const auto rows = mg->drawnSource(true, 0.0);
        bool found = false;
        return rows->valueRange(0, found).upper;
    };
    QCOMPARE(highest(), 10.0 * (kBigRows - 1)); // an export keeps what it has made for the next one
    changeInPlace(*arrays);
    QVERIFY(qcp::detail::ownRowsNow(*mg, 1));
    QCOMPARE(highest(), 4e6);
    mg->addData(2.0 * kBigRows, 7.0);
    QCOMPARE(highest(), 4e6);
    QVERIFY(mg->busy()); // a caller who waits for the summary sees that there is one to wait for
}

// The job has read the arrays, and lands after the take-over.
void TestGraph::aJobFromBeforeTheChangeDoesNotHaveTheLastWord_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::newRow("after an append") << Edit([](QCPGraph* graph) { graph->addData(2.0 * kBigRows, 7.0); });
    QTest::newRow("before the new job is asked for") << Edit([](QCPGraph*) { });
}

void TestGraph::aJobFromBeforeTheChangeDoesNotHaveTheLastWord()
{
    QFETCH(Edit, edit);
    const auto arrays = rampArrays(kBigRows);
    auto* mg = viewedRamp(mPlot, arrays);
    QVERIFY(mg);
    mg->pipeline().onDataChanged();
    QCPPipelineScheduler::sharedPool()->waitForDone();
    QVERIFY(mg->pipeline().isBusy());
    changeInPlace(*arrays);
    firstEdit(mg, false, edit);
    QCoreApplication::processEvents(); // it lands
    QVERIFY(settles(mg));
    QCOMPARE(staleness(mg), QString());
    QCOMPARE(highestInANewFrame(mg), 4e6);
}

// Few rows need no summary, so none is asked for: the job that runs is of other rows, and is refused.
void TestGraph::fewRowsThatGrowDuringAnOlderJobAreDrawn_data()
{
    QTest::addColumn<bool>("staged");
    QTest::addColumn<int>("viewedRows");
    QTest::addColumn<Edit>("edit");
    const Edit append = [](QCPGraph* graph) { appendRamp(graph, 10); };
    const Edit removal = [](QCPGraph* graph) { graph->removeDataAfter(1000); };
    QTest::newRow("few viewed rows") << false << 1000 << append;
    QTest::newRow("few viewed rows, staged") << true << 1000 << append;
    const Edit bigAppend = [](QCPGraph* graph) { appendRamp(graph, 150'000); };
    QTest::newRow("few viewed rows, many added") << false << 1000 << bigAppend;
    QTest::newRow("few rows are left") << false << kBigRows << removal;
    QTest::newRow("few rows are left, staged") << true << kBigRows << removal;
}

void TestGraph::fewRowsThatGrowDuringAnOlderJobAreDrawn()
{
    QFETCH(bool, staged);
    QFETCH(int, viewedRows);
    QFETCH(Edit, edit);
    auto* mg = viewedRamp(mPlot, rampArrays(kBigRows), staged);
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    mg->setDataSource(viewOf(rampArrays(kBigRows)));
    QVERIFY(mg->pipeline().isBusy());
    mg->setDataSource(viewOf(rampArrays(viewedRows)));
    const auto generation = mg->pipeline().currentGeneration();
    firstEdit(mg, false, edit);
    QCoreApplication::processEvents();
    QCOMPARE(mg->hasPendingData(), staged);
    appendRamp(mg, 150'000);
    gate.open();
    QVERIFY(QTest::qWaitFor([&] { return !mg->pipeline().isBusy(); }, 10'000));
    if (staged)
        QVERIFY(mg->commitPendingData());
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    QCOMPARE(staleness(mg), QString());
    QCOMPARE(mg->pipeline().currentGeneration(), generation); // the rows were read at once
}

// The summary that was to be replaced is gone, and with it the reason not to trust the present one.
void TestGraph::anExportUsesTheSummaryOfNewerRows_data()
{
    QTest::addColumn<bool>("staged");
    QTest::addColumn<Edit>("change");
    const Edit newData = [](QCPGraph* graph)
    {
        const auto arrays = rampArrays(1000);
        graph->setData(arrays->keys, arrays->values);
        appendRamp(graph, kResampledRows);
    };
    QTest::newRow("new data") << false << newData;
    QTest::newRow("new data, staged") << true << newData;
    QTest::newRow("a row in the middle, read at once") << false << Edit([](QCPGraph* graph)
    {
        QVERIFY(graph->drawnDataSource().get() == graph->dataSource().get()); // the raw rows are drawn
        graph->addData(5.5, 1.0);
    });
}

void TestGraph::anExportUsesTheSummaryOfNewerRows()
{
    QFETCH(bool, staged);
    QFETCH(Edit, change);
    auto* mg = viewedRamp(mPlot, rampArrays(kResampledRows), staged);
    QVERIFY(mg);
    show(mPlot, 100); // few rows are in view
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    firstEdit(mg, false, [](QCPGraph* graph) { appendRamp(graph, 10); });
    QVERIFY(mg->pipeline().isBusy());
    change(mg);
    gate.open();
    QVERIFY(QTest::qWaitFor([&] { return !mg->pipeline().isBusy(); }, 10'000));
    if (staged)
        QVERIFY(mg->commitPendingData());
    QCOMPARE(staleness(mg), QString());
    const auto exported = mg->drawnSource(true, 0.0);
    QVERIFY(exported);
    QVERIFY(!mg->mExport.summary);
}

// More rows than the plot's thread reads for a job that lands, in blocks that the old summary has followed.
void TestGraph::rowsThatCameDuringTheNewSummaryStay_data()
{
    QTest::addColumn<bool>("staged");
    QTest::newRow("displayed") << false;
    QTest::newRow("staged") << true;
}

void TestGraph::rowsThatCameDuringTheNewSummaryStay()
{
    QFETCH(bool, staged);
    const auto arrays = rampArrays(kBigRows);
    auto* mg = viewedRamp(mPlot, arrays, staged);
    QVERIFY(mg);
    std::ranges::fill(arrays->values, -1.0);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    QVERIFY(qcp::detail::ownRowsNow(*mg, 2 * kBigRows));
    appendRamp(mg, 10);
    QVERIFY(mg->pipeline().isBusy());
    for (int i = 0; i < 28; ++i)
        appendRamp(mg, kBigRows / 30);
    const auto generation = mg->pipeline().currentGeneration();
    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    if (staged)
        QVERIFY(mg->commitPendingData());
    QCOMPARE(mg->pipeline().currentGeneration(), generation);
    QCOMPARE(staleness(mg), QString());
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
}

void TestGraph::anOldSummaryGoesWhenTheNewJobFails_data()
{
    rowsThatCameDuringTheNewSummaryStay_data();
}

void TestGraph::anOldSummaryGoesWhenTheNewJobFails()
{
    QFETCH(bool, staged);
    const auto arrays = rampArrays(kBigRows);
    auto* mg = viewedRamp(mPlot, arrays, staged);
    QVERIFY(mg);
    changeInPlace(*arrays);
    expectFailedWork();
    const auto jobs = std::make_shared<std::atomic<int>>(0);
    letJobsFail(mg, jobs);
    QVERIFY(qcp::detail::ownRowsNow(*mg, 1));
    QTRY_VERIFY_WITH_TIMEOUT(jobs->load() == 1 && !mg->pipeline().isBusy(), 10'000);
    if (staged)
        QVERIFY(mg->commitPendingData());
    QCOMPARE(highestInANewFrame(mg), 4e6); // from the raw rows
}

void TestGraph::aSlotDeletesTheGraphThatAsksForANewSummary_data()
{
    QTest::addColumn<bool>("throughTheFeed");
    QTest::addColumn<bool>("edits");
    QTest::newRow("at once") << false << true;
    QTest::newRow("at once, no row to edit") << false << false;
    QTest::newRow("by a worker") << true << true;
    QTest::newRow("by a worker, no row to edit") << true << false;
}

void TestGraph::aSlotDeletesTheGraphThatAsksForANewSummary()
{
    QFETCH(bool, throughTheFeed);
    QFETCH(bool, edits);
    const QPointer<QCPGraph> mg = viewedRamp(mPlot, rampArrays(kBigRows));
    QVERIFY(mg);
    connect(mg, &QCPGraph::busyChanged, mPlot, [&] { mPlot->take(QCPHandle<QCPGraph>(mg)).reset(); });
    firstEdit(mg, throughTheFeed, [edits](QCPGraph* graph) { graph->removeDataBefore(edits ? 10 : -10); });
    QTRY_VERIFY_WITH_TIMEOUT(!mg, 10'000);
}

void TestGraph::aSlotDeletesTheGraphDuringTheTakeOver_data()
{
    QTest::addColumn<bool>("atOnce");
    QTest::newRow("by a worker") << false;
    QTest::newRow("at once") << true;
}

void TestGraph::aSlotDeletesTheGraphDuringTheTakeOver()
{
    QFETCH(bool, atOnce);
    auto arrays = rampArrays(kBigRows);
    const std::weak_ptr<Arrays> viewed = arrays;
    const QPointer<QCPGraph> mg = viewedRamp(mPlot, std::exchange(arrays, nullptr));
    QVERIFY(mg);
    connect(mg, &QCPGraph::dataCommitted, mPlot, [&] { mPlot->take(QCPHandle<QCPGraph>(mg)).reset(); });
    if (atOnce)
        QVERIFY(qcp::detail::ownRowsNow(*mg, 1));
    else
        feedRamp(mg, 1);
    QTRY_VERIFY_WITH_TIMEOUT(!mg, 10'000);
    QTRY_VERIFY_WITH_TIMEOUT(viewed.expired(), 10'000);
}

void TestGraph::aCopyOfRowsThatChangedMeanwhileIsDropped()
{
    const auto arrays = rampArrays(kBigRows);
    arrays->values[5] = -1;
    auto* mg = viewedRamp(mPlot, arrays);
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    feedRamp(mg, 10);
    QTRY_VERIFY(mg->mRoomCopyRuns);
    gate.open();
    QCPPipelineScheduler::sharedPool()->waitForDone(); // the copy is made, and the graph does not know it yet
    arrays->values[5] = 50;
    mg->sourceHasChanged();
    QTRY_COMPARE_WITH_TIMEOUT(mg->dataCount(), kBigRows + 10, 10'000);
    QVERIFY(holdsRamp(mg, 0, kBigRows + 9));
}

void TestGraph::theTakeOverIsDoneWhenItSignals_data()
{
    aSlotDeletesTheGraphDuringTheTakeOver_data();
}

// A slot may delete the graph: nothing is left to do for it.
void TestGraph::theTakeOverIsDoneWhenItSignals()
{
    QFETCH(bool, atOnce);
    auto* mg = viewedRamp(mPlot, rampArrays(kBigRows));
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    feedRamp(mg, 1);
    QTRY_VERIFY(mg->mFeedWaitsForRoom);
    std::vector<bool> feedWaits;
    connect(mg, &QCPGraph::dataCommitted, mPlot, [&] { feedWaits.push_back(mg->mFeedWaitsForRoom); });
    if (atOnce)
        QVERIFY(qcp::detail::ownRowsNow(*mg, 0));
    else
        gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!feedWaits.empty(), 10'000);
    QVERIFY(!feedWaits.front());
}

void TestGraph::aHeldFeedGoesOnAfterADirectTakeOver()
{
    auto* mg = viewedRamp(mPlot, rampArrays(kBigRows));
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    const PipelineGate gate(mPlot); // the worker's copy does not end
    feedRamp(mg, 10);
    QTRY_VERIFY(mg->mFeedWaitsForRoom);
    QVERIFY(qcp::detail::ownRowsNow(*mg, 0)); // a removal that finds no row, say
    QTRY_COMPARE(mg->dataCount(), kBigRows + 10);
    QVERIFY(mg->mRoomCopyRuns);
}

void TestGraph::theFeedGoesOnWhateverHappensDuringTheCopy_data()
{
    QTest::addColumn<DuringACopy>("act");
    QTest::addColumn<bool>("staged");
    QTest::addColumn<int>("rows"); // at the end, -1 when the graph is gone
    const auto row = [](const char* name, bool staged, int rows, const DuringACopy& act)
    { QTest::newRow(name) << act << staged << rows; };
    const auto gone = -1;

    row("nothing", false, kBigRows + 10, [](QCustomPlot*&, QCPGraph*, PipelineGate&) {});
    row("nothing, staged", true, kBigRows + 10, [](QCustomPlot*&, QCPGraph*, PipelineGate&) {});
    row("the staged source is shown", true, kBigRows + 10, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        { QVERIFY(graph->commitPendingData()); });
    row("the staged source is shown for good", true, kBigRows + 10, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        { graph->setDeferredDataSwap(false); });
    row("new data", false, 510, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        {
            const auto arrays = rampArrays(500);
            graph->setData(arrays->keys, arrays->values);
        });
    row("another view", false, kBigRows + 1010, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        { graph->setDataSource(viewOf(rampArrays(kBigRows + 1000))); });
    row("another view is staged", false, kBigRows + 1010, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        {
            graph->setDeferredDataSwap(true);
            graph->setDataSource(viewOf(rampArrays(kBigRows + 1000)));
            QVERIFY(graph->hasPendingData());
        });
    row("the data goes", false, 10, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        {
            graph->setDataSource(std::shared_ptr<QCPDataSource>());
            graph->setData({}, std::vector<double> {});
        });
    row("a direct edit", false, kBigRows + 15, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        {
            QVERIFY(qcp::detail::ownRowsNow(*graph, 5));
            appendRamp(graph, 5);
        });
    row("a symlog key axis", false, kBigRows + 10, [](QCustomPlot*& plot, QCPGraph*, PipelineGate&)
        { plot->xAxis->setScale(QCPScale::symlog(10)); });
    row("another gap threshold", false, kBigRows + 10, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        { graph->setGapThreshold(9); });
    row("colours", false, kBigRows + 10, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        { graph->setColorValues(std::vector<double>(std::size_t(graph->dataCount()), 1.0)); });
    row("moved to another plot", false, kBigRows + 10, [](QCustomPlot*& plot, QCPGraph* graph, PipelineGate&)
        {
            auto* other = new QCustomPlot(plot);
            other->resize(400, 300);
            QVERIFY(other->add(plot->take(QCPHandle<QCPGraph>(graph))));
            show(other, 2.0 * kBigRows);
        });
    row("removed", false, gone, [](QCustomPlot*&, QCPGraph* graph, PipelineGate&)
        { QCPHandle<QCPGraph>(graph).remove(); });
    row("taken and deleted", false, gone, [](QCustomPlot*& plot, QCPGraph* graph, PipelineGate&)
        { plot->take(QCPHandle<QCPGraph>(graph)).reset(); });
}

void TestGraph::theFeedGoesOnWhateverHappensDuringTheCopy()
{
    QFETCH(DuringACopy, act);
    QFETCH(bool, staged);
    QFETCH(int, rows);
    auto arrays = rampArrays(kBigRows);
    const std::weak_ptr<Arrays> viewed = arrays;
    const QPointer<QCPGraph> mg = viewedRamp(mPlot, std::exchange(arrays, nullptr), staged);
    QVERIFY(mg);
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    feedRamp(mg, 10);
    QTRY_VERIFY(mg->mRoomCopyRuns);
    act(mPlot, mg, gate);
    gate.open();

    if (rows < 0)
    {
        QTRY_VERIFY_WITH_TIMEOUT(!mg, 10'000);
        QTRY_VERIFY_WITH_TIMEOUT(viewed.expired(), 10'000);
        return;
    }
    QTRY_COMPARE_WITH_TIMEOUT(int(mg->editedDataSource().size()), rows, 10'000);
    QVERIFY(holdsRamp(mg, 0, rows - 1));
    QTRY_VERIFY_WITH_TIMEOUT(!mg->mRoomCopyRuns && !mg->pipeline().isBusy(), 10'000);
    if (mg->hasPendingData())
        QVERIFY(mg->commitPendingData());
    QTRY_VERIFY_WITH_TIMEOUT(viewed.expired(), 10'000);
    QVERIFY(!mg->mFeedWaitsForRoom);
    QCOMPARE(mg->mOwnedSource->gapThreshold(), mg->gapThreshold());
    if (rows > kBigRows)
        QCOMPARE(staleness(mg), QString());
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
}

void TestGraph::failingJobsDoNotHoldUpTheSwap_data()
{
    QTest::addColumn<bool>("swapsFirst");
    QTest::newRow("a good summary before the swap") << false;
    QTest::newRow("a good summary after the swap") << true;
}

void TestGraph::failingJobsDoNotHoldUpTheSwap()
{
    QFETCH(bool, swapsFirst);
    constexpr int edits = 4;
    constexpr int rows = 300'000;
    const OnePipelineThread oneThread;
    rampGraph(mPlot, 2);
    auto* mg = summarisedRamp(mPlot, rows);
    QVERIFY(mg);
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 100'000 });
    mg->setDeferredDataSwap(true);
    std::vector<double> keys(rows, 0.0);
    mg->setData(keys, keys); // on one key: no summary
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QVERIFY(mg->hasPendingData());

    const auto jobs = std::make_shared<std::atomic<int>>(0);
    std::vector<bool> ready;
    expectFailedWork(1 + edits);
    QVERIFY(streamsWhileJobsFail(mg, edits, jobs, [&] { ready.push_back(mg->mPendingReady); }));
    QCOMPARE(ready, std::vector<bool>(edits, true));
    PipelineGate gate(mPlot);
    QTRY_COMPARE_WITH_TIMEOUT(jobs->load(), 1 + edits, 10'000);
    appendRamp(mg, 10); // the next job works
    QVERIFY(mg->mPendingReady);
    if (swapsFirst)
    {
        QVERIFY(mg->commitPendingData());
        QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    }
    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QVERIFY(swapsFirst || mg->commitPendingData());
    QVERIFY(!mg->pipeline().isBusy());
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::aGraphDrawnRawStaysUntilItsJobLands_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::newRow("a row at a new key") << Edit([](QCPGraph* graph) { graph->addData(6.0, 0.0); });
    QTest::newRow("a row before the others") << Edit([](QCPGraph* graph) { graph->addData(4.0, 0.0); });
    QTest::newRow("an axis of another scale")
        << Edit([](QCPGraph* graph) { graph->keyAxis()->setScale(QCPScale::symlog(1)); });
}

void TestGraph::aGraphDrawnRawStaysUntilItsJobLands()
{
    QFETCH(Edit, edit);
    constexpr int rows = 300'000;
    const OnePipelineThread oneThread;
    rampGraph(mPlot, 2); // the layer cannot keep its old frame for one graph
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> values(rows);
    std::iota(values.begin(), values.end(), 1.0);
    mg->setData(std::vector<double>(rows, 5.0), values);
    QVERIFY(settles(mg));
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, rows);
    QCOMPARE(highestInANewFrame(mg), double(rows));
    const auto generation = mg->pipeline().currentGeneration();
    std::vector<double> drawn;
    connect(mPlot, &QCustomPlot::afterReplot, mg, [&] { drawn.push_back(highestDrawn(mg)); });

    PipelineGate gate(mPlot);
    edit(mg);
    QVERIFY(mg->pipeline().isBusy());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    gate.open();
    QVERIFY(settles(mg));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(mg->pipeline().currentGeneration(), generation + 1);
    QVERIFY(drawn.size() >= 2);
    QCOMPARE(drawn, std::vector<double>(drawn.size(), double(rows)));
    disconnect(mPlot, nullptr, mg, nullptr);
}

void TestGraph::aRawGraphThatEmptiesWaitsAgain()
{
    const OnePipelineThread oneThread;
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>(kResampledRows, 0.0), std::vector<double>(kResampledRows, 0.0));
    QVERIFY(settles(mg));
    QVERIFY(!mg->drawsBins());
    mg->removeDataBefore(1);
    QCOMPARE(mg->dataCount(), 0);

    PipelineGate gate(mPlot);
    appendRamp(mg, 300'000);
    QVERIFY(mg->pipeline().isBusy());
    QVERIFY2(mg->drawsBins(), "the raw rows are drawn");
    gate.open();
    QVERIFY(settles(mg));
    show(mPlot, 300'000);
    QCOMPARE(highestDrawn(mg), newestValue(mg));
}

namespace {
//! Inserts rows of rampGraph()'s line, 4 between two of its rows, after its first one.
void insertRows(QCPGraph* graph, int count, bool shuffled = false)
{
    QVector<double> keys(count);
    for (int i = 0; i < count; ++i)
        keys[i] = 0.1 + 0.2 * i;
    if (shuffled)
        std::ranges::reverse(keys);
    QVector<double> values(count);
    std::ranges::transform(keys, values.begin(), [](double key) { return 10.0 * key; });
    const auto columns = std::size_t(ownedRows(graph).columnCount());
    graph->addData(keys, std::vector<QVector<double>>(columns, values));
}
} // namespace

void TestGraph::anInsertKeepsTheRawRowsOnScreen_data()
{
    QTest::addColumn<int>("rows");
    QTest::addColumn<int>("columns");
    QTest::addColumn<double>("shownTo");
    QTest::addColumn<bool>("staged");
    QTest::addColumn<Edit>("edit");
    QTest::addColumn<int>("jobs");
    constexpr int small = 90'000;
    const auto inserts = [](int count) { return Edit([=](QCPGraph* graph) { insertRows(graph, count); }); };
    QTest::newRow("past the threshold") << small << 1 << 90'000.0 << false << inserts(20'000) << 0;
    QTest::newRow("a big block") << small << 1 << 90'000.0 << false << inserts(300'000) << 1;
    QTest::newRow("rows out of order") << small << 1 << 90'000.0 << false
        << Edit([](QCPGraph* graph) { insertRows(graph, 20'000, true); }) << 0;
    QTest::newRow("two columns") << small / 2 << 2 << 45'000.0 << false << inserts(20'000) << 0;
    QTest::newRow("two inserts in a turn") << small << 1 << 90'000.0 << false
        << Edit([](QCPGraph* graph) { insertRows(graph, 20'000); insertRow(graph); }) << 1;
    // Read at once, each of them would take as long as all the rows.
    QTest::newRow("many inserts in a turn") << small << 1 << 90'000.0 << false
        << Edit([](QCPGraph* graph)
                {
                    insertRows(graph, 20'000);
                    for (int i = 0; i < 50; ++i)
                        insertRow(graph, i);
                }) << 50;
    QTest::newRow("a removal in the same turn") << small << 1 << 90'000.0 << false
        << Edit([](QCPGraph* graph) { insertRows(graph, 20'000); graph->removeData(10, 20); }) << 1;
    QTest::newRow("zoomed in") << 300'000 << 1 << 500.0 << false
        << Edit([](QCPGraph* graph) { graph->addData(200'000.5, 2'000'005.0); }) << 1;
    QTest::newRow("zoomed in, an append in the same turn") << 300'000 << 1 << 500.0 << false
        << Edit([](QCPGraph* graph) { appendRamp(graph, 10); insertRow(graph, 200'000); }) << 1;
    QTest::newRow("a big append in the same turn") << small << 1 << 90'000.0 << false
        << Edit([](QCPGraph* graph) { appendRamp(graph, 300'000); insertRow(graph); }) << 2;
    const Edit symlog = [](QCPGraph* graph) { graph->keyAxis()->setScale(QCPScale::symlog(10)); };
    QTest::newRow("zoomed in, to a symlog axis") << 300'000 << 1 << 500.0 << false << symlog << 1;
    QTest::newRow("zoomed in, to a symlog axis and back") << 300'000 << 1 << 500.0 << false
        << Edit([=](QCPGraph* graph) { symlog(graph); graph->keyAxis()->setScale(QCPScale::linear()); }) << 2;
    QTest::newRow("below the threshold, to a symlog axis") << small << 1 << 500.0 << false << symlog << 0;
    QTest::newRow("staged, zoomed in, to a symlog axis") << 300'000 << 1 << 500.0 << true << symlog << 1;
    QTest::newRow("staged, past the threshold") << small << 1 << 90'000.0 << true << inserts(20'000) << 1;
    QTest::newRow("staged, a removal") << 130'000 << 1 << 130'000.0 << true
        << Edit([](QCPGraph* graph) { graph->removeData(10, 20); }) << 1;
}

// Next to another plottable: the layer cannot keep its old frame for one graph.
void TestGraph::anInsertKeepsTheRawRowsOnScreen()
{
    QFETCH(int, rows);
    QFETCH(int, columns);
    QFETCH(double, shownTo);
    QFETCH(bool, staged);
    QFETCH(Edit, edit);
    QFETCH(int, jobs);
    const OnePipelineThread oneThread;
    rampGraph(mPlot, 2);
    auto* mg = rampGraph(mPlot, rows, columns);
    QVERIFY(settles(mg));
    show(mPlot, shownTo);
    QVERIFY(!mg->mL2Result || staged);
    const double visible = 10.0 * (shownTo - 1);
    QVERIFY(highestDrawn(mg) >= visible);
    if (staged)
    {
        mPlot->setDataSwapDebounce(std::chrono::milliseconds { 1 });
        mg->setDeferredDataSwap(true);
        std::vector<double> keys(static_cast<std::size_t>(rows));
        std::iota(keys.begin(), keys.end(), 0.0);
        std::vector<double> values(keys.size());
        std::ranges::transform(keys, values.begin(), [](double key) { return 10.0 * key; });
        mg->setData(std::move(keys), std::move(values));
        QVERIFY(mg->hasPendingData());
    }
    const auto generation = mg->pipeline().currentGeneration();
    std::vector<double> drawn;
    connect(mPlot, &QCustomPlot::afterReplot, mg, [&] { drawn.push_back(std::min(highestDrawn(mg), visible)); });

    PipelineGate gate(mPlot);
    edit(mg);
    QCOMPARE(mg->pipeline().isBusy(), jobs > 0);
    QVERIFY(mg->mNeedsResampling || !mg->mHasNoSummary);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTest::qWait(20);
    gate.open();
    QVERIFY(settles(mg));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(mg->pipeline().currentGeneration(), generation + jobs);
    QVERIFY(drawn.size() >= 2);
    QCOMPARE(drawn, std::vector<double>(drawn.size(), visible));
    if (mg->mNeedsResampling)
        QCOMPARE(staleness(mg), QString());
    disconnect(mPlot, nullptr, mg, nullptr);
}

void TestGraph::anInsertBeforeTheFirstFrameDrawsNoRawRows()
{
    const OnePipelineThread oneThread;
    rampGraph(mPlot, 2);
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 100'000 });
    mg->setDeferredDataSwap(true);
    std::vector<double> keys(300'000);
    std::iota(keys.begin(), keys.end(), 0.0);
    mg->setData(keys, keys);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QVERIFY(mg->commitPendingData());

    PipelineGate gate(mPlot);
    insertRow(mg);
    QVERIFY(mg->pipeline().isBusy());
    QVERIFY2(mg->drawsBins(), "the raw rows are drawn");
    gate.open();
    QVERIFY(settles(mg));
    show(mPlot, 300'000);
    QCOMPARE(highestDrawn(mg), newestValue(mg));
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::anExportBeforeAnEditLeavesTheLineOnScreen_data()
{
    QTest::addColumn<double>("shownTo");
    QTest::addColumn<QSize>("picture");
    QTest::addColumn<Edit>("edit");
    // So wide that the few rows of the view are drawn raw.
    QTest::newRow("a wide picture, then an insert")
        << 1500.0 << QSize(3000, 300) << Edit([](QCPGraph* graph) { insertRow(graph, 200'000); });
    QTest::newRow("a thumbnail, then a removal")
        << 300'000.0 << QSize(150, 100) << Edit([](QCPGraph* graph) { graph->removeData(1000, 2000); });
}

// Next to another plottable: the layer cannot keep its old frame for one graph.
void TestGraph::anExportBeforeAnEditLeavesTheLineOnScreen()
{
    QFETCH(double, shownTo);
    QFETCH(QSize, picture);
    QFETCH(Edit, edit);
    const OnePipelineThread oneThread;
    rampGraph(mPlot, 2);
    auto* mg = summarisedRamp(mPlot, 300'000);
    QVERIFY(mg);
    show(mPlot, shownTo);
    QVERIFY(mg->mL2Result);
    const double highest = highestDrawn(mg);
    const int points = mg->mCore.recordedPolylinePointCount();
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(picture.width(), picture.height()) }).isNull());

    PipelineGate gate(mPlot);
    edit(mg);
    QVERIFY(mg->pipeline().isBusy());
    QCOMPARE(highestInANewFrame(mg), highest);
    QCOMPARE(mg->mCore.recordedPolylinePointCount(), points);
    gate.open();
    QVERIFY(settles(mg));
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::anExportOfAnotherSizeKeepsTheBinsOnScreen()
{
    auto* mg = summarisedRamp(mPlot, 300'000);
    QVERIFY(mg);
    for (const double shownTo : { 1500.0, 300'000.0, 100.0 })
    {
        show(mPlot, shownTo);
        const auto bins = mg->mL2Result;
        const auto view = mg->mBinnedView;
        const bool hasOrigin = mg->mL2HasOrigin;
        const bool rawRows = mg->mRawRowsOnScreen;
        QCOMPARE(rawRows, shownTo == 100);
        for (const QSize& size : { QSize(3000, 300), QSize(150, 100) })
        {
            QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(size.width(), size.height()) }).isNull());
            QCOMPARE(mg->mL2Result, bins);
            QVERIFY(mg->mBinnedView == view);
            QCOMPARE(mg->mL2HasOrigin, hasOrigin);
            QCOMPARE(mg->mRawRowsOnScreen, rawRows);
        }
    }
}

void TestGraph::anExportMakesItsBinsOnce_data()
{
    QTest::addColumn<bool>("waitsForAJob");
    QTest::newRow("from the graph's summary") << false;
    QTest::newRow("from a summary of its own") << true;
}

// A fill and the line ask for them, in one frame.
void TestGraph::anExportMakesItsBinsOnce()
{
    QFETCH(bool, waitsForAJob);
    const OnePipelineThread oneThread;
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    PipelineGate gate(mPlot);
    if (waitsForAJob)
        insertRow(mg);
    QCOMPARE(mg->summaryIsComplete(), !waitsForAJob);

    auto bins = mg->drawnSource(true, 0.0);
    QVERIFY(bins->size() < kResampledRows / 10);
    QCOMPARE(mg->drawnSource(true, 0.0), bins);

    const auto areNew = [&]
    {
        const auto before = std::exchange(bins, mg->drawnSource(true, 0.0));
        return bins != before && bins->size() < kResampledRows / 10;
    };
    mPlot->xAxis->setRange(0, 3 * kResampledRows);
    QVERIFY(areNew());
    appendRamp(mg, 10);
    QVERIFY(areNew());
    bool found = false;
    QCOMPARE(bins->valueRange(0, found).upper, newestValue(mg));
    insertRow(mg, 1);
    QVERIFY(areNew());
    mg->setColorValues(std::vector<double>(std::size_t(mg->dataCount()), 1.0));
    QVERIFY(areNew());
    mg->setGapThreshold(7);
    QCOMPARE(mg->drawnSource(true, 0.0)->gapThreshold(), 7.0);
}

void TestGraph::rawRowsThatLeftAreNotDrawnAgain_data()
{
    QTest::addColumn<int>("rows");
    QTest::addColumn<Edit>("act");
    QTest::newRow("a big block, and all the others go") << 100 << Edit([](QCPGraph* graph)
        {
            appendRamp(graph, 300'000);
            removeFront(graph, 105);
        });
    QTest::newRow("to a user system and back") << 300'000 << Edit([](QCPGraph* graph)
        {
            auto* skew = dynamic_cast<SkewRect*>(graph->parentPlot()->plotLayout()->element(1, 0).get());
            QVERIFY(skew);
            const QCPHandle<QCPCoordinateSystem> cartesian = graph->system();
            graph->setSystem(QCPHandle<QCPCoordinateSystem>(skew->skew()));
            graph->setSystem(cartesian);
        });
}

// An insert as soon as the job has landed, before a frame.
void TestGraph::rawRowsThatLeftAreNotDrawnAgain()
{
    QFETCH(int, rows);
    QFETCH(Edit, act);
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::make_unique<SkewRect>(mPlot)));
    auto* mg = rampGraph(mPlot, rows);
    QVERIFY(settles(mg));
    show(mPlot, 100);
    QVERIFY(mg->mRawRowsOnScreen);
    act(mg);
    QVERIFY(mg->pipeline().isBusy() && !mg->mL1Cache);
    std::optional<bool> waits;
    connect(&mg->pipeline(), &QCPGraphPipeline::finished, mPlot, [&]
            {
                insertRow(mg, 1000);
                waits = mg->drawsBins();
            }, Qt::SingleShotConnection);
    QVERIFY(settles(mg));
    QCOMPARE(waits, std::optional(true)); // else 300 000 raw rows are drawn
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::anInsertThatIsReadAtOnceOutrunsAJob()
{
    const OnePipelineThread oneThread;
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    show(mPlot, 100);
    QVERIFY(mg->mRawRowsOnScreen);
    PipelineGate gate(mPlot);
    mg->setColorValues(std::vector<double>(kResampledRows, 1.0)); // a job, for the row numbers
    QVERIFY(mg->pipeline().isBusy());
    QSignalSpy landed(&mg->pipeline(), &QCPGraphPipeline::finished);
    insertRow(mg);
    QCOMPARE(staleness(mg), QString()); // no other job is needed

    gate.open();
    QTRY_COMPARE_WITH_TIMEOUT(landed.count(), 1, 10'000);
    QVERIFY(settles(mg));
    QCOMPARE(staleness(mg), QString()); // the job has not read the new row
    QCOMPARE(mg->mL1Cache->rowCount, kResampledRows + 1);
}

void TestGraph::aChangedUserSourceIsNotSummarisedFromTheStagedRows()
{
    const OnePipelineThread oneThread;
    auto* mg = mPlot->add(std::make_unique<SelfFedGraph>()).get();
    std::vector<double> rows(kResampledRows);
    std::iota(rows.begin(), rows.end(), 0.0);
    mg->setDataSource(std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        rows, std::vector<std::vector<double>> { rows }));
    QVERIFY(settles(mg));
    show(mPlot, 100);
    QVERIFY(mg->mRawRowsOnScreen);
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 100'000 });
    mg->setDeferredDataSwap(true);
    PipelineGate gate(mPlot);
    mg->setData(rows, std::vector { rows, rows }); // more columns than the displayed source has
    QVERIFY(mg->hasPendingData());

    mg->sourceHasChanged();
    QVERIFY2(!mg->mL1Cache, "a summary of the staged rows");
    QVERIFY(highestInANewFrame(mg) >= 99);
    gate.open();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QVERIFY(mg->commitPendingData());
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::aJobOfARemovedSourceLeavesNoSummary_data()
{
    QTest::addColumn<Edit>("removeTheSource");
    const auto remove = [](QCPGraph* graph) { graph->setDataSource(std::shared_ptr<QCPDataSource>()); };
    QTest::newRow("on its axes") << Edit(remove);
    QTest::newRow("on a user system, then back") << Edit([=](QCPGraph* graph)
        {
            auto* skew = dynamic_cast<SkewRect*>(graph->parentPlot()->plotLayout()->element(1, 0).get());
            QVERIFY(skew);
            const QCPHandle<QCPCoordinateSystem> cartesian = graph->system();
            graph->setSystem(QCPHandle<QCPCoordinateSystem>(skew->skew()));
            remove(graph);
            graph->setSystem(cartesian);
        });
}

void TestGraph::aJobOfARemovedSourceLeavesNoSummary()
{
    QFETCH(Edit, removeTheSource);
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::make_unique<SkewRect>(mPlot)));
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    auto* mg = rampGraph(mPlot, kResampledRows);
    QVERIFY(mg->pipeline().isBusy());
    removeTheSource(mg);
    gate.open();
    QCPPipelineScheduler::sharedPool()->waitForDone();
    QCoreApplication::processEvents();
    QVERIFY(!mg->pipeline().isBusy());
    QVERIFY2(!mg->mL1Cache, "a summary of the rows that are gone");
}

// A job that missed a big block needs one more job. The rows it lacks and the summary has stay.
void TestGraph::aJobBehindTheSummaryTakesNoRowAway()
{
    const OnePipelineThread oneThread;
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    PipelineGate gate(mPlot);
    mg->setColorValues(std::vector<double>(kResampledRows, 1.0)); // a job, for the row numbers
    QVERIFY(mg->pipeline().isBusy());
    PipelineGate secondGate(mPlot);
    appendRamp(mg, 100);
    const double lastKnown = newestValue(mg);
    appendRamp(mg, 300'000);
    appendRamp(mg, 100);
    const auto generation = mg->pipeline().currentGeneration();
    QSignalSpy landed(&mg->pipeline(), &QCPGraphPipeline::finished);

    gate.open();
    QTRY_COMPARE_WITH_TIMEOUT(landed.count(), 1, 10'000);
    QVERIFY(mg->pipeline().isBusy());
    show(mPlot, 500'000);
    QCOMPARE(highestDrawn(mg), lastKnown);
    secondGate.open();
    QVERIFY(settles(mg));
    QCOMPARE(mg->pipeline().currentGeneration(), generation + 1);
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::whatDropsTheCount_data()
{
    QTest::addColumn<Edit>("act");
    QTest::newRow("setData") << Edit([](QCPGraph* graph)
    {
        setNewRamp(graph);
    });
    QTest::newRow("symlog") << Edit(
        [](QCPGraph* graph) { graph->keyAxis()->setScale(QCPScale::symlog(10.0)); });
    QTest::newRow("a user system and back") << Edit([](QCPGraph* graph)
    {
        auto* skew = dynamic_cast<SkewRect*>(graph->parentPlot()->plotLayout()->element(1, 0).get());
        QVERIFY(skew);
        const QCPHandle<QCPCoordinateSystem> cartesian = graph->system();
        graph->setSystem(QCPHandle<QCPCoordinateSystem>(skew->skew()));
        appendRamp(graph, 10);
        removeFront(graph, 10);
        graph->setSystem(cartesian);
    });
    QTest::newRow("swap off with a staged source") << Edit([](QCPGraph* graph)
    {
        graph->setDeferredDataSwap(true);
        setNewRamp(graph);
        QVERIFY(graph->hasPendingData());
        appendRamp(graph, 10);
        removeFront(graph, 10);
        graph->setDeferredDataSwap(false);
    });
}

void TestGraph::whatDropsTheCount()
{
    QFETCH(Edit, act);
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::make_unique<SkewRect>(mPlot)));
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    const OnePipelineThread oneThread;
    PipelineGate gate(mPlot);
    insertRow(mg);
    PipelineGate secondGate(mPlot);
    const auto stream = [mg]
    {
        appendRamp(mg, 100);
        removeFront(mg, 60);
    };
    stream();
    act(mg);
    stream();
    QSignalSpy landed(&mg->pipeline(), &QCPGraphPipeline::finished);

    gate.open();
    QTRY_COMPARE_WITH_TIMEOUT(landed.count(), 1, 10'000);
    QVERIFY2(!mg->mL1Cache, "a result from before the change was used");
    stream();
    secondGate.open();
    QVERIFY(settles(mg));
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::slotsTooLargeAreMadeAgain_data()
{
    QTest::addColumn<int>("rows");
    QTest::addColumn<int>("slotSize");
    QTest::addColumn<bool>("madeAgain");
    QTest::newRow("8 times larger") << 7'000'000 << 64 << true;
    QTest::newRow("twice larger") << 3'000'000 << 16 << false;
}

void TestGraph::slotsTooLargeAreMadeAgain()
{
    QFETCH(int, rows);
    QFETCH(int, slotSize);
    QFETCH(bool, madeAgain);
    const OnePipelineThread oneThread;
    auto* mg = summarisedRamp(mPlot, rows);
    QVERIFY(mg);
    QCOMPARE(mg->mL1Cache->slotSize, slotSize);
    const auto generation = mg->pipeline().currentGeneration();

    PipelineGate gate(mPlot);
    removeFront(mg, rows - 200'000);
    QCOMPARE(mg->pipeline().isBusy(), madeAgain);
    const auto stream = [&]
    {
        for (int i = 0; i < 10; ++i)
        {
            appendRamp(mg, 1000);
            removeFront(mg, 1000);
            QCOMPARE(highestInANewFrame(mg), newestValue(mg));
        }
    };
    stream();
    QVERIFY(mg->mL1Cache);
    QCOMPARE(mg->mL1Cache->slotSize, slotSize);
    gate.open();
    QVERIFY(settles(mg));
    stream();
    QCOMPARE(mg->mL1Cache->slotSize, madeAgain ? 8 : slotSize);
    QCOMPARE(mg->pipeline().currentGeneration(), generation + (madeAgain ? 1 : 0));
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::aFailedJobKeepsAnUpToDateSummary()
{
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    mg->pipeline().setTransform(
        TransformKind::ViewportIndependent,
        [](const QCPDataSource&, const ViewportParams&, std::any&)
            -> std::shared_ptr<QCPDataSource> { throw std::bad_alloc(); });
    expectFailedWork();
    mg->pipeline().onDataChanged();
    QVERIFY(settles(mg));
    QCOMPARE(staleness(mg), QString());
}

void TestGraph::oldBinsAreForOtherEditsOnly()
{
    const OnePipelineThread oneThread;
    auto* mg = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(mg);
    PipelineGate gate(mPlot);
    appendRamp(mg, 100);
    QVERIFY(mg->mL1Cache);
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));

    const auto bins = mg->mL2Result;
    mg->addData(0.5, 1e9);
    QVERIFY(!mg->mL1Cache);
    QCOMPARE(highestInANewFrame(mg), newestValue(mg));
    QCOMPARE(mg->mL2Result, bins);

    gate.open();
    QVERIFY(settles(mg));
    QCOMPARE(highestInANewFrame(mg), 1e9);
}

void TestGraph::aBandFollowsAStream()
{
    auto* upper = rampGraph(mPlot, kResampledRows);
    auto* lower = summarisedRamp(mPlot, kResampledRows);
    QVERIFY(lower && settles(upper));
    QVERIFY(mPlot->addLayer("band"));
    const QCPHandle<QCPFillBetween> band = mPlot->axisRect()->fillBetween(
        QCPHandle<QCPGraph>(upper), QCPHandle<QCPGraph>(lower), { .brush = QBrush(Qt::red) });
    QVERIFY(band);
    band->setLayer("band");
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const auto bandEnd = [&]
    {
        for (const qcp::QCPDrawCommand& command : band->mCore.recordedList().commands)
            if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
                return fill->upper->back().y();
        return qQNaN();
    };
    for (int i = 0; i < 3; ++i)
    {
        appendRamp(upper, 5000);
        appendRamp(lower, 5000);
        QTRY_COMPARE(bandEnd(), newestValue(upper)); // no replot is asked for here
    }
}

void TestGraph::aLogKeyAxisIsDrawnFromTheSummary()
{
    constexpr int rows = 1'000'000;
    auto* mg = rampGraph(mPlot, rows);
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1, rows);
    mPlot->yAxis->setRange(0, 10.0 * rows);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->drawnDataSource().size() > 0);
    QVERIFY(mg->drawnDataSource().size() < 10 * mPlot->axisRect()->width());

    const auto generation = mg->pipeline().currentGeneration();
    for (const QCPScale& scale : { QCPScale::linear(), QCPScale::log() })
    {
        mPlot->xAxis->setScale(scale);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QCOMPARE(mg->pipeline().currentGeneration(), generation);
        QVERIFY(mg->drawnDataSource().size() < 10 * mPlot->axisRect()->width());
    }
    mPlot->xAxis->setScale(QCPScale::symlog(10.0));
    QVERIFY(mg->pipeline().currentGeneration() > generation);
}

void TestGraph::aNegativeLogRangeIsThinned_data()
{
    QTest::addColumn<int>("rows");
    QTest::newRow("raw rows") << qcp::algo::kResampleThreshold - 1;
    QTest::newRow("a summary") << qcp::algo::kResampleThreshold;
}

void TestGraph::aNegativeLogRangeIsThinned()
{
    QFETCH(int, rows);
    std::vector<double> keys(static_cast<std::size_t>(rows)), values(keys.size());
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        keys[i] = -100.0 + 99.0 * double(i) / double(rows - 1);
        values[i] = std::sin(0.37 * double(i));
    }
    // One row far from the others in a crowded pixel, and one in a sparser one.
    const std::size_t low = keys.size() / 7, high = 9 * keys.size() / 10;
    values[low] = -5.0;
    values[high] = 5.0;
    const std::vector<double> spikes { keys[low], keys[high] };
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::move(keys), std::move(values));
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(-100, -1);
    mPlot->yAxis->setRange(-6, 6);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const int width = mPlot->axisRect()->width();
    const int points = mg->mCore.recordedPolylinePointCount();
    QVERIFY(points > width);
    QVERIFY2(points <= 4 * width, qPrintable(QString("%1 points, %2 pixels").arg(points).arg(width)));
    std::vector<QPointF> found;
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            std::ranges::copy_if(*line->points, std::back_inserter(found),
                                 [](const QPointF& point) { return qAbs(point.y()) == 5.0; });
    QCOMPARE(found.size(), std::size_t(2));
    for (std::size_t i = 0; i < 2; ++i)
    {
        QCOMPARE(found[i].y(), i == 0 ? -5.0 : 5.0);
        QVERIFY(qAbs(mPlot->xAxis->coordToPixel(found[i].x())
                     - mPlot->xAxis->coordToPixel(spikes[i])) <= 1.5);
    }
}

void TestGraph::rowsWithoutAKeyAreSkipped_data()
{
    constexpr int rows = 2 * kResampledRows;
    QTest::addColumn<QList<int>>("without");
    QTest::newRow("in the middle") << QList { rows / 3, rows / 2 + 8 };
    QTest::newRow("at the front") << QList { 0, 1, 2 };
    QTest::newRow("at the end") << QList { rows - 2, rows - 1 };
    QTest::newRow("everywhere") << QList { 0, 1, 2, rows / 3, rows / 2 + 8, rows - 2, rows - 1 };
}

// A viewed source may hold rows without a key: they are left out, and the others are all drawn.
void TestGraph::rowsWithoutAKeyAreSkipped()
{
    QFETCH(QList<int>, without);
    constexpr int rows = 2 * kResampledRows;
    std::vector<double> keys(rows), values(rows);
    for (int i = 0; i < rows; ++i)
    {
        keys[std::size_t(i)] = i;
        values[std::size_t(i)] = 10.0 * i;
    }
    for (const int at : without)
        keys[std::size_t(at)] = qQNaN();
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->viewData(std::span<const double>(keys), std::vector { std::span<const double>(values) },
                 qcp::unowned);
    mPlot->xAxis->setRange(0, rows);
    mPlot->yAxis->setRange(0, 10.0 * rows);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(mg->mCore.recordedPolylineNaNs(), 0);
    double before = 0.0;
    const double pixel = double(rows) / mPlot->axisRect()->width();
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& point : *line->points)
            {
                QVERIFY(qAbs(point.y() - 10.0 * point.x()) <= 20.0 * pixel);
                QVERIFY2(point.x() - before <= 2.0 * pixel, qPrintable(QString::number(before)));
                before = point.x();
            }
    QVERIFY2(before >= rows - 2.0 * pixel, qPrintable(QString::number(before)));
}

void TestGraph::aSelectedRangeIsDrawnAtItsKeys_data()
{
    QTest::addColumn<int>("rows");
    QTest::addColumn<bool>("coloured");
    QTest::addColumn<QCPGraph::LineStyle>("style");
    for (const int rows : { 1200, kResampledRows })
        for (const bool coloured : { false, true })
            for (const auto& [name, style] : { std::pair("line", QCPGraph::lsLine),
                                               std::pair("impulses", QCPGraph::lsImpulse),
                                               std::pair("steps", QCPGraph::lsStepLeft) })
                QTest::addRow("%d rows, %s, %s", rows, coloured ? "coloured" : "plain", name)
                    << rows << coloured << style;
}

// A selection names rows of the data. The bins of a big graph are not those rows, and their
// vertices are selected by their keys.
void TestGraph::aSelectedRangeIsDrawnAtItsKeys()
{
    QFETCH(int, rows);
    QFETCH(bool, coloured);
    QFETCH(QCPGraph::LineStyle, style);
    const int first = rows / 2;
    const int last = 7 * rows / 12;
    auto* mg = rampGraph(mPlot, rows);
    mg->setSelectable(QCP::stDataRange);
    mg->setLineStyle(style);
    mg->setComponentPens({ QPen(Qt::red, 3) });
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 3));
    mg->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 4 }));
    if (coloured)
        mg->setColorValues(std::vector<double>(std::size_t(rows), 1.0));
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(first, last)));
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    show(mPlot, rows);
    QCOMPARE(bool(mg->mL2Result), rows >= kResampledRows);

    std::vector<double> lineKeys, markerKeys; // of the selected pen
    const auto append = [](std::vector<double>& keys, const std::vector<QPointF>& points)
    {
        for (const QPointF& point : points)
            if (qIsFinite(point.x()))
                keys.push_back(point.x());
    };
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
    {
        const auto* line = std::get_if<qcp::PolylineDataCmd>(&command);
        const auto* markers = std::get_if<qcp::MarkersCmd>(&command);
        if (line && line->pen.color() == QColor(Qt::blue))
            append(lineKeys, *line->points);
        if (markers && markers->style->pen().color() == QColor(Qt::blue))
            append(markerKeys, *markers->points);
    }
    const double pixel = double(rows) / mPlot->axisRect()->width();
    for (const std::vector<double>* keys : { &lineKeys, &markerKeys })
    {
        QVERIFY2(!keys->empty(), "nothing is drawn selected");
        const auto [lower, upper] = std::ranges::minmax(*keys);
        QVERIFY2(qAbs(lower - first) <= 2.0 * pixel, qPrintable(QString::number(lower)));
        QVERIFY2(qAbs(upper - (last - 1)) <= 2.0 * pixel, qPrintable(QString::number(upper)));
    }
    if (!coloured && style != QCPGraph::lsStepLeft)
    {
        const QImage image = renderOf(mPlot);
        QVERIFY(isBlue(image.pixelColor(pixelOf(mPlot, (first + last) / 2, 5.0 * (first + last)))));
        QVERIFY(isRed(image.pixelColor(pixelOf(mPlot, rows / 4, 2.5 * rows))));
    }
}

void TestGraph::aRemovalBelowTheThresholdDropsTheOldBins()
{
    auto* mg = rampGraph(mPlot, kResampledRows);
    mg->setComponentPens({QPen(Qt::red, 3)});
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    show(mPlot, kResampledRows);
    QVERIFY(mg->mL2Result);
    QVERIFY(drawnInRed(mPlot, kResampledRows / 2, 5.0 * kResampledRows));

    mg->removeDataAfter(10);
    QCOMPARE(mg->dataCount(), 11);
    QVERIFY(!drawnInRed(mPlot, kResampledRows / 2, 5.0 * kResampledRows));
    show(mPlot, 20);
    QVERIFY(drawnInRed(mPlot, 5, 50));
    QVERIFY(!drawnInRed(mPlot, 15, 150));
}

void TestGraph::aRemovalOutsideAPlotDropsTheOldBins()
{
    auto* mg = rampGraph(mPlot, kResampledRows);
    mg->setComponentPens({QPen(Qt::red, 3)});
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    show(mPlot, kResampledRows);
    QVERIFY(mg->mL2Result);

    auto taken = mPlot->take(QCPHandle<QCPGraph>(mg));
    QVERIFY(taken);
    insertRow(taken.get(), 100);
    QVERIFY(taken->pipeline().waitsForScheduler());
    taken->removeDataAfter(10);
    mPlot->add(std::move(taken));
    QCOMPARE(mg->dataCount(), 11);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000); // the job kept from the insert

    show(mPlot, kResampledRows);
    QVERIFY(!drawnInRed(mPlot, kResampledRows / 2, 5.0 * kResampledRows));
    show(mPlot, 20);
    QVERIFY(drawnInRed(mPlot, 5, 50));
    QVERIFY(!drawnInRed(mPlot, 15, 150));
}

void TestGraph::appendsWhileRealJobsRunKeepEveryRow()
{
    // The vectors setData() installs are full, so the append that follows moves the rows: under
    // ASan, a job that reads them without holding them is a use after free. The wait lets the
    // job get to a different point of its pass in each round.
    std::vector<double> keys(kResampledRows);
    std::vector<double> values(kResampledRows);
    std::iota(keys.begin(), keys.end(), 0.0);
    std::iota(values.begin(), values.end(), 0.5);
    auto* mg = mPlot->add<QCPGraph>().get();
    for (int round = 0; round < 200; ++round)
    {
        mg->setData(std::vector<double>(keys), std::vector<double>(values));
        const QDeadlineTimer wait(std::chrono::microseconds(20 * (round % 50)), Qt::PreciseTimer);
        while (!wait.hasExpired())
            QThread::yieldCurrentThread();
        for (int i = 0; i < 3; ++i)
            mg->addData(double(kResampledRows + i), kResampledRows + i + 0.5);
        const QDeadlineTimer landing(20'000);
        while (mg->pipeline().isBusy() && !landing.hasExpired())
            QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
        QVERIFY(!mg->pipeline().isBusy());
        QCOMPARE(mg->mL1Cache->rowCount, kResampledRows + 3);
    }

    QCOMPARE(mg->dataCount(), kResampledRows + 3);
    for (int i = 0; i < kResampledRows + 3; ++i)
    {
        QCOMPARE(mg->dataMainKey(i), double(i));
        QCOMPARE(mg->componentValueAt(0, i), i + 0.5);
    }
}

void TestGraph::aSwapStagedBeforeASystemSwitchShowsOnTheUserSystem()
{
    // I1: the job staged on the cartesian branch may land after the move; the data-space branch
    // draws the displayed source, so the staged one must become ready when the frame changes.
    mPlot->plotLayout()->clear();
    auto* skew = new SkewRect(mPlot);
    auto* cartesian = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 0, std::unique_ptr<SkewRect>(skew)));
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(cartesian)));
    for (QCPAxisRect* rect : {static_cast<QCPAxisRect*>(skew), cartesian})
    {
        rect->axis(QCPAxis::atBottom)->setRange(0, 200'000);
        rect->axis(QCPAxis::atLeft)->setRange(-1, 1);
    }
    mPlot->replot();

    auto* mg = cartesian->axis(QCPAxis::atBottom)->axisRect()->add<QCPGraph>(
            cartesian->axis(QCPAxis::atBottom), cartesian->axis(QCPAxis::atLeft)).get();
    constexpr int n = 120'000;
    std::vector<double> firstKeys(n), firstValues(n);
    for (int i = 0; i < n; ++i)
    {
        firstKeys[std::size_t(i)] = i;
        firstValues[std::size_t(i)] = qSin(i * 0.001);
    }
    mg->setData(std::move(firstKeys), std::vector<std::vector<double>>{std::move(firstValues)});
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());

    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    mg->setDeferredDataSwap(true);
    std::vector<double> secondKeys(n), secondValues(n);
    for (int i = 0; i < n; ++i)
    {
        secondKeys[std::size_t(i)] = i;
        secondValues[std::size_t(i)] = qCos(i * 0.001);
    }
    mg->setData(std::move(secondKeys), std::vector<std::vector<double>>{std::move(secondValues)});
    QVERIFY(mg->hasPendingData());
    QVERIFY(mg->pipeline().isBusy());

    mg->setSystem(QCPHandle<QCPCoordinateSystem>(skew->skew()));
    QVERIFY(mg->drawsInDataSpace());
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QVERIFY2(mg->commitPendingData(), "a source staged before the frame switch was stranded");
    QCOMPARE(mg->dataCount(), n);
    QVERIFY2(mg->componentValueAt(0, 0) > 0.9, "the staged source was not the one shown");
}

void TestGraph::theGapThresholdIsSetOnTheInstalledSource()
{
    // C3: the threshold is part of what the pipeline job reads, so it is set when a source is
    // installed or changed, never by the draw that may run beside the job.
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setGapThreshold(0.0);
    mg->setData(std::vector<double>{0, 1, 2}, std::vector<std::vector<double>>{{1, 2, 3}});
    QVERIFY(mg->dataSource());
    QCOMPARE(mg->dataSource()->gapThreshold(), 0.0);

    mg->setGapThreshold(3.0);
    QCOMPARE(mg->dataSource()->gapThreshold(), 3.0);

    mPlot->replot();
    QVERIFY(mg->hasRenderedRange());
    mPlot->setDataSwapDebounce(std::chrono::milliseconds { 10'000 });
    mg->setDeferredDataSwap(true);
    mg->setData(std::vector<double>{0, 1, 2}, std::vector<std::vector<double>>{{4, 5, 6}});
    QVERIFY(mg->hasPendingData());
    QCOMPARE(mg->mPendingSource->gapThreshold(), 3.0);
}

void TestGraph::componentCountMatchesDataSource()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0},
                std::vector<std::vector<double>>{{1.0, 2.0}, {3.0, 4.0}, {5.0, 6.0}});
    QCOMPARE(mg->componentCount(), 3);

    // Replace with 1-column source — components shrink
    mg->setData(std::vector<double>{1.0, 2.0},
                std::vector<std::vector<double>>{{1.0, 2.0}});
    QCOMPARE(mg->componentCount(), 1);
}

void TestGraph::componentValueAt()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});
    QCOMPARE(mg->componentValueAt(0, 1), 20.0);
    QCOMPARE(mg->componentValueAt(1, 2), -3.0);
}

void TestGraph::componentValueAtOutsideTheDataIsZero()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    QCOMPARE(mg->componentValueAt(0, 0), 0.0);
    mg->setData(std::vector<double> { 1, 2 }, std::vector<std::vector<double>> { { 10, 20 }, { 30, 40 } });
    QCOMPARE(mg->componentValueAt(-1, 0), 0.0);
    QCOMPARE(mg->componentValueAt(2, 0), 0.0);
    QCOMPARE(mg->componentValueAt(0, -1), 0.0);
    QCOMPARE(mg->componentValueAt(0, 2), 0.0);
    QCOMPARE(mg->componentValueAt(1, 1), 40.0);
}

void TestGraph::componentSelectionObeysSelectable()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 1, 2, 3, 4 }, std::vector<std::vector<double>> { { 1, 2, 3, 4 } });
    QCPDataSelection wanted(QCPDataRange(0, 1));
    wanted.addDataRange(QCPDataRange(2, 4));

    mg->setSelectable(QCP::stNone);
    mg->setComponentSelection(0, wanted);
    QVERIFY(mg->componentSelection(0).isEmpty());
    QVERIFY(!mg->selected());

    mg->setSelectable(QCP::stSingleData);
    mg->setComponentSelection(0, wanted);
    QCOMPARE(mg->componentSelection(0), QCPDataSelection(QCPDataRange(0, 1)));

    mg->setSelectable(QCP::stDataRange);
    mg->setComponentSelection(0, wanted);
    QCOMPARE(mg->componentSelection(0), QCPDataSelection(QCPDataRange(0, 4)));

    mg->setSelectable(QCP::stMultipleDataRanges);
    mg->setComponentSelection(0, wanted);
    QCOMPARE(mg->componentSelection(0), wanted);
}

void TestGraph::aColourAlreadyShownBecomesTheComponentsOwn()
{
    QCPTheme other;
    other.setColorCycle({ QColor(Qt::magenta), QColor(Qt::cyan) });
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 1, 2 }, std::vector<std::vector<double>> { { 1, 2 }, { 3, 4 } });
    const QColor shown = mg->component(0).pen.color();
    mg->setComponentColors({ shown });

    mPlot->setTheme(QCPHandle<QCPTheme>(&other));
    QCOMPARE(mg->component(0).pen.color(), shown);
    QCOMPARE(mg->component(1).pen.color(), QColor(Qt::cyan));
}

void TestGraph::dataCountDelegate()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    QCOMPARE(mg->dataCount(), 0);
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{0.0, 0.0, 0.0}});
    QCOMPARE(mg->dataCount(), 3);
}

void TestGraph::dataMainKeyDelegate()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{0.0, 0.0, 0.0}});
    QCOMPARE(mg->dataMainKey(0), 1.0);
    QCOMPARE(mg->dataMainKey(2), 3.0);
}

void TestGraph::dataMainValueColumn0()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0},
                std::vector<std::vector<double>>{{10.0, 20.0}, {-1.0, -2.0}});
    QCOMPARE(mg->dataMainValue(0), 10.0);
    QCOMPARE(mg->dataMainValue(1), 20.0);
}

void TestGraph::findBeginEndDelegate()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0, 4.0, 5.0},
                std::vector<std::vector<double>>{{0.0, 0.0, 0.0, 0.0, 0.0}});
    QCOMPARE(mg->findBegin(3.0, false), 2);
    QCOMPARE(mg->findEnd(3.0, true), 4);
}

void TestGraph::keyRangeDelegate()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{-2.0, 1.0, 5.0},
                std::vector<std::vector<double>>{{0.0, 0.0, 0.0}});
    bool found = false;
    auto range = mg->getKeyRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, -2.0);
    QCOMPARE(range.upper, 5.0);
}

void TestGraph::valueRangeUnion()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-25.0, -15.0, -5.0}});
    bool found = false;
    auto range = mg->getValueRange(found);
    QVERIFY(found);
    QCOMPARE(range.lower, -25.0);
    QCOMPARE(range.upper, 30.0);
}

void TestGraph::selectTestFindsClosestComponent()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(-10, 50);
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {40.0, 40.0, 40.0}});
    mPlot->replot();

    QPointF pixPos = mg->coordsToPixels(2.0, 40.0);
    QVariant details;
    double dist = mg->selectTest(pixPos, false, &details);
    QVERIFY(dist >= 0);
    auto map = details.toMap();
    QCOMPARE(map["componentIndex"].toInt(), 1);
}

void TestGraph::selectTestReturnsComponentInDetails()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 35);
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}});
    mPlot->replot();

    QPointF pixPos = mg->coordsToPixels(2.0, 20.0);
    QVariant details;
    QVERIFY(mg->selectTest(pixPos, false, &details) >= 0.0);
    auto map = details.toMap();
    QVERIFY(map.contains("componentIndex"));
    QVERIFY(map.contains("dataIndex"));
    QCOMPARE(map["componentIndex"].toInt(), 0);
    QCOMPARE(map["dataIndex"].toInt(), 1);
}

void TestGraph::aClickFindsTheNearestRowOfADenseLine_data()
{
    QTest::addColumn<int>("rowCount");
    QTest::addColumn<bool>("keyIsVertical");
    QTest::addColumn<bool>("isLog");
    QTest::newRow("a few rows per pixel") << 5'000 << false << false;
    QTest::newRow("hundreds, with a summary") << 300'000 << false << false;
    QTest::newRow("a vertical key axis") << 300'000 << true << false;
    QTest::newRow("log axes") << 300'000 << false << true;
}

// Against the distance to each row and each segment, one by one. With hundreds of rows per pixel, the two rows
// around the key of the click are often far from it, while the line passes right under the pointer.
void TestGraph::aClickFindsTheNearestRowOfADenseLine()
{
    QFETCH(int, rowCount);
    QFETCH(bool, keyIsVertical);
    QFETCH(bool, isLog);
    std::mt19937 random(7);
    std::vector<double> keys(rowCount), values(rowCount);
    for (int i = 0; i < rowCount; ++i)
    {
        keys[i] = 1 + i;
        // Mostly quiet, with rare spikes and a hole.
        const bool isSpike = random() % 997 == 0;
        values[i] = i % 5000 < 40 ? qQNaN() : (isSpike ? 40.0 + random() % 50 : 10.0 + 0.01 * (random() % 100));
    }
    QCPAxis* keyAxis = keyIsVertical ? mPlot->yAxis : mPlot->xAxis;
    QCPAxis* valueAxis = keyIsVertical ? mPlot->xAxis : mPlot->yAxis;
    auto graph = mPlot->axisRect()->add<QCPGraph>(QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis),
                                                  keys, values);
    for (QCPAxis* axis : { keyAxis, valueAxis })
        axis->setScale(isLog ? QCPScale::log() : QCPScale::linear());
    keyAxis->setRange(1, rowCount);
    valueAxis->setRange(1, 100);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY(!graph->hasPendingData() && !graph->pipeline().isBusy());

    std::vector<QPointF> pixels(rowCount);
    for (int i = 0; i < rowCount; ++i)
        pixels[i] = graph->dataPixelPosition(i);
    const QRect rect = mPlot->axisRect()->rect();
    const double tolerance = mPlot->selectionTolerance().px;
    int hits = 0;
    for (int click = 0; click < 60; ++click)
    {
        // Half of the clicks are near a row, so near a spike too.
        const QPointF near = pixels[random() % rowCount];
        const QPointF pos = click % 2 == 0 && qIsFinite(near.x()) && qIsFinite(near.y())
            ? near + QPointF(int(random() % 9) - 4, int(random() % 9) - 4)
            : QPointF(rect.left() + random() % rect.width(), rect.top() + random() % rect.height());
        if (!rect.contains(pos.toPoint()))
            continue;
        double nearestSqr = std::numeric_limits<double>::max(), nearestRowSqr = nearestSqr;
        for (int i = 0; i < rowCount; ++i)
        {
            const double rowSqr = QCPVector2D(pixels[i] - pos).lengthSquared();
            if (rowSqr < nearestRowSqr)
                nearestRowSqr = rowSqr;
            if (i + 1 < rowCount)
            {
                const double lineSqr = QCPVector2D(pos).distanceSquaredToLine(pixels[i], pixels[i + 1]);
                if (lineSqr < nearestSqr)
                    nearestSqr = lineSqr;
            }
        }
        nearestSqr = std::min(nearestSqr, nearestRowSqr);
        QVariant details;
        const double found = graph->selectTest(pos, false, &details);
        if (nearestSqr >= tolerance * tolerance)
        {
            QVERIFY2(found < 0 || found >= tolerance, qPrintable(QString::number(found)));
            continue;
        }
        ++hits;
        QVERIFY2(qAbs(found - std::sqrt(nearestSqr)) < 1e-6,
                 qPrintable(QStringLiteral("%1 instead of %2").arg(found).arg(std::sqrt(nearestSqr))));
        if (nearestRowSqr < tolerance * tolerance)
        {
            const qsizetype row = details.toMap().value("dataIndex").toLongLong();
            QVERIFY(qAbs(QCPVector2D(pixels[row] - pos).lengthSquared() - nearestRowSqr) < 1e-6);
        }
    }
    QVERIFY(hits > 20);
}

void TestGraph::aClickHitsTheLineAsItsStyleDrawsIt_data()
{
    QTest::addColumn<QCPGraph::LineStyle>("style");
    QTest::addColumn<double>("key");
    QTest::addColumn<double>("value");
    QTest::newRow("step left") << QCPGraph::lsStepLeft << 1.9 << 2.0;
    QTest::newRow("step right") << QCPGraph::lsStepRight << 1.1 << 8.0;
    QTest::newRow("step centre, before") << QCPGraph::lsStepCenter << 1.4 << 2.0;
    QTest::newRow("step centre, riser") << QCPGraph::lsStepCenter << 1.5 << 7.0;
    QTest::newRow("impulse") << QCPGraph::lsImpulse << 2.0 << 3.0;
}

// The straight line between the two rows is far from all of these places.
void TestGraph::aClickHitsTheLineAsItsStyleDrawsIt()
{
    QFETCH(QCPGraph::LineStyle, style);
    QFETCH(double, key);
    QFETCH(double, value);
    auto graph = mPlot->axisRect()->line(std::vector<double> { 1, 2 }, std::vector<double> { 2, 8 });
    graph->setLineStyle(style);
    mPlot->xAxis->setRange(0, 3);
    mPlot->yAxis->setRange(-1, 10);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const double distance = graph->selectTest(graph->coordsToPixels(key, value), false);

    QVERIFY2(distance >= 0 && distance < 0.01, qPrintable(QString::number(distance)));
}

void TestGraph::selectTestRectDoesNotMutateState()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setSelectable(QCP::stDataRange);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 35);
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {5.0, 5.0, 5.0}});
    mPlot->replot();

    QPointF tl = mg->coordsToPixels(1.0, 32.0);
    QPointF br = mg->coordsToPixels(3.0, 8.0);
    QRectF rect(tl, br);
    auto sel = mg->selectTestRect(rect.normalized(), false);

    QVERIFY(!sel.isEmpty());
    // selectTestRect is const — must not mutate component selections
    QVERIFY(mg->componentSelection(0).isEmpty());
    QVERIFY(mg->componentSelection(1).isEmpty());
}

void TestGraph::selectTestRectPerComponent()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setSelectable(QCP::stDataRange);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 35);
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {5.0, 5.0, 5.0}});
    mPlot->replot();

    QPointF tl = mg->coordsToPixels(1.0, 32.0);
    QPointF br = mg->coordsToPixels(3.0, 8.0);
    QRectF rect(tl, br);
    auto sel = mg->selectTestRect(rect.normalized(), false);

    // Rect selection flows through selectEvent to apply per-component selections
    bool changed = false;
    mg->selectEvent(nullptr, false, QVariant::fromValue(sel), &changed);

    QVERIFY(changed);
    QCOMPARE(mg->componentSelection(0).dataRangeCount(), 1);
    QVERIFY(mg->componentSelection(1).isEmpty());
}

namespace
{
//! A source larger than INT_MAX that computes every row on demand, with a constant value.
class LargeSource final : public QCPDataSource
{
public:
    static constexpr qsizetype kRows = qsizetype{ INT_MAX } + 1000;
    static constexpr double kValue = 5.0;

    [[nodiscard]] int columnCount() const override { return 1; }
    [[nodiscard]] qsizetype size() const override { return kRows; }
    [[nodiscard]] double keyAt(qsizetype i) const override { return double(i); }
    [[nodiscard]] double valueAt(int, qsizetype) const override { return kValue; }
    [[nodiscard]] QCPRange keyRange(bool& found, QCP::SignDomain) const override
    {
        found = true;
        return QCPRange(0.0, double(kRows - 1));
    }
    [[nodiscard]] QCPRange valueRange(int, bool& found, QCP::SignDomain,
                                      const QCPRange&) const override
    {
        found = true;
        return QCPRange(kValue, kValue);
    }
    [[nodiscard]] qsizetype findBegin(double sortKey, bool) const override
    {
        return qsizetype(std::clamp(std::ceil(sortKey), 0.0, double(kRows)));
    }
    [[nodiscard]] qsizetype findEnd(double sortKey, bool) const override
    {
        return qsizetype(std::clamp(std::floor(sortKey) + 1.0, 0.0, double(kRows)));
    }
};
} // namespace

void TestGraph::aSourceLargerThanIntMaxSelectsAndHitsRows()
{
    const qsizetype target = qsizetype{ INT_MAX } + 5;
    auto source = std::make_shared<LargeSource>();
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->pipeline().deferJobs(); // the resampler summary would read every row; selection does not
    graph->setDataSource(source);
    QCOMPARE(graph->dataCount(), LargeSource::kRows);

    // The view holds a handful of rows around the target; no path may walk the whole source.
    mPlot->xAxis->setRange(double(target) - 2, double(target) + 2);
    mPlot->yAxis->setRange(LargeSource::kValue - 1, LargeSource::kValue + 1);
    graph->setSelectable(QCP::stDataRange);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QCPDataRange rows(target - 2, target + 2);
    const QCPDataSelection selection(rows);
    QCOMPARE(selection.dataPointCount(), qsizetype(4));
    QVERIFY(selection.contains(target));
    graph->setSelection(selection);
    QCOMPARE(graph->selection().dataRangeCount(), 1);
    QCOMPARE(graph->selection().dataRange(0), rows);

    const QPointF pixel = graph->coordsToPixels(double(target), LargeSource::kValue);
    const QRectF band(pixel - QPointF(2, 2), QSizeF(4, 4));
    const QCPDataSelection bandSelection = graph->selectTestRect(band, false);
    QVERIFY(!bandSelection.isEmpty());
    QVERIFY(bandSelection.contains(target));

    QVariant details;
    QVERIFY(graph->selectTest(pixel, false, &details) >= 0.0);
    const auto hit = qcp::hitDataIndex(details);
    QVERIFY(hit.has_value());
    QCOMPARE(*hit, target);
    const QVariant stored = details.toMap().value(QStringLiteral("dataIndex"));
    QCOMPARE(stored.typeId(), int(QMetaType::LongLong));
    QCOMPARE(stored.toLongLong(), qlonglong(target));

    QCPHandle<QCPPlottable> clicked;
    QCPDataPoint point;
    connect(mPlot, &QCustomPlot::plottableClick, mPlot,
            [&](const QCPHandle<QCPPlottable>& plottable, QCPDataPoint at, QMouseEvent*) {
                clicked = plottable;
                point = at;
            });
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, pixel.toPoint());
    QCOMPARE(clicked.get(), static_cast<QCPPlottable*>(graph));
    QCOMPARE(point, (QCPDataPoint { target, 0 }));
}

void TestGraph::selectEventRectSelection()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setSelectable(QCP::stDataRange);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(-5, 35);
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});
    mPlot->replot();

    // Select a rect that covers all data points for both components
    QPointF tl = mg->coordsToPixels(0.5, 35.0);
    QPointF br = mg->coordsToPixels(3.5, -5.0);
    QRectF rect(tl, br);
    auto sel = mg->selectTestRect(rect.normalized(), false);

    bool changed = false;
    mg->selectEvent(nullptr, false, QVariant::fromValue(sel), &changed);

    QVERIFY(changed);
    // Both components should have selections
    QVERIFY(!mg->componentSelection(0).isEmpty());
    QVERIFY(!mg->componentSelection(1).isEmpty());
}

void TestGraph::selectEventSingleComponent()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setSelectable(QCP::stDataRange);
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});

    QVariantMap details;
    details["componentIndex"] = 1;
    details["dataIndex"] = 1;
    QVariant detailsVar = details;

    bool changed = false;
    mg->selectEvent(nullptr, false, detailsVar, &changed);
    QVERIFY(changed);
    QVERIFY(!mg->componentSelection(1).isEmpty());
    QVERIFY(mg->componentSelection(0).isEmpty());
}

void TestGraph::selectEventAdditive()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setSelectable(QCP::stDataRange);
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});

    QVariantMap d0;
    d0["componentIndex"] = 0;
    d0["dataIndex"] = 0;
    bool changed = false;
    mg->selectEvent(nullptr, false, QVariant(d0), &changed);

    QVariantMap d1;
    d1["componentIndex"] = 1;
    d1["dataIndex"] = 1;
    mg->selectEvent(nullptr, true, QVariant(d1), &changed);

    QVERIFY(!mg->componentSelection(0).isEmpty());
    QVERIFY(!mg->componentSelection(1).isEmpty());
}

void TestGraph::deselectEventClearsAll()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setSelectable(QCP::stDataRange);
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});

    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(0, 2)));
    mg->setComponentSelection(1, QCPDataSelection(QCPDataRange(1, 3)));
    QVERIFY(mg->selected());

    bool changed = false;
    mg->deselectEvent(&changed);
    QVERIFY(changed);
    QVERIFY(!mg->selected());
    QVERIFY(mg->componentSelection(0).isEmpty());
    QVERIFY(mg->componentSelection(1).isEmpty());
}

void TestGraph::componentSelectionUpdatesBase()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}});
    QVERIFY(!mg->selected());
    QSignalSpy spy(mg, SIGNAL(selectionChanged()));
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(0, 2)));
    QVERIFY(mg->selected());
    QCOMPARE(spy.count(), 1);
}

void TestGraph::addToLegendCreatesGroupItem()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0},
                std::vector<std::vector<double>>{{10.0, 20.0}, {-1.0, -2.0}});
    mg->setName("B field");
    mg->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    QCOMPARE(mPlot->legend->itemCount(), 1);
    auto* item = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(item != nullptr);
    QCOMPARE(item->graph(), mg);
}

void TestGraph::legendHeaderDoesNotLeakClassNameWhenEmpty()
{
    // A multigraph with no data (0 components) and no name must not surface its
    // C++ class name ("QCPGraph") to the user in the legend.
    auto* mg = mPlot->add<QCPGraph>().get();
    QCOMPARE(mg->componentCount(), 0);
    mg->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    auto* item = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(item != nullptr);
    QVERIFY(item->headerName()
            != QString::fromUtf8(mg->metaObject()->className()));
    QVERIFY(item->headerName().isEmpty());
}

void TestGraph::legendHeaderShowsNameWhileEmpty()
{
    // A named multigraph that has not received data yet keeps showing its name
    // (the loading cue), never the class name.
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setName("b_gse");
    QCOMPARE(mg->componentCount(), 0);
    mg->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    auto* item = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(item != nullptr);
    QCOMPARE(item->headerName(), QStringLiteral("b_gse"));
}

void TestGraph::aOneComponentGraphRowShowsTheGraphName()
{
    // 2.x showed the plottable's name; the default component name is not a name the user gave.
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(QVector<double> { 1, 2 }, QVector<double> { 3, 4 });
    graph->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph)));
    auto* row = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(row);
    QCOMPARE(row->headerName(), QString());
    graph->setName("density");
    QCOMPARE(row->headerName(), QStringLiteral("density"));
}

void TestGraph::aComponentNamedLikeTheDefaultStillShowsItsName()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(QVector<double> { 1, 2 }, QVector<double> { 3, 4 });
    graph->setName("density");
    graph->setComponentName(0, QCPGraph::defaultComponentName(0));
    graph->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph)));
    auto* row = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(row);
    QCOMPARE(row->headerName(), QCPGraph::defaultComponentName(0));
    graph->setComponentName(0, QString());
    QCOMPARE(graph->component(0).name, QCPGraph::defaultComponentName(0));
    QCOMPARE(row->headerName(), QStringLiteral("density"));
}

static QCPGraph* threeColumnGraph(QCustomPlot* plot);
static QCPGroupLegendItem* groupItemOf(QCustomPlot* plot, QCPGraph* mg);

// 2.x drew an empty graph's row with its pen line and its name, before any data arrived.
void TestGraph::anEmptyGraphRowDrawsThePenLine()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setName("loading");
    mg->setPen(QPen(Qt::blue, 4));
    mg->addToLegend(QCPHandle<QCPLegend>(mPlot->legend));
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    mPlot->legend->setVisible(true);
    QCOMPARE(mg->componentCount(), 0);
    auto* row = groupItemOf(mPlot, mg);
    QVERIFY(row);
    QCOMPARE(row->headerName(), QStringLiteral("loading"));

    const QImage image = renderOf(mPlot);
    const QRect r = row->rect();
    const QColor icon = image.pixelColor(r.left() + row->margins().left() + 10,
                                         r.top() + row->rowHeight() / 2);
    QVERIFY2(isBlue(icon), qPrintable(icon.name()));
}

void TestGraph::anExplicitComponentNameWins()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(QVector<double> { 1, 2 }, QVector<double> { 3, 4 });
    graph->setName("density");
    graph->setComponentNames({ "n_e" });
    graph->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph)));
    auto* row = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(row);
    QCOMPARE(row->headerName(), QStringLiteral("n_e"));
}

// Width the collapsed row needs left of its text, mirroring the layout in
// QCPGroupLegendItem::draw(): the component-icon column and the gap after it.
static int collapsedChromeWidth(const QCPLegendItem* item)
{
    constexpr int iconWidth = 20;
    constexpr int iconTextGap = 6;
    return item->margins().left() + item->margins().right() + iconWidth + iconTextGap;
}

void TestGraph::legendCollapsedFitsExpanderMarker()
{
    // The collapsed row is drawn as "<marker> <name>", so the size hint must
    // reserve room for the marker too. It didn't, and QCPGroupLegendItem::draw
    // clips (it does not elide): a group named "H_hi" rendered as "▸ H_".
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 1.0, 2.0 },
                std::vector<std::vector<double>> { { 10.0, 20.0 }, { 1.0, 2.0 } });
    mg->setName("H_hi");
    mg->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    auto* item = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(item);
    QVERIFY(!item->expanded());

    const QFontMetrics fm(mPlot->legend->font());
    const int needed = collapsedChromeWidth(item)
        + fm.horizontalAdvance(QString::fromUtf8("▸ H_hi"));
    QVERIFY2(item->minimumOuterSizeHint().width() >= needed,
             qPrintable(QStringLiteral("collapsed hint %1 < needed %2")
                            .arg(item->minimumOuterSizeHint().width())
                            .arg(needed)));
}

void TestGraph::legendCollapsedFitsBusyIndicator()
{
    // Same row also carries the busy symbol while fetching, which is the only
    // activity cue a graph has before its first data arrives — it must not be
    // pushed out of the drawn text rect by the marker.
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setName("b_gse");
    mg->setBusyShowDelay(std::chrono::milliseconds { 10 });
    mg->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    mg->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(mg->visuallyBusy(), 2000);

    auto* item = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(item);

    const QFontMetrics fm(mPlot->legend->font());
    // No expander yet: before its first data the graph has no component to expand to.
    const QString drawn = mg->effectiveBusyIndicatorSymbol() + QStringLiteral(" b_gse");
    const int needed = collapsedChromeWidth(item) + fm.horizontalAdvance(drawn);
    QVERIFY2(item->minimumOuterSizeHint().width() >= needed,
             qPrintable(QStringLiteral("collapsed busy hint %1 < needed %2")
                            .arg(item->minimumOuterSizeHint().width())
                            .arg(needed)));
}

void TestGraph::removeFromLegendWorks()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0},
                std::vector<std::vector<double>>{{10.0, 20.0}});
    mg->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    QCOMPARE(mPlot->legend->itemCount(), 1);
    mg->removeFromLegend();
    QCOMPARE(mPlot->legend->itemCount(), 0);
}

// A one-column line is a one-component multigraph: an expander would only open a second row
// with the same name.
void TestGraph::legendOneComponentHasNoExpander()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0}, std::vector<std::vector<double>>{{10.0, 20.0}});
    mg->setName("B");
    mg->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    auto* item = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(item);
    QCOMPARE(item->headerRowText(false), QStringLiteral("B"));
    const QSize collapsed = item->minimumOuterSizeHint();
    item->setExpanded(true); // what selecting the component does
    QCOMPARE(item->minimumOuterSizeHint(), collapsed);
}

// The legend icon of a scatter component (no line) used to be a line.
void TestGraph::legendIconDrawsScatterMarkers()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0}, std::vector<std::vector<double>>{{10.0, 20.0}});
    mg->setComponentLineStyle(0, QCPGraph::lsNone);
    mg->setComponentScatterStyle(0, QCPScatterStyle(QCPScatterStyle::ssDisc, Qt::black, Qt::black,QCP::PixelLength { 6 }));
    QImage icon(40, 20, QImage::Format_ARGB32);
    icon.fill(Qt::white);
    {
        QCPPainter painter(&icon);
        mg->drawComponentLegendIcon(&painter, 0, QLineF(0, 10, 40, 10));
    }
    QCOMPARE(icon.pixelColor(20, 10), QColor(Qt::black)); // the marker
    QCOMPARE(icon.pixelColor(2, 10), QColor(Qt::white));  // no line
}

void TestGraph::legendExpandCollapse()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0},
                std::vector<std::vector<double>>{{10.0, 20.0}, {-1.0, -2.0}});
    mg->addToLegend();
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    auto* item = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0));
    QVERIFY(item);
    QVERIFY(!item->expanded());
    item->setExpanded(true);
    QVERIFY(item->expanded());
    // Expanded size should be larger
    QSize expanded = item->minimumOuterSizeHint();
    item->setExpanded(false);
    QSize collapsed = item->minimumOuterSizeHint();
    QVERIFY(expanded.height() > collapsed.height());
}

void TestGraph::legendHeaderClickOpensTheGroupAndSelectsNothing()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->addToLegend(QCPHandle<QCPLegend>(mPlot->legend));
    auto* item = groupItemOf(mPlot, mg);
    QSignalSpy clicked(item, &QCPGroupLegendItem::componentClicked);
    const QVariantMap header { { QStringLiteral("componentIndex"), -1 } };

    item->selectEvent(nullptr, false, header, nullptr);
    QVERIFY(item->expanded());
    item->selectEvent(nullptr, false, header, nullptr);
    QVERIFY(!item->expanded());
    QCOMPARE(item->selectedComponent(), -1);
    QVERIFY(!item->selected());
    QCOMPARE(clicked.count(), 0);
}

void TestGraph::cacheExtendsBeyondVisibleRange()
{
    // Reproducer: fast panning cropped curves because the lines only covered the exact visible
    // range. The recording covers a window wider than the view, so a pan inside that margin is
    // served by a translation and both edges stay covered.
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> keys(21);
    std::vector<double> vals(21, 100.0);
    for (int i = 0; i <= 20; ++i)
        keys[i] = i;
    mg->setData(std::move(keys), std::vector<std::vector<double>> { std::move(vals) });
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->xAxis->setRange(5, 15);
    mPlot->yAxis->setRange(0, 200);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());
    const int recordings = mg->mCore.recordingCount();

    // A quarter of the view to the left: still inside the window the recording covers.
    mPlot->xAxis->setRange(4.5, 14.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(mg->mCore.recordingCount(), recordings);

    const QImage image = renderOf(mPlot);
    const QRect axisRect = mPlot->axisRect()->rect();
    const int y = qRound(mPlot->yAxis->coordToPixel(100));
    QVERIFY2(inkAt(image, axisRect.left() + 2, y), "the panned view has no line at its left edge");
    QVERIFY2(inkAt(image, axisRect.right() - 2, y),
             "the panned view has no line at its right edge");
}

void TestGraph::aVerticalKeyAxisRunsTheLineUpTheRect()
{
    auto* mg = mPlot->axisRect()->add<QCPGraph>(mPlot->yAxis, mPlot->xAxis).get();
    QVERIFY(mg);
    mg->setData(std::vector<double> { 1, 5 }, std::vector<std::vector<double>> { { 10, 50 } });
    mg->setPen(QPen(Qt::red, 3));
    mPlot->yAxis->setRange(0, 6);
    mPlot->xAxis->setRange(0, 60);
    mPlot->replot();
    const QImage image = renderOf(mPlot);
    const auto redAt = [&](double key, double value)
    { return isRed(colourAt(image, pixelOf(mPlot, value, key))); }; // pixelOf() reads x, then y
    QVERIFY(redAt(2, 20));
    QVERIFY(redAt(4, 40));
    QVERIFY(!redAt(2, 40));
}

void TestGraph::renderBasicDoesNotCrash()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}, {-1.0, -2.0, -3.0}});
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(-5, 35);
    mPlot->replot(); // Should not crash
}

void TestGraph::renderWithSelection()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 30.0}});
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(0, 2)));
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 35);
    mPlot->replot(); // Should not crash
}

void TestGraph::aHiddenComponentIsNotDrawn()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 1, 3 }, std::vector<std::vector<double>> { { 10, 10 }, { 20, 20 } });
    mg->setComponentPens({ QPen(Qt::red, 3), QPen(Qt::blue, 3) });
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 30);
    mPlot->replot();
    QVERIFY(isBlue(colourAt(renderOf(mPlot), pixelOf(mPlot, 2, 20))));

    mg->setComponentVisible(1, false);
    mPlot->replot();
    const QImage image = renderOf(mPlot);
    QVERIFY(isRed(colourAt(image, pixelOf(mPlot, 2, 10))));
    QVERIFY(!isBlue(colourAt(image, pixelOf(mPlot, 2, 20))));
}

void TestGraph::renderEmptySource()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    Q_UNUSED(mg);
    mPlot->replot(); // No data source — should not crash
}

void TestGraph::renderAllLineStyles()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0, 4.0, 5.0},
                std::vector<std::vector<double>>{{10.0, 20.0, 15.0, 25.0, 30.0}});
    mPlot->xAxis->setRange(0, 6);
    mPlot->yAxis->setRange(0, 35);

    for (auto style : {QCPGraph::lsNone, QCPGraph::lsLine,
                       QCPGraph::lsStepLeft, QCPGraph::lsStepRight,
                       QCPGraph::lsStepCenter, QCPGraph::lsImpulse}) {
        mg->setLineStyle(style);
        mPlot->replot(); // Should not crash
    }
}

// Reproducer for SciQLop's "zoom moves everything except the graph" bug.
// SciQLopPlot's wheel/pinch handlers (and set_range / axis synchronizers) only
// change the axis range and queue a replot. replot() repaints dirty buffers
// only, and ensureAtLeastOneBufferDirty() dirties the range-dependent layers
// only when NO buffer is dirty yet. So an unrelated dirty buffer (an item
// toggled on the overlay layer, a busy legend entry, a catalog span) makes the
// replot skip the graph layer entirely: axes, grid and spans follow the new
// range, the graph stays at the old one until something else dirties it.
// The drag path never showed it because QCPAxisRect::mouseMoveEvent calls
// markAffectedLayersDirty() explicitly.
static QCPGraph* renderedMultiGraph(QCustomPlot* plot)
{
    auto* mg = plot->add<QCPGraph>().get();
    std::vector<double> keys(21), vals(21);
    for (int i = 0; i <= 20; ++i) { keys[i] = i; vals[i] = i * 10.0; }
    mg->setData(std::move(keys), std::vector<std::vector<double>>{std::move(vals)});
    plot->xAxis->setRange(0, 20);
    plot->yAxis->setRange(0, 200);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    return mg;
}

static void dirtyOverlayBuffer(QCustomPlot* plot)
{
    auto text = plot->add<QCPItemText>();
    text->setLayer(QLatin1String("overlay"));
    plot->replot(QCustomPlot::rpImmediateRefresh); // settle the add
    text->setVisible(false);                        // dirties only the overlay buffer
}

void TestGraph::renderZoomRepaintsWhenAnotherBufferIsDirty()
{
    auto* mg = renderedMultiGraph(mPlot);
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());
    const int recordings = mg->mCore.recordingCount();
    dirtyOverlayBuffer(mPlot);

    mPlot->xAxis->scaleRange(0.5, 10.0); // what SciQLopPlot::wheelEvent/_pinch_zoom do
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY2(mg->mCore.recordingCount() > recordings, "the zoomed view was never drawn fresh");
    const QImage image = renderOf(mPlot);
    QVERIFY2(inkNear(image,
                     QPoint(qRound(mPlot->xAxis->coordToPixel(10)),
                            qRound(mPlot->yAxis->coordToPixel(100)))),
             "the line is missing at the zoomed view");
}

void TestGraph::renderSetRangeRepaintsWhenAnotherBufferIsDirty()
{
    auto* mg = renderedMultiGraph(mPlot);
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());
    const int recordings = mg->mCore.recordingCount();
    dirtyOverlayBuffer(mPlot);

    mPlot->xAxis->setRange(5, 15); // SciQLopPlotAxis::set_range / axis synchronizers
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY2(mg->mCore.recordingCount() > recordings, "the new range was never drawn fresh");
    const QImage image = renderOf(mPlot);
    QVERIFY2(inkNear(image,
                     QPoint(qRound(mPlot->xAxis->coordToPixel(10)),
                            qRound(mPlot->yAxis->coordToPixel(100)))),
             "the line is missing at the new range");
}

void TestGraph::componentVisibilityToggleForcesLayerRepaint()
{
    // A component is shown or hidden through setComponentVisible(): the
    // layer must repaint (not translate its old GPU entries after a pan), or a
    // shown component stays missing until something else forces a repaint.
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> keys(1000);
    std::vector<std::vector<double>> columns(3, std::vector<double>(1000));
    for (int i = 0; i < 1000; ++i)
    {
        keys[i] = i;
        for (int c = 0; c < 3; ++c)
            columns[c][i] = std::sin(i * 0.01 + c);
    }
    mg->setData(std::move(keys), std::move(columns));
    mPlot->xAxis->setRange(0, 1000);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCPLayer* mainLayer = mPlot->layer("main");
    QVERIFY(mainLayer);

    mPlot->xAxis->setRange(50, 1050);
    QVERIFY(mainLayer->canSkipRepaintForTranslation());
    mg->setComponentVisible(1, false);
    QVERIFY2(!mainLayer->canSkipRepaintForTranslation(), "hiding a component must repaint");

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mPlot->xAxis->setRange(100, 1100);
    mg->setComponentVisible(1, true);
    QVERIFY2(!mainLayer->canSkipRepaintForTranslation(), "showing a component must repaint");
}

namespace
{
// Writing a component's field through component(i) must not compile outside the line.
template <class T>
concept CanWriteComponentPen = requires(T& line) { line.component(0).pen = QPen(); };
}

void TestGraph::componentIsReadOnly()
{
    static_assert(std::is_same_v<decltype(std::declval<QCPGraph&>().component(0)),
                                 const QCPLineComponent&>,
                  "component(i) on a non-const line must give a const reference");
    static_assert(!CanWriteComponentPen<QCPGraph>, "component(i) must be read-only");
}

void TestGraph::setComponentPenRedraws()
{
    auto* mg = rampGraph(mPlot, 1000, 3);
    mPlot->xAxis->setRange(0, 1000);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCPLayer* mainLayer = mPlot->layer("main");
    QVERIFY(mainLayer);
    mPlot->xAxis->setRange(50, 1050);
    QVERIFY(mainLayer->canSkipRepaintForTranslation());
    mg->setComponentPen(1, QPen(Qt::red, 2));
    QVERIFY2(!mainLayer->canSkipRepaintForTranslation(), "a component's pen must repaint");
    QCOMPARE(mg->component(1).pen, QPen(Qt::red, 2));
}

void TestGraph::zoomedOutLinesAreThinnedToThePixelWidth_data()
{
    QTest::addColumn<int>("columns");
    QTest::newRow("one column") << 1;
    QTest::newRow("two columns") << 2;   // all visible: the batched all-columns path
}

void TestGraph::zoomedOutLinesAreThinnedToThePixelWidth()
{
    // Zoomed out, L2 holds ~4 min/max bins per pixel. Adaptive sampling must thin them to
    // ~2 points per pixel before the line is recorded; drawing every L2
    // point made a full replot about twice as slow.
    QFETCH(int, columns);
    auto* mg = mPlot->add<QCPGraph>().get();
    const int n = 500'000;
    std::vector<double> keys(n);
    std::vector<std::vector<double>> values(columns, std::vector<double>(n));
    for (int i = 0; i < n; ++i)
    {
        keys[i] = i;
        for (int c = 0; c < columns; ++c)
            values[c][i] = std::sin(i * 0.37 + c) + std::sin(i * 1e-4);
    }
    mg->setData(std::move(keys), std::move(values));
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-2.5, 2.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(mg->mL2Result, "the test needs the L2 path");

    // ~2 points per pixel plus a few interval endpoints; unthinned L2 is ~8 per pixel.
    const int budget = 3 * mPlot->xAxis->axisRect()->width() * columns;
    const int points = mg->mCore.recordedPolylinePointCount();
    QVERIFY2(points <= budget,
             qPrintable(QString("recorded %1 points for a budget of %2").arg(points).arg(budget)));
}

void TestGraph::componentShownAfterARebuildIsDrawnAgain()
{
    // A rebuild of the lines while a component is hidden drops them. Showing it again must
    // record them: the drawn state is otherwise "clean" and the component stays empty.
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> keys(1000);
    std::vector<std::vector<double>> columns(3, std::vector<double>(1000));
    for (int i = 0; i < 1000; ++i)
    {
        keys[i] = i;
        for (int c = 0; c < 3; ++c)
            columns[c][i] = std::sin(i * 0.01 + c);
    }
    mg->setData(std::move(keys), std::move(columns));
    mg->setComponentPens({ QPen(Qt::red, 2), QPen(Qt::blue, 2), QPen(Qt::darkGreen, 2) });
    mPlot->xAxis->setRange(0, 1000);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QRect axisRect = mPlot->axisRect()->rect();
    QVERIFY2(draws(renderOf(mPlot), axisRect, isBlue), "the component was not drawn");

    mg->setComponentVisible(1, false);
    mPlot->xAxis->setRange(0, 200);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(!draws(renderOf(mPlot), axisRect, isBlue), "the hidden component is still drawn");

    mg->setComponentVisible(1, true);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(draws(renderOf(mPlot), axisRect, isBlue), "the shown component was not drawn again");
}

namespace {
QCPGraph* redAndBlueHorizontalLines(QCustomPlot* plot)
{
    auto* mg = plot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{0, 1, 2, 3, 4},
                std::vector<std::vector<double>>{{1, 1, 1, 1, 1}, {2, 2, 2, 2, 2}});
    mg->setComponentPens({QPen(Qt::red, 5), QPen(Qt::blue, 5)});
    plot->xAxis->setRange(0, 4);
    plot->yAxis->setRange(0, 3);
    return mg;
}

QColor pixelOnLine(const QImage& image, QCustomPlot* plot, double value)
{
    const double dpr = image.devicePixelRatio();
    return image.pixelColor(qRound(plot->xAxis->coordToPixel(2) * dpr),
                            qRound(plot->yAxis->coordToPixel(value) * dpr));
}

bool isRed(const QColor& c) { return c.red() > 200 && c.green() < 60 && c.blue() < 60; }
bool isBlue(const QColor& c) { return c.blue() > 200 && c.red() < 60 && c.green() < 60; }
} // namespace

void TestGraph::componentLineStyleOnlyChangesThatComponent()
{
    auto* mg = redAndBlueHorizontalLines(mPlot);
    mPlot->replot();
    mg->setComponentLineStyle(0, QCPGraph::lsNone);

    QCOMPARE(mg->component(0).lineStyle, QCPGraph::lsNone);
    QCOMPARE(mg->component(1).lineStyle, QCPGraph::lsLine);
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const QColor hidden = pixelOnLine(image, mPlot, 1);
    const QColor shown = pixelOnLine(image, mPlot, 2);
    QVERIFY2(!isRed(hidden), qPrintable(QString("component 0 still drawn: %1").arg(hidden.name())));
    QVERIFY2(isBlue(shown), qPrintable(QString("component 1 not drawn: %1").arg(shown.name())));
}

void TestGraph::componentLineStyleChangeIsDrawnOnTheGpu()
{
    mPlot->show();
    if (!QTest::qWaitForWindowExposed(mPlot))
        QSKIP("window not exposed in this environment");
    QCoreApplication::processEvents();
    if (!mPlot->rhi())
        QSKIP("no QRhi available in this environment");
    auto* mg = redAndBlueHorizontalLines(mPlot);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(isRed(pixelOnLine(mPlot->grabFramebuffer(), mPlot, 1)));

    mg->setComponentLineStyle(0, QCPGraph::lsNone);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage frame = mPlot->grabFramebuffer();
    const QColor hidden = pixelOnLine(frame, mPlot, 1);
    const QColor shown = pixelOnLine(frame, mPlot, 2);
    QVERIFY2(!isRed(hidden), qPrintable(QString("component 0 still drawn: %1").arg(hidden.name())));
    QVERIFY2(isBlue(shown), qPrintable(QString("component 1 not drawn: %1").arg(shown.name())));
}

void TestGraph::setLineStyleAppliesToEveryComponent()
{
    auto* mg = redAndBlueHorizontalLines(mPlot);
    mg->setComponentLineStyle(0, QCPGraph::lsNone);
    mg->setLineStyle(QCPGraph::lsStepLeft);
    QCOMPARE(mg->lineStyle(), QCPGraph::lsStepLeft);
    QCOMPARE(mg->component(0).lineStyle, QCPGraph::lsStepLeft);
    QCOMPARE(mg->component(1).lineStyle, QCPGraph::lsStepLeft);
}

void TestGraph::newComponentsTakeTheGraphLineStyle()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setLineStyle(QCPGraph::lsNone);
    mg->setData(std::vector<double>{0, 1}, std::vector<std::vector<double>>{{1, 1}, {2, 2}});
    QCOMPARE(mg->component(0).lineStyle, QCPGraph::lsNone);
    QCOMPARE(mg->component(1).lineStyle, QCPGraph::lsNone);
}

namespace {
bool showWithRhi(QCustomPlot* plot)
{
    plot->show();
    if (!QTest::qWaitForWindowExposed(plot))
        return false;
    QCoreApplication::processEvents();
    return plot->rhi() != nullptr;
}

// A step-left line from (0,0) to (4,2) stays flat at y=0 through x=2;
// a straight line would cross (2,1). Selected and plain pens are both red here.
bool crossesTheDiagonal(QCustomPlot* plot)
{
    const QImage frame = plot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const QColor c = frame.pixelColor(qRound(plot->xAxis->coordToPixel(2) * dpr),
                                      qRound(plot->yAxis->coordToPixel(1) * dpr));
    return c.red() > 150 && c.green() < 100 && c.blue() < 100;
}
} // namespace

void TestGraph::plainReextrusionOnPenChangeNotPan()
{
    const QPen pen(Qt::red, 2);
    qcp::ExtrusionCache cache;
    cache.vertices = {1, 2, 3, 4, 5, 6};
    cache.penWidth = qcp::extrusionPenWidth(pen, 1.0);
    cache.penColor = pen.color().rgba();
    QVERIFY(!qcp::needsReextrusion(cache, false, pen, 1.0));                  // pan frame
    QVERIFY(qcp::needsReextrusion(cache, true, pen, 1.0));                    // fresh lines
    QVERIFY(qcp::needsReextrusion(cache, false, QPen(Qt::red, 3.5), 1.0));    // selected: wider
    QVERIFY(qcp::needsReextrusion(cache, false, QPen(Qt::blue, 2), 1.0));     // selected: colour
    cache.clear();
    QVERIFY(qcp::needsReextrusion(cache, false, pen, 1.0));                   // empty
}

// The uncached stroke path keeps its extrusion in a scratch of the drawing thread. A stroke that
// used what the scratch grew to must keep it - a pan of the same data extrudes the same size - but
// the largest stroke ever drawn cannot hold its buffers for the life of the process.
void TestGraph::aHugeStrokeThenASmallOneGivesTheScratchBack()
{
    qcp::ExtrusionCache cache;
    const std::size_t huge = qcp::STROKE_SCRATCH_LIMIT * 4;
    cache.vertices.resize(huge);
    qcp::trimExtrusionScratch(cache);
    QCOMPARE(cache.vertices.capacity(), huge); // a stroke that used it all keeps it

    cache.vertices.resize(600); // the next stroke is a few hundred vertices
    qcp::trimExtrusionScratch(cache);
    QVERIFY2(cache.vertices.capacity() < qcp::STROKE_SCRATCH_LIMIT,
             qPrintable(QStringLiteral("capacity %1 floats").arg(cache.vertices.capacity())));
    QVERIFY(cache.vertices.empty());

    qcp::ExtrusionCache small;
    small.vertices.resize(600);
    qcp::trimExtrusionScratch(small);
    QCOMPARE(small.vertices.size(), std::size_t(600)); // under the limit: untouched
}

void TestGraph::selectedStepLineKeepsItsSteps()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{0, 4}, std::vector<std::vector<double>>{{0, 2}});
    mg->setComponentPens({QPen(Qt::red, 5)});
    mg->setLineStyle(QCPGraph::lsStepLeft);
    mPlot->xAxis->setRange(-1, 5);
    mPlot->yAxis->setRange(-1, 3);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!crossesTheDiagonal(mPlot));

    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(0, 2)));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(!crossesTheDiagonal(mPlot), "selected step line drawn as a straight line");
}

static bool onScreenIsRed(QCustomPlot* plot, double key, double value)
{
    const QImage frame = plot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const QColor c = frame.pixelColor(qRound(plot->xAxis->coordToPixel(key) * dpr),
                                      qRound(plot->yAxis->coordToPixel(value) * dpr));
    return c.red() > 150 && c.green() < 100 && c.blue() < 100;
}

void TestGraph::committedDataIsDrawnOnScreen()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    mg->setData(std::vector<double>{0, 4}, std::vector<std::vector<double>>{{1, 1}});
    mg->setComponentPens({QPen(Qt::red, 5)});
    mPlot->xAxis->setRange(-1, 5);
    mPlot->yAxis->setRange(0, 4);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(onScreenIsRed(mPlot, 2, 1));
    mg->setData(std::vector<double>{0, 4}, std::vector<std::vector<double>>{{3, 3}});
    QVERIFY(mg->hasPendingData());
    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(onScreenIsRed(mPlot, 2, 3), "the committed data is not on screen");
    QVERIFY2(!onScreenIsRed(mPlot, 2, 1), "the replaced data is still on screen");
}

namespace {
//! Dense enough that the view is drawn from bins.
QCPGraph* denseGraphDrawn(QCustomPlot* plot)
{
    auto* mg = plot->add<QCPGraph>().get();
    const int n = 400'000;
    std::vector<double> keys(n), values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(i * 0.001);
    }
    mg->setData(std::move(keys), std::vector<std::vector<double>> { std::move(values) });
    plot->xAxis->setRange(0, 100'000);
    plot->yAxis->setRange(-1.5, 1.5);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    if (!QTest::qWaitFor([mg] { return !mg->pipeline().isBusy(); }, 5000))
        qWarning("denseGraphDrawn: the pipeline is still busy after 5 s");
    plot->replot(QCustomPlot::rpImmediateRefresh);
    return mg;
}

} // namespace

// A click selection changes the components behind the plottable's back: the recording must follow,
// or the line keeps its old pen.
void TestGraph::clickSelectionRedrawsTheComponent()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 0, 1, 2, 3 }, std::vector<std::vector<double>> { { 0, 1, 0, 1 } });
    mg->setSelectable(QCP::stDataRange);
    mPlot->xAxis->setRange(0, 3);
    mPlot->yAxis->setRange(-1, 2);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const int before = mg->mCore.recordingCount();

    QVariantMap details;
    details.insert("componentIndex", 0);
    details.insert("dataIndex", 1);
    bool changed = false;
    mg->selectEvent(nullptr, false, details, &changed);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(mg->mCore.recordingCount(), before + 1);

    mg->deselectEvent(&changed);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(mg->mCore.recordingCount(), before + 2);
}

// Adaptive sampling off draws every row, not the per-pixel envelope.
void TestGraph::adaptiveSamplingOffRecordsEveryRow()
{
    const int n = 20'000; // raw rows: below the resampling threshold, far more than the pixels
    std::vector<double> keys(n), values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(i * 0.37);
    }
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::move(keys), std::vector<std::vector<double>> { std::move(values) });
    mg->setAdaptiveSampling(false);
    mPlot->xAxis->setRange(0, n - 1);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(mg->mCore.recordedPolylinePointCount(), n);
}

// On a log value axis an impulse drops to the axis' bottom, which moves with the value range: a
// value-axis change must re-record, or the impulses float above the new bottom.
void TestGraph::logValueImpulsesFollowTheValueRange()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 0, 1, 2 }, std::vector<std::vector<double>> { { 10, 100, 10 } });
    mg->setLineStyle(QCPGraph::lsImpulse);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(1, 1000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const int before = mg->mCore.recordingCount();

    mPlot->yAxis->setRange(0.01, 1000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(mg->mCore.recordingCount() > before, "the impulses kept the old axis bottom");
}

// A centre step sits halfway between two points on screen: on a log key axis that is the
// geometric mean of the keys, not their average.
void TestGraph::logKeyCentreStepSitsHalfwayOnScreen()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 1, 10, 100 }, std::vector<std::vector<double>> { { 0, 1, 0 } });
    mg->setLineStyle(QCPGraph::lsStepCenter);
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1, 100);
    mPlot->yAxis->setRange(-1, 2);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    bool found = false;
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& point : *line->points)
                found = found || std::abs(point.x() - std::sqrt(10.0)) < 1e-9;
    QVERIFY2(found, "no step corner at the geometric mean of 1 and 10");
}

// The fill under a centre step steps where the line does.
void TestGraph::logKeyCentreStepFillSitsHalfwayOnScreen()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 1, 10, 100 }, std::vector<std::vector<double>> { { 1, 2, 1 } });
    mg->setLineStyle(QCPGraph::lsStepCenter);
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::red) });
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1, 100);
    mPlot->yAxis->setRange(-1, 3);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    bool found = false;
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
        if (const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command))
            for (const QPointF& point : *fill->upper)
                found = found || std::abs(point.x() - std::sqrt(10.0)) < 1e-9;
    QVERIFY2(found, "the fill does not step at the geometric mean of 1 and 10");
}

// A view beside the data shows no line; a pan back onto the data must.
void TestGraph::anEmptyViewDoesNotOutliveAZoomOut()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* mg = denseGraphDrawn(mPlot);
    // Just past the last row: the window around the view holds rows, the view itself none.
    mPlot->xAxis->setRange(400'010, 500'010);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL2Result);
    const auto drawnInView = [&]
    {
        int points = 0;
        for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
            if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
                points += int(std::ranges::count_if(*line->points, [&](const QPointF& point)
                                                    { return mPlot->xAxis->range().contains(point.x()); }));
        return points;
    };
    QCOMPARE(drawnInView(), 0);

    mPlot->xAxis->setRange(300'010, 400'010); // a pan back onto the data
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(drawnInView() > mPlot->axisRect()->rect().width(), "the empty view was replayed over the data");
}

// A zoom re-records on its own frame; the settle that follows a pan must not record it again.
void TestGraph::aZoomRecordsOnce()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* mg = denseGraphDrawn(mPlot);
    const int before = mg->mCore.recordingCount();
    mPlot->xAxis->setRange(0, 50'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(mg->mCore.recordingCount(), before + 1);
    QTest::qWait(400); // past the 150 ms settle
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(mg->mCore.recordingCount(), before + 1);
}

void TestGraph::panIsRedrawnFreshAfterTheDebounce()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* mg = denseGraphDrawn(mPlot);
    QVERIFY(mg->mL2Result);
    const int recordings = mg->mCore.recordingCount();
    mPlot->xAxis->setRange(25'000, 125'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh); // pan frame: translated
    QTRY_VERIFY2_WITH_TIMEOUT(mg->mCore.recordingCount() > recordings,
                              "the panned view was never drawn fresh", 2000);
}

// The new axis is ranged before the move: only the move itself can mark the resample stale.
void TestGraph::resampledLinesFollowANewKeyAxis()
{
    auto* mg = denseGraphDrawn(mPlot);
    QVERIFY(mg->mL2Result);
    mPlot->xAxis2->setRange(200'000, 300'000);
    mg->setKeyAxis(QCPHandle<QCPAxis>(mPlot->xAxis2));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL2Result);
    QVERIFY2(mg->mL2Result->keyAt(mg->mL2Result->size() - 1) > 250'000,
             "drawn from the resample of the old axis's range");
}

void TestGraph::panIsRedrawnFreshWhileAnotherLayerIsDirty()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* mg = denseGraphDrawn(mPlot);
    // Like a crosshair following the mouse: some other layer is dirty on every replot.
    connect(mPlot, &QCustomPlot::beforeReplot, mPlot,
            [this] { mPlot->layer("overlay")->markDirty(); });
    const int recordings = mg->mCore.recordingCount();
    mPlot->xAxis->setRange(25'000, 125'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY2_WITH_TIMEOUT(mg->mCore.recordingCount() > recordings,
                              "the panned view was never drawn fresh", 2000);
}

static QCPGraph* threeColumnGraph(QCustomPlot* plot)
{
    auto* mg = plot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0, 3.0},
                std::vector<std::vector<double>>{{1, 2, 3}, {0, 1, 2}, {2, 3, 4}});
    mg->setComponentNames({"y", "low", "high"});
    return mg;
}

static QCPGroupLegendItem* groupItemOf(QCustomPlot* plot, QCPGraph* mg)
{
    for (int i = 0; i < plot->legend->itemCount(); ++i)
        if (auto* gi = qobject_cast<QCPGroupLegendItem*>(plot->legend->item(i)))
            if (gi->graph() == mg)
                return gi;
    return nullptr;
}

void TestGraph::legendSkipsComponentsOutOfTheLegend()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentInLegend(2, false);
    QCOMPARE(mg->legendComponents(), (QVector<int>{0, 1}));
    mg->addToLegend(QCPHandle<QCPLegend>(mPlot->legend));
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    auto* gi = groupItemOf(mPlot, mg);
    QVERIFY(gi);
    gi->setExpanded(true);
    const int rh = gi->rowHeight();
    QCOMPARE(gi->minimumOuterSizeHint().height(),
             rh * 3 + gi->margins().top() + gi->margins().bottom());
}

void TestGraph::aClickNamesTheComponent()
{
    auto* mg = threeColumnGraph(mPlot);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(-1, 5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCPHandle<QCPPlottable> clicked;
    QCPDataPoint point;
    connect(mPlot, &QCustomPlot::plottableClick, mPlot,
            [&](const QCPHandle<QCPPlottable>& plottable, QCPDataPoint at, QMouseEvent*) {
                clicked = plottable;
                point = at;
            });
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier,
                      pixelOf(mPlot, 2.0, 3.0)); // component 2, row 1
    QVERIFY2(clicked, "the click missed the graph");
    QCOMPARE(clicked.get(), static_cast<QCPPlottable*>(mg));
    QCOMPARE(point.row, qsizetype(1));
    QCOMPARE(point.component, 2);
}

void TestGraph::legendClickMapsRowsToInLegendComponents()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentInLegend(1, false);
    mg->addToLegend(QCPHandle<QCPLegend>(mPlot->legend));
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    mPlot->legend->setVisible(true);
    auto* gi = groupItemOf(mPlot, mg);
    gi->setExpanded(true);
    mPlot->replot();
    QVariant details;
    const QRect r = gi->rect();
    const int rh = gi->rowHeight();
    QVERIFY(gi->selectTest(QPointF(r.left() + 5, r.top() + 2 * rh + rh / 2), false, &details) >= 0);
    QCOMPARE(details.toMap().value("componentIndex").toInt(), 2);
}

void TestGraph::legendOneInLegendComponentHasNoExpander()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentInLegend(1, false);
    mg->setComponentInLegend(2, false);
    mg->addToLegend(QCPHandle<QCPLegend>(mPlot->legend));
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    auto* gi = groupItemOf(mPlot, mg);
    gi->setExpanded(true);
    QVERIFY(!gi->shownExpanded());
    QCOMPARE(gi->headerRowText(false), QStringLiteral("y"));
}

void TestGraph::legendHeaderClickSelectsTheOnlyInLegendComponent()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentInLegend(0, false);
    mg->setComponentInLegend(2, false);
    mg->addToLegend(QCPHandle<QCPLegend>(mPlot->legend));
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    auto* gi = groupItemOf(mPlot, mg);
    QSignalSpy clicked(gi, &QCPGroupLegendItem::componentClicked);
    QVariantMap details;
    details[QStringLiteral("componentIndex")] = -1;
    gi->selectEvent(nullptr, false, details, nullptr);
    QCOMPARE(clicked.count(), 1);
    QCOMPARE(clicked.first().first().toInt(), 1);
    QCOMPARE(gi->selectedComponent(), 1);
}

void TestGraph::legendSelectTestSurvivesNullMultiGraph()
{
    QCPGroupLegendItem item(mPlot->legend, nullptr);
    item.setOuterRect(QRect(0, 0, 100, 40));
    QVariant details;
    QVERIFY(item.selectTest(QPointF(5, 5), false, &details) >= 0);
    QCOMPARE(details.toMap().value("componentIndex").toInt(), -1);
}

void TestGraph::fillDefaultBrushIsTheOwnerColourAtQuarterAlpha()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentColors({Qt::red, Qt::green, Qt::blue});
    mg->setComponentFill({ .owner = 0, .target = 0.0 });
    const QBrush b = mg->effectiveFillBrush(*mg->componentFill(0));
    QCOMPARE(b.color().rgb(), QColor(Qt::red).rgb());
    QCOMPARE(b.color().alpha(), 64);
}

static QImage renderOf(QCustomPlot* plot)
{
    return plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
}

static bool isRedish(QColor c) { return c.red() > 150 && c.green() < 120 && c.blue() < 120; }

//! The pixel of \a img at the logical point \a p: a framebuffer is in device pixels.
static QColor colourAt(const QImage& img, QPoint p)
{
    const double dpr = img.devicePixelRatio();
    return img.pixelColor(qRound(p.x() * dpr), qRound(p.y() * dpr));
}

// A 1 px line lands on a fractional pixel that depends on the axis rect, so on the fonts: it is
// antialiased over two columns, neither of them pure. Look for the dominant colour within 1 px.
template <typename Dominates>
static bool dominantNear(const QImage& img, QPoint p, Dominates dominates)
{
    const double dpr = img.devicePixelRatio();
    const QPoint device(qRound(p.x() * dpr), qRound(p.y() * dpr));
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
            if (dominates(img.pixelColor(device + QPoint(dx, dy))))
                return true;
    return false;
}

static bool redNear(const QImage& img, QPoint p)
{
    return dominantNear(img, p, [](QColor c) { return c.red() - std::max(c.green(), c.blue()) > 80; });
}

static bool blueNear(const QImage& img, QPoint p)
{
    return dominantNear(img, p, [](QColor c) { return c.blue() - std::max(c.red(), c.green()) > 80; });
}

// Export renders (toPixmap) never stage a source; a live replot does, and the plot swaps the
// staged source in on its debounce timer, never on replot().
static bool commitEmptyWindow(QCustomPlot* plot, QCPGraph* mg)
{
    plot->replot(QCustomPlot::rpImmediateRefresh);
    // The replacement is only staged with the deferred swap on; a live replot
    // then commits it through the plot's sweep.
    mg->setDeferredDataSwap(true);
    const std::vector<double> none;
    mg->setDataSource(std::make_shared<QCPRowMajorDataSource<double, double>>(
        std::span<const double>(none), none.data(), 0, 3, 3, qcp::unowned));
    if (!mg->hasPendingData())
        return false;
    if (!QTest::qWaitFor([mg] { return !mg->hasPendingData(); }, 5000))
        return false;
    return mg->dataSource()->size() == 0 && mg->dataSource()->columnCount() == 0;
}

void TestGraph::fillToZeroColoursBelowTheCurveOnly()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    std::vector<double> x(200), y(200);
    for (int i = 0; i < 200; ++i) { x[i] = i; y[i] = 5.0; }
    mg->setData(std::move(x), std::vector<std::vector<double>>{std::move(y)});
    mg->setComponentColors({Qt::red});
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::red) });
    mPlot->xAxis->setRange(0, 199);
    mPlot->yAxis->setRange(-5, 10);
    const QImage img = renderOf(mPlot);
    const QRect r = mPlot->axisRect()->rect();
    const int xm = r.center().x();
    QVERIFY(isRedish(img.pixelColor(xm, int(mPlot->yAxis->coordToPixel(2.5)))));
    QVERIFY(!isRedish(img.pixelColor(xm, int(mPlot->yAxis->coordToPixel(7.5)))));
    QVERIFY(!isRedish(img.pixelColor(xm, int(mPlot->yAxis->coordToPixel(-2.5)))));
}

void TestGraph::hiddenEdgeLinesKeepTheirFill()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentLineStyle(1, QCPGraph::lsNone);
    mg->setComponentLineStyle(2, QCPGraph::lsNone);
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
                                   { .brush = QBrush(Qt::red), .firstComponent = 1,
                                     .secondComponent = 2 }));
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(-1, 5);
    const QImage img = renderOf(mPlot);
    // y = 1.5, not 2: the probe must miss column 0's line, which goes through (2, 2).
    QVERIFY(isRedish(img.pixelColor(int(mPlot->xAxis->coordToPixel(2)),
                                    int(mPlot->yAxis->coordToPixel(1.5)))));
}

void TestGraph::hidingAnEdgeRemovesTheFillAndShowingBringsItBack()
{
    auto* mg = threeColumnGraph(mPlot);
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
                                   { .brush = QBrush(Qt::red), .firstComponent = 1,
                                     .secondComponent = 2 }));
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(-1, 5);
    renderOf(mPlot); // lays the axis rect out before the probe is placed
    const QPoint inside(int(mPlot->xAxis->coordToPixel(2)), int(mPlot->yAxis->coordToPixel(1.5)));
    mg->setComponentVisible(2, false);
    QVERIFY(!isRedish(renderOf(mPlot).pixelColor(inside)));
    mg->setComponentVisible(2, true);
    QVERIFY(isRedish(renderOf(mPlot).pixelColor(inside)));
}

void TestGraph::fillBreaksAtAKeyGap()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{0, 1, 2, 3, 20, 21, 22, 23},
                std::vector<std::vector<double>>{{5, 5, 5, 5, 5, 5, 5, 5}});
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::red) });
    mPlot->xAxis->setRange(0, 23);
    mPlot->yAxis->setRange(-1, 6);
    const QImage img = renderOf(mPlot);
    QVERIFY(isRedish(img.pixelColor(int(mPlot->xAxis->coordToPixel(1)),
                                    int(mPlot->yAxis->coordToPixel(2)))));
    QVERIFY(!isRedish(img.pixelColor(int(mPlot->xAxis->coordToPixel(11)),
                                     int(mPlot->yAxis->coordToPixel(2)))));
}

// The rows far left of the view keep the drawn window from starting at row 0.
void TestGraph::fillBreaksAtAKeyGapPastTheFirstRow()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{-100, -99, -98, -97, 0, 1, 2, 3, 20, 21, 22, 23},
                std::vector<std::vector<double>>{std::vector<double>(12, 5.0)});
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::red) });
    mPlot->xAxis->setRange(0, 23);
    mPlot->yAxis->setRange(-1, 6);
    const QImage img = renderOf(mPlot);
    QVERIFY(isRedish(img.pixelColor(int(mPlot->xAxis->coordToPixel(1)),
                                    int(mPlot->yAxis->coordToPixel(2)))));
    QVERIFY(!isRedish(img.pixelColor(int(mPlot->xAxis->coordToPixel(11)),
                                     int(mPlot->yAxis->coordToPixel(2)))));
    QVERIFY(isRedish(img.pixelColor(int(mPlot->xAxis->coordToPixel(21)),
                                    int(mPlot->yAxis->coordToPixel(2)))));
}

void TestGraph::fillOnALogAxisClampsAZeroBaseline()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1, 2, 3}, std::vector<std::vector<double>>{{10, 10, 10}});
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::red) });
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(0.1, 100);
    const QImage img = renderOf(mPlot);
    const QRect r = mPlot->axisRect()->rect();
    QVERIFY(isRedish(img.pixelColor(r.center().x(), r.bottom() - 8))); // above the inward ticks
    QVERIFY(!isRedish(img.pixelColor(r.center().x(), int(mPlot->yAxis->coordToPixel(50)))));
}

static QCPGraph* bandDownToZeroOnALogAxis(QCustomPlot* plot)
{
    auto* mg = plot->add<QCPGraph>().get();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    mg->setData(std::vector<double>{1, 2, 3, 4},
                std::vector<std::vector<double>>{{0, 0, nan, 0}, {10, 10, 10, 10}});
    QCP_CHECK(plot->axisRect()->fillBetween(QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
                                   { .brush = QBrush(Qt::red), .firstComponent = 1,
                                     .secondComponent = 0 }),
              "the fill cannot be made between the graph and itself");
    plot->yAxis->setScale(QCPScale::log());
    plot->xAxis->setRange(1, 4);
    plot->yAxis->setRange(0.1, 100);
    return mg;
}

void TestGraph::bandEdgeAtZeroOnALogAxisReachesTheEdge()
{
    bandDownToZeroOnALogAxis(mPlot);
    const QImage img = renderOf(mPlot);
    const QRect r = mPlot->axisRect()->rect();
    const int x = int(mPlot->xAxis->coordToPixel(1.5));
    QVERIFY(isRedish(img.pixelColor(x, r.bottom() - 8))); // above the inward ticks
    QVERIFY(!isRedish(img.pixelColor(x, int(mPlot->yAxis->coordToPixel(50)))));
}

void TestGraph::fillsFollowTheViewOnTheGpu()
{
    if (!showWithRhi(mPlot))
        QSKIP("no exposed window with a QRhi in this environment");
    auto* mg = threeColumnGraph(mPlot);
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
                                   { .brush = QBrush(Qt::red), .firstComponent = 1,
                                     .secondComponent = 2 }));
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(-1, 5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mPlot->plottableRhiLayer(mg->layer())); // the GPU branch ran, not only the export one
    const QPoint inside(int(mPlot->xAxis->coordToPixel(2)), int(mPlot->yAxis->coordToPixel(1.5)));
    QVERIFY2(isRedish(colourAt(mPlot->grabFramebuffer(), inside)),
             "the fill is not drawn for the first view");

    mPlot->xAxis->setRange(1.5, 2.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(isRedish(colourAt(mPlot->grabFramebuffer(), inside)),
             "the fill is not drawn for the zoomed view");

    mPlot->xAxis->setRange(1.55, 2.55);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(isRedish(colourAt(mPlot->grabFramebuffer(), inside)),
             "the fill is not drawn after a pan inside the window");
}

// The GPU pans the cached strip: an edge stopped at the axis bottom would come into view.
void TestGraph::bandEdgeAtZeroOnALogAxisStaysPastTheEdgeUnderAGpuPan()
{
    if (!showWithRhi(mPlot))
        QSKIP("no exposed window with a QRhi in this environment");
    auto* mg = bandDownToZeroOnALogAxis(mPlot);
    mPlot->axisRect()->setAutoMargins(QCP::msNone); // new tick labels must not resize the rect
    mPlot->axisRect()->setMargins(QMargins(50, 20, 20, 30));
    mPlot->xAxis->setTicks(false);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mPlot->plottableRhiLayer(mg->layer()));

    mPlot->yAxis->setRange(0.05, 50); // the content moves up a tenth of the axis
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QImage frame = mPlot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const QRect r = mPlot->axisRect()->rect();
    const QColor c = frame.pixelColor(qRound(mPlot->xAxis->coordToPixel(1.5) * dpr),
                                      qRound((r.bottom() - 3) * dpr));
    QVERIFY2(isRedish(c), qPrintable(c.name()));
}

void TestGraph::autoScaleIncludesHiddenLineBandEdges()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentLineStyle(2, QCPGraph::lsNone);
    bool found = false;
    QCOMPARE(mg->getValueRange(found).upper, 4.0);
}

void TestGraph::fillFollowsADownsampledLine()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    const int n = 500'000;
    const double period = n / 5.0;
    std::vector<double> keys(n), values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(2 * M_PI * i / period);
    }
    mg->setData(std::move(keys), std::vector<std::vector<double>>{std::move(values)});
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::red) });
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(mg->mL2Result, "the test needs the L2 path");
    const QImage img = renderOf(mPlot);
    const int crest = int(mPlot->xAxis->coordToPixel(period / 4));
    QVERIFY(isRedish(img.pixelColor(crest, int(mPlot->yAxis->coordToPixel(0.5)))));
    QVERIFY(!isRedish(img.pixelColor(crest, int(mPlot->yAxis->coordToPixel(1.3)))));
}

void TestGraph::legendIconDrawsTheLineOverTheSwatch()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1, 2}, std::vector<std::vector<double>>{{1, 1}});
    mg->setComponentPens({QPen(Qt::blue, 3)});
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::red) });
    QImage img(40, 20, QImage::Format_ARGB32);
    img.fill(Qt::white);
    QCPPainter p(&img);
    mg->drawComponentLegendIcon(&p, 0, QLineF(0, 10, 40, 10));
    p.end();
    const QColor onTheLine = img.pixelColor(20, 10);
    QVERIFY2(onTheLine.blue() > 150 && onTheLine.red() < 100, qPrintable(onTheLine.name()));
    QVERIFY(isRedish(img.pixelColor(20, 6)));
}

static QCPGraph* errorBarGraph(QCustomPlot* plot, int n, double spacing)
{
    std::vector<double> x(n), y(n), lo(n), hi(n);
    for (int i = 0; i < n; ++i) { x[i] = i * spacing; y[i] = 5; lo[i] = 3; hi[i] = 7; }
    auto* mg = plot->add<QCPGraph>().get();
    mg->setData(std::move(x), std::vector<std::vector<double>>{std::move(y), std::move(lo), std::move(hi)});
    mg->setComponentColors({Qt::red, Qt::red, Qt::red});
    mg->setComponentLineStyle(0, QCPGraph::lsNone);
    mg->setComponentLineStyle(1, QCPGraph::lsNone);
    mg->setComponentLineStyle(2, QCPGraph::lsNone);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    return mg;
}

void TestGraph::sparseErrorBarsAreDrawnAsBars()
{
    errorBarGraph(mPlot, 5, 1.0);
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    const QImage img = renderOf(mPlot);
    const int xBar = int(mPlot->xAxis->coordToPixel(2));
    const int xBetween = int(mPlot->xAxis->coordToPixel(2.5));
    const int yInside = int(mPlot->yAxis->coordToPixel(4));
    QVERIFY(redNear(img, QPoint(xBar, yInside)));
    QVERIFY(!isRedish(img.pixelColor(xBetween, yInside)));
}

// A vertical key axis turns the bars: the stems run along the value, now the x pixel axis.
void TestGraph::verticalKeyErrorBarsRunAlongTheValue()
{
    std::vector<double> keys { 0, 1, 2, 3, 4 };
    auto* mg = mPlot->axisRect()->add<QCPGraph>(mPlot->yAxis, mPlot->xAxis).get();
    mg->setData(std::move(keys), std::vector<std::vector<double>> { std::vector<double>(5, 5),
                                                                    std::vector<double>(5, 3),
                                                                    std::vector<double>(5, 7) });
    mg->setComponentColors({ Qt::red, Qt::red, Qt::red });
    for (int c = 0; c < 3; ++c)
        mg->setComponentLineStyle(c, QCPGraph::lsNone);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    mPlot->yAxis->setRange(-0.5, 4.5);
    mPlot->xAxis->setRange(0, 10);
    const QImage img = renderOf(mPlot);
    const int yBar = int(mPlot->yAxis->coordToPixel(2));
    const int yBetween = int(mPlot->yAxis->coordToPixel(2.5));
    const int xInside = int(mPlot->xAxis->coordToPixel(4));
    QVERIFY(redNear(img, QPoint(xInside, yBar)));
    QVERIFY(!isRedish(img.pixelColor(xInside, yBetween)));
}

void TestGraph::denseErrorBarsBecomeABand()
{
    errorBarGraph(mPlot, 2000, 0.01);
    mPlot->xAxis->setRange(0, 20);
    mPlot->yAxis->setRange(0, 10);
    const QImage img = renderOf(mPlot);
    const QColor between = img.pixelColor(int(mPlot->xAxis->coordToPixel(10.003)),
                                          int(mPlot->yAxis->coordToPixel(4)));
    QVERIFY(between.red() > between.green() + 30); // translucent red band, everywhere
}

void TestGraph::errorBoundsBelowZeroOnALogAxisReachTheEdge()
{
    auto* mg = errorBarGraph(mPlot, 3, 1.0);
    std::vector<double> x{0, 1, 2}, y{1, 1, 1}, lo{-1, -1, -1}, hi{2, 2, 2};
    mg->setData(std::move(x), std::vector<std::vector<double>>{std::move(y), std::move(lo), std::move(hi)});
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(0.1, 10);
    mPlot->xAxis->setTicks(false); // the tick at x = 1 would cover the bottom rows
    const QImage img = renderOf(mPlot);
    const QRect r = mPlot->axisRect()->rect();
    const int xStem = int(mPlot->xAxis->coordToPixel(1));
    bool lit = false;
    for (int dy = 1; dy <= 3; ++dy)
        for (int dx = 0; dx <= 1; ++dx) // antialiased: a 1 px stem straddles two columns
        {
            const QColor c = img.pixelColor(xStem + dx, r.bottom() - dy);
            lit = lit || c.red() > c.green() + 60;
        }
    QVERIFY(lit); // the stem reaches the bottom edge
    // ... and stops there: in data space that is the axis' lower bound.
    const auto bars = mg->errorBarRows(*mg->componentErrorBars(0), *mg->dataSource().get(), 0, 3);
    QCOMPARE(bars[1].lower, 0.1);
}

// A band's bound <= 0 goes two axis lengths out, like a fill edge: the GPU pans the cached band,
// and one stopping at the edge would show its end. Bars keep stopping at the edge.
void TestGraph::errorBandBoundsBelowZeroOnALogAxisAreClampedLikeABaseline()
{
    auto* mg = errorBarGraph(mPlot, 3, 1.0);
    std::vector<double> x{0, 1, 2}, y{1, 1, 1}, lo{-1, 0, 0.5}, hi{2, 2, 2};
    mg->setData(std::move(x), std::vector<std::vector<double>>{std::move(y), std::move(lo), std::move(hi)});
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(0.1, 10);
    renderOf(mPlot); // lays the axis rect out
    const auto rows = mg->errorBandRows(*mg->componentErrorBars(0), *mg->dataSource().get(), 0, 3);
    QCOMPARE(rows[0].a, 0.1);
    QCOMPARE(rows[1].a, 0.1);
    QCOMPARE(rows[2].a, 0.5);
}

void TestGraph::selectedErrorBarsUseTheSelectedPen()
{
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 2));
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(0, 5)));
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    QImage img = renderOf(mPlot);
    const QPoint bar(int(mPlot->xAxis->coordToPixel(2)), int(mPlot->yAxis->coordToPixel(4)));
    QVERIFY2(blueNear(img, bar), qPrintable(img.pixelColor(bar).name()));
    mg->setComponentSelection(0, QCPDataSelection());
    img = renderOf(mPlot);
    QVERIFY(redNear(img, bar));
}

// The bars are a polyline like any other: a dashed pen takes the GPU dash pipeline, and a pen the
// GPU cannot fill is rasterised. Neither may leave a gap where the bars should be.
void TestGraph::onlySelectedErrorBarsTakeTheSelectedPen()
{
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    mg->setSelectable(QCP::stMultipleDataRanges);
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 2));
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(1, 2)));
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    const QImage img = renderOf(mPlot);
    const QPoint selectedBar(int(mPlot->xAxis->coordToPixel(1)), int(mPlot->yAxis->coordToPixel(4)));
    const QPoint plainBar(int(mPlot->xAxis->coordToPixel(3)), int(mPlot->yAxis->coordToPixel(4)));
    QVERIFY2(blueNear(img, selectedBar), qPrintable(img.pixelColor(selectedBar).name()));
    QVERIFY2(redNear(img, plainBar), qPrintable(img.pixelColor(plainBar).name()));
}

void TestGraph::selectedRowsOfADenseErrorBandKeepTheirColours()
{
    auto* mg = errorBarGraph(mPlot, 2000, 0.01);
    mg->setSelectable(QCP::stMultipleDataRanges);
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 2));
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(0, 1000)));
    mPlot->xAxis->setRange(0, 20);
    mPlot->yAxis->setRange(0, 10);
    const QImage img = renderOf(mPlot);
    const QColor selected = img.pixelColor(pixelOf(mPlot, 5.0, 5.0));
    const QColor plain = img.pixelColor(pixelOf(mPlot, 15.0, 5.0));
    QVERIFY2(selected.blue() > selected.red() + 30, qPrintable(selected.name()));
    QVERIFY2(plain.red() > plain.blue() + 30, qPrintable(plain.name()));
}

void TestGraph::anAlternatingDenseErrorBandRecordsTwoFills()
{
    auto* mg = errorBarGraph(mPlot, 2000, 0.01);
    mg->setSelectable(QCP::stMultipleDataRanges);
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 2));
    QCPDataSelection selection;
    for (qsizetype row = 0; row < 2000; row += 2)
        selection.addDataRange(QCPDataRange(row, row + 1), false);
    selection.simplify();
    mg->setComponentSelection(0, selection);
    mPlot->xAxis->setRange(0, 20);
    mPlot->yAxis->setRange(0, 10);
    renderOf(mPlot);
    int fills = 0;
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
    {
        const auto* fill = std::get_if<qcp::FillBetweenCmd>(&command);
        if (!fill)
            continue;
        ++fills;
        QCOMPARE(fill->brush.color().alpha(), 64);
    }
    QCOMPARE(fills, 2);
}

void TestGraph::dashedErrorBarsAreDrawn()
{
    if (!showWithRhi(mPlot))
        QSKIP("no exposed window with a QRhi in this environment");
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    const QPen bars[] = { QPen(Qt::red, 2, Qt::DashLine), QPen(Qt::red, 2) };
    mg->setComponentPens({ bars[0], bars[1], bars[1] });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mPlot->plottableRhiLayer(mg->layer())); // the GPU branch ran, not only the export one

    // How many pixels of the bar over key 2, between the values 3 and 7, are inked at all: a dash
    // pattern leaves gaps down the column, so the count is what says the bar is drawn.
    const auto barInk = [&](const QImage& frame)
    {
        const double dpr = frame.devicePixelRatio();
        const int x = qRound(mPlot->xAxis->coordToPixel(2) * dpr);
        const int top = qRound(mPlot->yAxis->coordToPixel(7) * dpr);
        const int bottom = qRound(mPlot->yAxis->coordToPixel(3) * dpr);
        int ink = 0;
        for (int y = top; y <= bottom; ++y)
        {
            bool hit = false;
            for (int dx = -1; dx <= 1 && !hit; ++dx)
            {
                const QColor c = frame.pixelColor(QPoint(x + dx, y));
                hit = c.red() > 150 && c.green() < 120 && c.blue() < 120;
            }
            ink += hit ? 1 : 0;
        }
        return ink;
    };
    const int dashed = barInk(mPlot->grabFramebuffer());
    QVERIFY2(dashed > 5, qPrintable(QStringLiteral("a dashed error bar is not drawn: %1 pixels")
                                        .arg(dashed)));

    QLinearGradient gradient(0, 0, 0, 1);
    gradient.setCoordinateMode(QGradient::ObjectBoundingMode);
    gradient.setColorAt(0.0, Qt::red);
    gradient.setColorAt(1.0, Qt::red);
    const QPen textured(QBrush(gradient), 2);
    mg->setComponentPens({ textured, textured, textured });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const int filled = barInk(mPlot->grabFramebuffer());
    QVERIFY2(filled > 5,
             qPrintable(QStringLiteral("a pen the GPU cannot fill lost the bars: %1 pixels")
                            .arg(filled)));
}

void TestGraph::errorBarsAreDroppedWhenABoundColumnDisappears()
{
    auto* mg = errorBarGraph(mPlot, 3, 1.0);
    mg->setData(std::vector<double>{0, 1}, std::vector<std::vector<double>>{{1, 1}, {0, 0}});
    QVERIFY(!mg->componentErrorBars(0).has_value());
}

void TestGraph::anEmptySourceKeepsFillsAndErrorBars()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentFill({ .owner = 2, .target = 0.0 });
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    mg->setData(std::vector<double>{}, std::vector<std::vector<double>>{{}});
    QCOMPARE(mg->componentCount(), 3);
    mg->setDataSource(std::shared_ptr<QCPDataSource>());
    mg->setData(std::vector<double>{1, 2, 3},
                std::vector<std::vector<double>>{{1, 2, 3}, {0, 1, 2}, {2, 3, 4}});
    QVERIFY(mg->componentFill(2).has_value());
    QVERIFY(mg->componentErrorBars(0).has_value());
    mg->setData(std::vector<double>{1, 2}, std::vector<std::vector<double>>{{1, 2}, {0, 1}});
    QVERIFY(!mg->componentFill(2).has_value()); // a non-empty narrower source is still lossy
}

// A (0, 3) row-major window degrades to a 0-column source: it says nothing about the columns.
void TestGraph::anEmptySourceKeepsTheComponents()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentColors({Qt::red, Qt::green, Qt::blue});
    mg->setComponentLineStyle(1, QCPGraph::lsNone);
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
                                   { .brush = QBrush(Qt::red), .firstComponent = 1,
                                     .secondComponent = 2 }));
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(-1, 5);
    QImage img = renderOf(mPlot);
    const QPoint inBand(int(mPlot->xAxis->coordToPixel(2)), int(mPlot->yAxis->coordToPixel(1.5)));
    QVERIFY(isRedish(img.pixelColor(inBand)));
    QVERIFY(commitEmptyWindow(mPlot, mg));
    QCOMPARE(mg->componentCount(), 3);
    QCOMPARE(mg->component(0).name, QStringLiteral("y"));
    QCOMPARE(mg->component(2).pen.color(), QColor(Qt::blue));
    QCOMPARE(mg->component(1).lineStyle, QCPGraph::lsNone);
    QVERIFY(!isRedish(renderOf(mPlot).pixelColor(inBand)));
    mg->setData(std::vector<double>{1, 2, 3},
                std::vector<std::vector<double>>{{1, 2, 3}, {0, 1, 2}, {2, 3, 4}});
    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    QVERIFY(isRedish(renderOf(mPlot).pixelColor(inBand)));
}

void TestGraph::anEmptyWiderSourceDoesNotGrowTheComponents()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setData(std::vector<double>{}, std::vector<std::vector<double>>(5));
    QCOMPARE(mg->dataSource()->columnCount(), 5);
    QCOMPARE(mg->componentCount(), 3);
}

void TestGraph::aStagedEmptyWiderSourceDoesNotGrowTheComponents()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setDeferredDataSwap(true);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mg->setData(std::vector<double>{}, std::vector<std::vector<double>>(5));
    QVERIFY(mg->hasPendingData());
    QCOMPARE(mg->componentCount(), 3);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->hasPendingData(), 5000);
    QCOMPARE(mg->dataSource()->columnCount(), 5);
    QCOMPARE(mg->componentCount(), 3);
}

void TestGraph::aFirstEmptySourceAcceptsItsColumns()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{}, std::vector<std::vector<double>>(5));
    QCOMPARE(mg->componentCount(), 0);
    mg->setComponentFill({ .owner = 4, .target = 0.0 });
    MisuseScope misuse;
    mg->setComponentFill({ .owner = 5, .target = 0.0 }); // no such column: refused
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QVERIFY(!mg->componentFill(5).has_value());
}

// A decoration set during an empty window must not wake on a later, unrelated wider source.
void TestGraph::aNarrowerSourceDropsDecorationsSetDuringAnEmptyWindow()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{}, std::vector<std::vector<double>>(5));
    mg->setComponentFill({ .owner = 4, .target = 0.0 });
    mg->setComponentErrorBars({ .value = 0, .lower = 3, .upper = 4 });
    mg->setData(std::vector<double>{1, 2}, std::vector<std::vector<double>>{{1, 2}, {3, 4}});
    mg->setData(std::vector<double>{1, 2}, std::vector<std::vector<double>>(5, {1, 2}));
    QVERIFY(!mg->componentFill(4).has_value());
    QVERIFY(!mg->componentErrorBars(0).has_value());
}

void TestGraph::keptComponentsStayEditableDuringAnEmptyWindow()
{
    auto* mg = threeColumnGraph(mPlot);
    QVERIFY(commitEmptyWindow(mPlot, mg));
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    MisuseScope misuse;
    mg->setComponentFill({ .owner = 3, .target = 0.0 }); // no such column: refused
    QCOMPARE(MisuseScope::count(), std::size_t(1));
    QVERIFY(!mg->componentFill(3).has_value());
}

void TestGraph::errorBarsRejectBadColumns()
{
    auto* mg = threeColumnGraph(mPlot);
    MisuseScope misuse;
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 1 }); // two edges on one column: refused
    mg->setComponentErrorBars({ .value = 0, .lower = 0, .upper = 2 }); // the line on an error column: refused
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 5 }); // no such column: refused
    mg->setComponentErrorBars({ .value = 5, .lower = 1, .upper = 2 }); // the line on a missing column: refused
    mg->setComponentErrorBars({ .value = 0, .lower = 5, .upper = 2 }); // an edge on a missing column: refused
    QCOMPARE(MisuseScope::count(), std::size_t(5));
    QVERIFY(!mg->componentErrorBars(0).has_value());
    QVERIFY(!mg->componentErrorBars(5).has_value());
}

void TestGraph::capWidthChangeShowsOnTheNextFrame()
{
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    renderOf(mPlot); // lays the axis rect out: pixel coordinates are meaningless before
    const QPoint capEdge(int(mPlot->xAxis->coordToPixel(2)) + 8, int(mPlot->yAxis->coordToPixel(7)));
    QVERIFY(!isRedish(renderOf(mPlot).pixelColor(capEdge)));
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 20 } });
    QVERIFY(redNear(renderOf(mPlot), capEdge));
}

void TestGraph::errorBarsAreDrawnOnTheGpuPath()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* sparse = errorBarGraph(mPlot, 5, 1.0);
    sparse->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 20 } }); // wide caps: a clear target at the top edge
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    // A sparse set draws its caps as lines, a few pixels either side of the bar.
    QVERIFY(redNear(
        mPlot->grabFramebuffer(),
        QPoint(int(mPlot->xAxis->coordToPixel(2)) + 8, int(mPlot->yAxis->coordToPixel(7)))));

    QVERIFY(mPlot->clearPlottables());
    auto* dense = errorBarGraph(mPlot, 2000, 0.01);
    mPlot->xAxis->setRange(0, 20);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!dense->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    // A dense set fills the span instead: a translucent band between lower and upper.
    const QImage denseFrame = mPlot->grabFramebuffer();
    const QColor inside = colourAt(denseFrame, QPoint(int(mPlot->xAxis->coordToPixel(9.5)),
                                                      int(mPlot->yAxis->coordToPixel(5.5))));
    QVERIFY2(inside.red() > 200 && inside.red() - inside.green() > 15, qPrintable(inside.name()));
}

void TestGraph::errorBarsHideTheirBoundsFromTheLegend()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    QCOMPARE(mg->legendComponents(), (QVector<int>{0}));
}

void TestGraph::legendIconOfErrorBarsHasABarGlyph()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentColors({Qt::red, Qt::red, Qt::red});
    mg->setComponentLineStyle(0, QCPGraph::lsNone);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    QImage img(40, 20, QImage::Format_ARGB32);
    img.fill(Qt::white);
    QCPPainter p(&img);
    mg->drawComponentLegendIcon(&p, 0, QLineF(0, 10, 40, 10));
    p.end();
    QVERIFY(isRedish(img.pixelColor(20, 7)));   // the stem
    QVERIFY(!isRedish(img.pixelColor(5, 7)));   // no line
}

void TestGraph::errorBoundsSetBeforeDataStayOutOfTheLegend()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    mg->setData(std::vector<double>{1, 2}, std::vector<std::vector<double>>{{1, 1}, {0, 0}, {2, 2}});
    QCOMPARE(mg->legendComponents(), (QVector<int>{0}));
}

void TestGraph::anInLegendIndexPastTheEndIsIgnored()
{
    test_misuse::Scoped misuse;
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentInLegend(3, false);
    mg->setComponentInLegend(-1, false);
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
    QCOMPARE(mg->legendComponents(), (QVector<int>{0, 1, 2}));
}

void TestGraph::aNullSourceClearsTheComponents()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setDataSource(std::shared_ptr<QCPDataSource>());
    QCOMPARE(mg->componentCount(), 0);
}

// --- A decoration change repaints the layer: a pan would otherwise translate the old pixels ---

static QCPGraph* settledThreeColumnGraph(QCustomPlot* plot)
{
    auto* mg = plot->add<QCPGraph>().get();
    std::vector<double> keys(1000);
    std::vector<std::vector<double>> columns(3, std::vector<double>(1000));
    for (int i = 0; i < 1000; ++i)
    {
        keys[i] = i;
        for (int c = 0; c < 3; ++c)
            columns[c][i] = std::sin(i * 0.01 + c);
    }
    mg->setData(std::move(keys), std::move(columns));
    plot->xAxis->setRange(0, 1000);
    plot->yAxis->setRange(-1.5, 1.5);
    return mg;
}

// A pan that claims nothing: with a fill or error bars the recording holds a painter command,
// so the layer repaints on every view change until Task 7 records them too.
static void settleAndPan(QCustomPlot* plot)
{
    plot->replot(QCustomPlot::rpImmediateRefresh);
    plot->xAxis->moveRange(50);
}

static bool layerKeepsItsPixelsAfterAPan(QCustomPlot* plot)
{
    settleAndPan(plot);
    return plot->layer("main")->canSkipRepaintForTranslation();
}

void TestGraph::settingAFillRepaintsTheLayer()
{
    auto* mg = settledThreeColumnGraph(mPlot);
    QVERIFY(layerKeepsItsPixelsAfterAPan(mPlot));
    mg->setComponentFill({ .owner = 0, .target = 0.0 });
    QVERIFY(!mPlot->layer("main")->canSkipRepaintForTranslation());
}

void TestGraph::clearingAFillRepaintsTheLayer()
{
    auto* mg = settledThreeColumnGraph(mPlot);
    mg->setComponentFill({ .owner = 0, .target = 0.0 });
    settleAndPan(mPlot);
    mg->clearComponentFill(0);
    QVERIFY(!mPlot->layer("main")->canSkipRepaintForTranslation());
}

void TestGraph::changingAFillBrushRepaintsTheLayerInTheNewBrush()
{
    auto* mg = settledThreeColumnGraph(mPlot);
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::red) });
    settleAndPan(mPlot);
    mg->setComponentFillBrush(0, QBrush(Qt::blue));
    QCOMPARE(mg->componentFill(0)->brush.color(), QColor(Qt::blue));
    QVERIFY(!mPlot->layer("main")->canSkipRepaintForTranslation());
}

void TestGraph::settingErrorBarsRepaintsTheLayer()
{
    auto* mg = settledThreeColumnGraph(mPlot);
    QVERIFY(layerKeepsItsPixelsAfterAPan(mPlot));
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    QVERIFY(!mPlot->layer("main")->canSkipRepaintForTranslation());
}

void TestGraph::clearingErrorBarsRepaintsTheLayer()
{
    auto* mg = settledThreeColumnGraph(mPlot);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    settleAndPan(mPlot);
    mg->clearComponentErrorBars(0);
    QVERIFY(!mPlot->layer("main")->canSkipRepaintForTranslation());
}

void TestGraph::errorBarsOfDifferentColumnsCoexist()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1, 2}, std::vector<std::vector<double>>(6, {1, 2}));
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2 });
    mg->setComponentErrorBars({ .value = 3, .lower = 4, .upper = 5 });
    QVERIFY(mg->componentErrorBars(0).has_value());
    QVERIFY(mg->componentErrorBars(3).has_value());
    mg->clearComponentErrorBars(0);
    QVERIFY(!mg->componentErrorBars(0).has_value());
    QVERIFY(mg->componentErrorBars(3).has_value());
}

void TestGraph::replacingErrorBarsKeepsOnlyTheNewOnes()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 6 } });
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 20 } });
    QCOMPARE(mg->componentErrorBars(0)->capWidth.px, 20.0);
}

void TestGraph::clearedErrorBoundsComeBackToTheLegend()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 6 } });
    QCOMPARE(mg->legendComponents(), QVector<int>({0}));
    mg->clearComponentErrorBars(0);
    QCOMPARE(mg->legendComponents(), QVector<int>({0, 1, 2}));
}

void TestGraph::aBoundTheUserHidFromTheLegendStaysHidden()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentInLegend(1, false);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 6 } });
    mg->clearComponentErrorBars(0);
    QCOMPARE(mg->legendComponents(), QVector<int>({0, 2}));
}

void TestGraph::replacedErrorBoundsComeBackToTheLegend()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{1.0, 2.0},
                std::vector<std::vector<double>>{{1, 2}, {0, 1}, {2, 3}, {3, 4}});
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 6 } });
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 3, .capWidth = QCP::PixelLength { 6 } });
    QCOMPARE(mg->legendComponents(), QVector<int>({0, 2}));
}

void TestGraph::errorBoundsOfBarsDroppedByANarrowerSourceComeBackToTheLegend()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 6 } });
    mg->setData(std::vector<double>{1.0, 2.0}, std::vector<std::vector<double>>{{1, 2}, {0, 1}});
    QCOMPARE(mg->legendComponents(), QVector<int>({0, 1}));
}

void TestGraph::aFillWithoutItsComponentYetIsGray()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>{}, std::vector<std::vector<double>>(5));
    mg->setComponentFill({ .owner = 0, .target = 0.0 });
    const QColor fill = mg->effectiveFillBrush(*mg->componentFill(0)).color();
    QCOMPARE(fill.rgb(), QColor(Qt::gray).rgb());
    QCOMPARE(fill.alpha(), 64);
}

void TestGraph::aRebuiltGpuFillIsNotDrawnTwice()
{
    if (!showWithRhi(mPlot))
        QSKIP("no exposed window with a QRhi in this environment");
    auto* mg = threeColumnGraph(mPlot);
    for (int c = 0; c < 3; ++c)
        mg->setComponentLineStyle(c, QCPGraph::lsNone);
    const QBrush red(QColor(255, 0, 0, 64));
    const QCPHandle<QCPFillBetween> band = mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg), { .brush = red, .firstComponent = 1, .secondComponent = 2 });
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(-1, 5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QPoint inside(int(mPlot->xAxis->coordToPixel(2)), int(mPlot->yAxis->coordToPixel(1.5)));
    const QColor once = colourAt(mPlot->grabFramebuffer(), inside);
    band->setBrush(red); // same look, but the geometry is built again
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(colourAt(mPlot->grabFramebuffer(), inside), once);
}

using StagedSource = QCPSoADataSource<std::vector<double>, std::vector<double>>;

// Once the plot has drawn, a new source waits as a staged one until the plot commits it.
static void stageColumns(QCPGraph* mg, int columns)
{
    mg->setDataSource(std::make_shared<StagedSource>(
        std::vector<double>{1, 2, 3}, std::vector<std::vector<double>>(columns, {1, 2, 3})));
}

static QPoint pixelOf(QCustomPlot* plot, double key, double value)
{
    return {int(plot->xAxis->coordToPixel(key)), int(plot->yAxis->coordToPixel(value))};
}

// The displayed source keeps its columns while a staged one waits, but the components already
// follow the staged one.
static QCPGraph* graphWithAStagedSourceOfColumns(QCustomPlot* plot, int displayed, int staged)
{
    auto* mg = plot->add<QCPGraph>().get();
    mg->setDeferredDataSwap(true);
    std::vector<std::vector<double>> columns;
    for (int c = 0; c < displayed; ++c)
        columns.push_back({1.0 + c / 2.0, 2.0 + c / 2.0, 3.0 + c / 2.0}); // one line each, apart
    mg->setData(std::vector<double>{1, 2, 3}, std::move(columns));
    mg->setComponentPens({QPen(Qt::red, 3)});
    plot->xAxis->setRange(1, 3);
    plot->yAxis->setRange(-1, 5);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    stageColumns(mg, staged);
    return mg;
}

void TestGraph::stillPreparing(QCPGraph* mg) { mg->mPendingReady = false; }

void TestGraph::aFillOnAColumnOnlyTheStagedSourceHasIsNotDrawn()
{
    auto* mg = graphWithAStagedSourceOfColumns(mPlot, 3, 5);
    stillPreparing(mg);
    mg->setComponentFill({ .owner = 3, .target = 0.0, .brush = QBrush(Qt::red) });
    QVERIFY(!isRedish(renderOf(mPlot).pixelColor(pixelOf(mPlot, 2, 0.5))));
}

void TestGraph::errorBarsOnAColumnOnlyTheStagedSourceHasAreNotDrawn()
{
    auto* mg = graphWithAStagedSourceOfColumns(mPlot, 3, 5);
    stillPreparing(mg);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 3, .pen = QPen(Qt::red, 3), .capWidth = QCP::PixelLength { 6 } });
    QVERIFY(!isRedish(renderOf(mPlot).pixelColor(pixelOf(mPlot, 2, 1.5))));
}

void TestGraph::hiddenComponentHidesItsErrorBars()
{
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    mg->setComponentVisible(0, false);
    QVERIFY(!isRedish(renderOf(mPlot).pixelColor(pixelOf(mPlot, 2, 4))));
}

// Both sets of cached lines follow the displayed source's columns, but an export draw resizes
// the extrusion caches alone: a component beyond either must be skipped.
void TestGraph::aNarrowerThenWiderStagedSourceKeepsTheCachedExtrusionsInRange()
{
    auto* mg = graphWithAStagedSourceOfColumns(mPlot, 5, 3);
    stillPreparing(mg);
    renderOf(mPlot);
    stageColumns(mg, 5);
    stillPreparing(mg);
    mPlot->layer("main")->invalidatePaintBuffer();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(mg->componentCount(), 5);
    QVERIFY(isRedish(renderOf(mPlot).pixelColor(pixelOf(mPlot, 2, 2))));
}

void TestGraph::aWiderStagedSourceKeepsTheCachedLinesInRange()
{
    auto* mg = graphWithAStagedSourceOfColumns(mPlot, 5, 3);
    stillPreparing(mg);
    mg->linesChanged();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    stageColumns(mg, 5);
    stillPreparing(mg);
    renderOf(mPlot);
    mPlot->layer("main")->invalidatePaintBuffer();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(mg->componentCount(), 5);
    QVERIFY(isRedish(renderOf(mPlot).pixelColor(pixelOf(mPlot, 2, 2))));
}

void TestGraph::lineCacheWindowFollowsTheKeyScale_data()
{
    QTest::addColumn<bool>("logKeyAxis");
    QTest::addColumn<double>("viewLower");
    QTest::addColumn<double>("viewUpper");
    QTest::newRow("linear: a view's width on each side") << false << 5.0 << 15.0;
    QTest::newRow("log: a view's ratio on each side") << true << 10.0 << 100.0;
}

// The cached lines must reach the first and last rows the window holds, or a pan exposes a gap.
void TestGraph::lineCacheWindowFollowsTheKeyScale()
{
    QFETCH(bool, logKeyAxis);
    QFETCH(double, viewLower);
    QFETCH(double, viewUpper);
    std::vector<double> keys;
    for (int i = 0; i < 25; ++i)
        keys.push_back(logKeyAxis ? std::pow(10.0, i / 8.0) : double(i));
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double>(keys),
                std::vector<std::vector<double>> { std::vector<double>(keys.size(), 1.0) });
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->xAxis->setScale(logKeyAxis ? QCPScale::log() : QCPScale::linear());
    mPlot->xAxis->setRange(viewLower, viewUpper);
    mPlot->yAxis->setRange(0, 2);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->hasRenderedRange());
    const int recordings = mg->mCore.recordingCount();

    // A pan of a tenth of the view: still inside the window the recording covers.
    const double shift = (viewUpper - viewLower) / 10.0;
    mPlot->xAxis->setRange(viewLower + shift, viewUpper + shift);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    if (!logKeyAxis) // a log key axis makes the recording follow the transform again
        QCOMPARE(mg->mCore.recordingCount(), recordings);

    // The line reaches both edges of the panned view: the window holds the rows for that.
    const QImage image = renderOf(mPlot);
    const QRect axisRect = mPlot->axisRect()->rect();
    const int y = qRound(mPlot->yAxis->coordToPixel(1.0));
    QVERIFY2(inkAt(image, axisRect.left() + 2, y), "no line at the left edge of the panned view");
    QVERIFY2(inkAt(image, axisRect.right() - 2, y), "no line at the right edge of the panned view");
}

static QCPGraph* decadesOnTheSecondAxes(QCustomPlot* plot, bool newKeyAxis)
{
    auto* mg = plot->add<QCPGraph>().get();
    const std::vector<double> decades{1, 10, 100};
    mg->setData(std::vector<double>(decades), std::vector<std::vector<double>>{decades});
    if (newKeyAxis)
        mg->setKeyAxis(QCPHandle<QCPAxis>(plot->xAxis2));
    else
        mg->setValueAxis(QCPHandle<QCPAxis>(plot->yAxis2));
    for (QCPAxis* axis : {plot->xAxis, plot->yAxis, plot->xAxis2, plot->yAxis2})
        axis->setRange(1, 100);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    return mg;
}

// No replot between the toggle and the first look: only the axis signal can drop the cache.
void TestGraph::lineCacheFollowsTheScaleOfANewKeyAxis()
{
    auto* mg = decadesOnTheSecondAxes(mPlot, true);
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mPlot->xAxis2->setScale(QCPScale::log());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QPoint vertex(qRound(mPlot->xAxis2->coordToPixel(10)),
                        qRound(mPlot->yAxis->coordToPixel(10)));
    QVERIFY2(inkNear(renderOf(mPlot), vertex),
             "the line does not pass through key 10 on the new key axis");
}

void TestGraph::lineCacheFollowsTheScaleOfANewValueAxis()
{
    auto* mg = decadesOnTheSecondAxes(mPlot, false);
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mPlot->yAxis2->setScale(QCPScale::log());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QPoint vertex(qRound(mPlot->xAxis->coordToPixel(10)),
                        qRound(mPlot->yAxis2->coordToPixel(10)));
    QVERIFY2(inkNear(renderOf(mPlot), vertex),
             "the line does not pass through value 10 on the new value axis");
}

// The log axis is ready before the swap and the range stays 1..100: no signal fires at the swap.
static QCPGraph* decadesThenMovedToALogAxis(QCustomPlot* plot, bool keyAxis)
{
    for (QCPAxis* axis : {plot->xAxis, plot->yAxis, plot->xAxis2, plot->yAxis2})
        axis->setRange(1, 100);
    (keyAxis ? plot->xAxis2 : plot->yAxis2)->setScale(QCPScale::log());
    auto* mg = plot->add<QCPGraph>().get();
    const std::vector<double> decades{1, 10, 100};
    mg->setData(std::vector<double>(decades), std::vector<std::vector<double>>{decades});
    plot->replot(QCustomPlot::rpImmediateRefresh);
    if (keyAxis)
        mg->setKeyAxis(QCPHandle<QCPAxis>(plot->xAxis2));
    else
        mg->setValueAxis(QCPHandle<QCPAxis>(plot->yAxis2));
    plot->replot(QCustomPlot::rpImmediateRefresh);
    return mg;
}

void TestGraph::lineCacheIsRebuiltWhenMovedToALogKeyAxis()
{
    auto* mg = decadesThenMovedToALogAxis(mPlot, true);
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QPoint vertex(qRound(mPlot->xAxis2->coordToPixel(10)),
                        qRound(mPlot->yAxis->coordToPixel(10)));
    QVERIFY2(inkNear(renderOf(mPlot), vertex),
             "the line still sits where the linear key axis put it");
}

void TestGraph::lineCacheIsRebuiltWhenMovedToALogValueAxis()
{
    auto* mg = decadesThenMovedToALogAxis(mPlot, false);
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QPoint vertex(qRound(mPlot->xAxis->coordToPixel(10)),
                        qRound(mPlot->yAxis2->coordToPixel(10)));
    QVERIFY2(inkNear(renderOf(mPlot), vertex),
             "the line still sits where the linear value axis put it");
}

// A scale change on the axis the graph left must not drop the lines drawn on its new axis.
void TestGraph::theKeyAxisItLeftIsNoLongerListenedTo()
{
    auto* mg = decadesThenMovedToALogAxis(mPlot, true);
    const int recordings = mg->mCore.recordingCount();
    mPlot->xAxis->setScale(QCPScale::log());
    QVERIFY(mg->hasRenderedRange());
    QCOMPARE(mg->mCore.recordingCount(), recordings);
}

// Binned when the rows outnumber 4 per pixel of the key axis.
void TestGraph::denseFillRowsAreBinnedAboveFourPerPixel()
{
    auto* mg = threeColumnGraph(mPlot);
    renderOf(mPlot); // lays the axis rect out
    const std::size_t width = mPlot->axisRect()->rect().width();
    const auto rowsAtOnePixel = [](std::size_t n) {
        return std::vector<qcp::fill::StripPoint>(n, {0.0, 0.0, 10.0});
    };
    QCOMPARE(qcp::fill::binnedWhenDense(*mg->keyAxis(), rowsAtOnePixel(4 * width)).size(),
             4 * width);
    QCOMPARE(qcp::fill::binnedWhenDense(*mg->keyAxis(), rowsAtOnePixel(4 * width + 1)).size(),
             std::size_t(1));
}

void TestGraph::errorBoundOfZeroOnALogAxisStopsAtTheEdge()
{
    auto* mg = errorBarGraph(mPlot, 3, 1.0);
    mg->setData(std::vector<double>{0, 1, 2}, std::vector<std::vector<double>>{{1, 1, 1}, {0, 0, 0}, {2, 2, 2}});
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(0.1, 10);
    renderOf(mPlot); // lays the axis rect out
    const auto bars = mg->errorBarRows(*mg->componentErrorBars(0), *mg->dataSource().get(), 0, 3);
    QCOMPARE(bars[1].lower, 0.1);
}

void TestGraph::errorBoundsInsideALogAxisAreNotClamped()
{
    auto* mg = errorBarGraph(mPlot, 3, 1.0);
    mg->setData(std::vector<double>{0, 1, 2},
                std::vector<std::vector<double>>{{0.5, 0.5, 0.5}, {0.25, 0.25, 0.25}, {2, 2, 2}});
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(0.1, 10);
    renderOf(mPlot);
    const auto bars = mg->errorBarRows(*mg->componentErrorBars(0), *mg->dataSource().get(), 0, 3);
    QCOMPARE(bars[1].value, 0.5);
    QCOMPARE(bars[1].lower, 0.25);
    QCOMPARE(bars[1].upper, 2.0);
}

static std::vector<qcp::errorbars::Bar> barsAt(std::initializer_list<double> keys)
{
    std::vector<qcp::errorbars::Bar> bars;
    for (const double key : keys)
        bars.push_back({key, 5, 3, 7});
    return bars;
}

void TestGraph::barsCrowdedAtAnEdgeOfTheViewForceABand()
{
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    renderOf(mPlot); // lays the axis rect out
    const QRect rect = mPlot->axisRect()->rect();
    const auto atPixel = [this](double pixel) { return mPlot->xAxis->pixelToCoord(pixel); };
    QVERIFY(
        !mg->errorBarsFitInView(barsAt({ atPixel(rect.left()), atPixel(rect.left() + 1.0) }), 10));
    QVERIFY(!mg->errorBarsFitInView(barsAt({ atPixel(rect.right() - 1.0), atPixel(rect.right()) }),
                                    10));
}

void TestGraph::barsOutsideTheViewDoNotForceABand()
{
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    renderOf(mPlot);
    const QRect rect = mPlot->axisRect()->rect();
    const auto atPixel = [this](double pixel) { return mPlot->xAxis->pixelToCoord(pixel); };
    QVERIFY(mg->errorBarsFitInView(
        barsAt({ atPixel(rect.left() - 2.0), atPixel(rect.left() - 1.0) }), 10));
    QVERIFY(mg->errorBarsFitInView(
        barsAt({ atPixel(rect.right() + 1.0), atPixel(rect.right() + 2.0) }), 10));
}

void TestGraph::aOneSidedErrorBandKeepsItsValueEdge()
{
    auto* mg = errorBarGraph(mPlot, 3, 1.0);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    mg->setData(std::vector<double>{0, 1, 2},
                std::vector<std::vector<double>>{{5, 5, 5}, {nan, nan, nan}, {7, 7, 7}});
    mPlot->yAxis->setRange(0, 10);
    renderOf(mPlot);
    const auto rows = mg->errorBandRows(*mg->componentErrorBars(0), *mg->dataSource().get(), 0, 3);
    QCOMPARE(rows[1].a, 5.0);
    QCOMPARE(rows[1].b, 7.0);
}

// Resampled rows are not the data's rows: they can only make a band, however far apart.
void TestGraph::errorBarsOnResampledDataAreABand()
{
    const int n = 40'000; // 3 columns: above kResampleThreshold, the async L1 pipeline runs
    std::vector<double> x(n), y(n, 5), lo(n, 3), hi(n, 7);
    for (int i = 0; i < n; ++i)
        x[i] = i * 0.0005;
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::move(x), std::vector<std::vector<double>>{std::move(y), std::move(lo), std::move(hi)});
    for (int c = 0; c < 3; ++c)
        mg->setComponentLineStyle(c, QCPGraph::lsNone);
    mg->setComponentPens({ QPen(Qt::red, 2), QPen(Qt::red, 2), QPen(Qt::red, 2) });
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 0.0 } }); // no cap: any spacing would fit as bars
    mPlot->xAxis->setRange(0, 20);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 5000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL2Result);

    // A translucent band, not caps: the bar pen tinted inside the span, and nothing below it.
    const QImage img = renderOf(mPlot);
    const auto tinted = [](const QColor& c)
    { return c.red() > 200 && c.red() - c.green() > 15 && c.red() - c.blue() > 15; };
    bool band = false;
    for (const double key : { 9.0, 9.25, 9.5, 9.75 })
        for (const double value : { 4.5, 5.0, 5.5 })
            band = band || tinted(img.pixelColor(pixelOf(mPlot, key, value)));
    QVERIFY2(band, "no translucent band inside the error span");
    for (const double key : { 9.0, 9.5 })
        QVERIFY2(!tinted(img.pixelColor(pixelOf(mPlot, key, 1.0))), "the band is below its span");
}

void TestGraph::denseErrorBandIsTranslucent()
{
    errorBarGraph(mPlot, 2000, 0.01);
    mPlot->xAxis->setRange(0, 20);
    mPlot->yAxis->setRange(0, 10);
    const QImage img = renderOf(mPlot);
    const QColor between = img.pixelColor(pixelOf(mPlot, 9.5, 5)); // off the grid lines
    QCOMPARE(between.green(), 191); // red at 64/255 over white
}

void TestGraph::legendIconHasOneSegmentPerComponent()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentPens({QPen(Qt::red, 3), QPen(Qt::green, 3), QPen(Qt::blue, 3)});
    QImage img(60, 20, QImage::Format_ARGB32);
    img.fill(Qt::white);
    QCPPainter p(&img);
    mg->drawLegendIcon(&p, QRectF(0, 0, 60, 20));
    p.end();
    QCOMPARE(img.pixelColor(10, 10).rgb(), QColor(Qt::red).rgb());
    QCOMPARE(img.pixelColor(30, 10).rgb(), QColor(Qt::green).rgb());
    QCOMPARE(img.pixelColor(50, 10).rgb(), QColor(Qt::blue).rgb());
}

static QImage legendIconOfErrorBars(QCustomPlot* plot, const QPen& barPen)
{
    auto* mg = threeColumnGraph(plot);
    mg->setComponentPens({QPen(Qt::blue), QPen(Qt::blue), QPen(Qt::blue)});
    mg->setComponentLineStyle(0, QCPGraph::lsNone);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .pen = barPen, .capWidth = QCP::PixelLength { 6 } });
    QImage img(40, 20, QImage::Format_ARGB32);
    img.fill(Qt::white);
    QCPPainter p(&img);
    mg->drawComponentLegendIcon(&p, 0, QLineF(0, 10, 40, 10));
    p.end();
    return img;
}

void TestGraph::legendIconOfErrorBarsUsesTheBarsPen()
{
    const QImage img = legendIconOfErrorBars(mPlot, QPen(Qt::red, 2));
    QVERIFY(isRedish(img.pixelColor(20, 10)));
}

void TestGraph::legendIconOfErrorBarsHasACapAtEachEnd()
{
    const QImage img = legendIconOfErrorBars(mPlot, QPen(Qt::red, 2));
    for (const int x : {18, 22}) // either side of the stem
    {
        QVERIFY(isRedish(img.pixelColor(x, 5)));
        QVERIFY(isRedish(img.pixelColor(x, 15)));
    }
}

void TestGraph::anAlmostTransparentFillStillPaints()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentLineStyle(1, QCPGraph::lsNone);
    mg->setComponentLineStyle(2, QCPGraph::lsNone);
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
                                   { .brush = QBrush(QColor(255, 0, 0, 1)), .firstComponent = 1,
                                     .secondComponent = 2 }));
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(-1, 5);
    renderOf(mPlot); // lays the axis rect out
    const QImage img = renderOf(mPlot);
    QVERIFY(img.pixelColor(pixelOf(mPlot, 2, 1.5)).green() < 255);
}

namespace {

// A setter every drawing path must honour: the layer it dirties and the pixels it changes.
struct SetterCase
{
    QString name;
    std::function<void(QCPGraph*)> prepare;
    std::function<void(QCPGraph*)> change;
};

const std::vector<SetterCase>& setterCases()
{
    // Distinct keys and values, and a visible zero baseline, so every style change shows.
    const auto markersOn = [](QCPGraph* mg) {
        mg->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 7 }));
    };
    static const std::vector<SetterCase> cases = {
        { QStringLiteral("setPen"), {}, [](QCPGraph* mg) { mg->setPen(QPen(Qt::darkGreen, 4)); } },
        { QStringLiteral("setBrush"), {},
          [](QCPGraph* mg) { mg->setBrush(QBrush(QColor(0, 160, 255, 120))); } },
        { QStringLiteral("setLineStyle"), {},
          [](QCPGraph* mg) { mg->setLineStyle(QCPGraph::lsStepLeft); } },
        { QStringLiteral("setScatterStyle"), {},
          [](QCPGraph* mg) { mg->setComponentScatterStyle(0, QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 9 })); } },
        { QStringLiteral("setScatterSkip"), markersOn,
          [](QCPGraph* mg) { mg->setScatterSkip(1); } },
        { QStringLiteral("setColorValues"), {},
          [](QCPGraph* mg) {
              std::vector<double> values(static_cast<size_t>(mg->dataSource()->size()));
              for (size_t i = 0; i < values.size(); ++i)
                  values[i] = static_cast<double>(i);
              mg->setColorValues(std::move(values));
          } },
        { QStringLiteral("setColorScale"),
          [](QCPGraph* mg) {
              std::vector<double> values(static_cast<size_t>(mg->dataSource()->size()));
              for (size_t i = 0; i < values.size(); ++i)
                  values[i] = static_cast<double>(i);
              mg->setColorValues(std::move(values));
          },
          [](QCPGraph* mg) {
              auto* scale = new QCPColorScale(mg->parentPlot());
              scale->setGradient(QCPColorGradient(QCPColorGradient::gpHot));
              mg->setColorScale(QCPHandle<QCPColorScale>(scale));
          } },
    };
    return cases;
}

//! Two components with distinct keys and a visible zero baseline.
void setTwoLines(QCPGraph* mg)
{
    mg->setData(std::vector<double> { 0, 1, 2, 3, 4 },
                std::vector<std::vector<double>> { { 1, 2, 1.5, 2.5, 1 }, { 0.5, 1, 2, 1, 2 } });
}

void frameGraph(QCustomPlot* plot)
{
    plot->xAxis->setRange(0, 4);
    plot->yAxis->setRange(0, 3);
}

//! The same two lines with no style set on their graph: what a styled frame is compared to.
QImage plainTwoLines()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    setTwoLines(plot.add<QCPGraph>().get());
    frameGraph(&plot);
    return renderOf(&plot);
}

} // namespace

void TestGraph::noSetterIsIgnored_data()
{
    QTest::addColumn<QString>("setter");
    for (const SetterCase& c : setterCases())
        QTest::newRow(qPrintable(c.name)) << c.name;
}

void TestGraph::noSetterIsIgnored()
{
    QFETCH(QString, setter);
    const auto& cases = setterCases();
    const auto it = std::find_if(cases.begin(), cases.end(),
                                 [&](const SetterCase& c) { return c.name == setter; });
    QVERIFY(it != cases.end());

    // hasInvalidatedPaintBuffers() is what a setter must turn on: protected in QCustomPlot.
    class DirtyAwarePlot : public QCustomPlot
    {
    public:
        using QCustomPlot::hasInvalidatedPaintBuffers;
    };

    DirtyAwarePlot plot;
    plot.resize(400, 300);
    auto* mg = plot.add<QCPGraph>().get();
    mg->setData(std::vector<double> { 0, 1, 2, 3, 4 },
                std::vector<std::vector<double>> { { 1, 2, 1.5, 2.5, 1 }, { 0.5, 1, 2, 1, 2 } });
    plot.xAxis->setRange(0, 4);
    plot.yAxis->setRange(0, 3);
    if (it->prepare)
        it->prepare(mg);
    plot.replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY2(!plot.hasInvalidatedPaintBuffers(), "the frame was not clean before the change");
    const QImage before = renderOf(&plot);

    it->change(mg);

    QVERIFY2(plot.hasInvalidatedPaintBuffers(),
             qPrintable(setter + QStringLiteral(" marked nothing dirty")));
    plot.replot(QCustomPlot::rpImmediateRefresh);
    const QImage after = renderOf(&plot);
    QVERIFY2(before != after, qPrintable(setter + QStringLiteral(" changed nothing it draws")));
}

// setComponentColors() rewrites the pens behind setPen()'s back, so handing setPen() the pen it
// already remembers must still reach every component: mPen alone does not say what is drawn.
void TestGraph::setPenAfterComponentColoursRepensEveryComponent()
{
    auto* mg = redAndBlueHorizontalLines(mPlot);
    const QPen pen(Qt::darkGreen, 4);
    mg->setPen(pen);
    mg->setComponentColors({ Qt::magenta, Qt::magenta });
    const QImage recoloured = renderOf(mPlot);

    mg->setPen(pen);

    for (int i = 0; i < mg->componentCount(); ++i)
    {
        QCOMPARE(mg->component(i).pen.color(), pen.color());
        QCOMPARE(mg->component(i).pen.width(), pen.width());
    }
    QVERIFY2(recoloured != renderOf(mPlot), "the frame kept the component colours");
}

// setComponentFill() replaces what setBrush() installed, so handing setBrush() the brush it
// already remembers must still refill every component.
void TestGraph::setBrushAfterAComponentFillRefillsEveryComponent()
{
    auto* mg = redAndBlueHorizontalLines(mPlot);
    const QBrush brush(QColor(0, 160, 255, 120));
    mg->setBrush(brush);
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(QColor(255, 0, 255, 120)) });
    const QImage overridden = renderOf(mPlot);

    mg->setBrush(brush);

    for (int i = 0; i < mg->componentCount(); ++i)
    {
        const std::optional<QCPGraph::Fill> fill = mg->componentFill(i);
        QVERIFY(fill.has_value());
        QCOMPARE(fill->brush, brush);
    }
    QVERIFY2(overridden != renderOf(mPlot), "the frame kept the component fill");
}

// 2.x code wrote graph->setPen(red) before graph->setData(): the components the data creates
// must take that pen, not the default palette.
void TestGraph::setPenBeforeDataColoursTheNewComponents()
{
    const QPen pen(Qt::darkGreen, 4);
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setPen(pen);
    setTwoLines(mg);

    QCOMPARE(mg->componentCount(), 2);
    for (int i = 0; i < mg->componentCount(); ++i)
    {
        QCOMPARE(mg->component(i).pen.color(), pen.color());
        QCOMPARE(mg->component(i).pen.width(), pen.width());
    }
    frameGraph(mPlot);
    QVERIFY2(renderOf(mPlot) != plainTwoLines(), "the new components kept the default palette");
}

// The same ordering for the fill: setBrush() before the data reaches the components it creates.
void TestGraph::setBrushBeforeDataFillsTheNewComponents()
{
    const QBrush brush(QColor(0, 160, 255, 120));
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setBrush(brush);
    setTwoLines(mg);

    QCOMPARE(mg->componentCount(), 2);
    for (int i = 0; i < mg->componentCount(); ++i)
    {
        const std::optional<QCPGraph::Fill> fill = mg->componentFill(i);
        QVERIFY(fill.has_value());
        QCOMPARE(fill->brush, brush);
    }
    frameGraph(mPlot);
    QVERIFY2(renderOf(mPlot) != plainTwoLines(), "the new components were not filled");
}

// And for the marker style, which lives on each component too.
void TestGraph::setScatterStyleBeforeDataReachesTheNewComponents()
{
    const QCPScatterStyle markers(QCPScatterStyle::ssDisc,QCP::PixelLength { 9 });
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setScatterStyle(markers);
    setTwoLines(mg);

    QCOMPARE(mg->componentCount(), 2);
    for (int i = 0; i < mg->componentCount(); ++i)
    {
        QCOMPARE(mg->component(i).scatterStyle.shape(), markers.shape());
        QCOMPARE(mg->component(i).scatterStyle.size().px, markers.size().px);
    }
    frameGraph(mPlot);
    QVERIFY2(renderOf(mPlot) != plainTwoLines(), "the new components were left without markers");
}

// The recording covers a window around the view: a pan inside it must not ask the object to
// record again, or a 1M-point graph rebuilds its lines on every mouse move.
void TestGraph::panningABigGraphDoesNotRecord()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    const int n = 1'000'000;
    std::vector<double> keys(n);
    std::vector<double> values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(i * 1e-4);
    }
    mg->setData(std::move(keys), std::vector<std::vector<double>> { std::move(values) });
    mPlot->xAxis->setRange(0, n / 10.0);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const int recordings = mg->mCore.recordingCount();
    QVERIFY(recordings > 0);

    // Ten pans of a tenth of the view: one view width in all, inside the window's margin.
    const double width = mPlot->xAxis->range().size();
    for (int i = 0; i < 10; ++i)
    {
        const double lower = mPlot->xAxis->range().lower - width / 10.0;
        mPlot->xAxis->setRange(lower, lower + width);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
    }
    QCOMPARE(mg->mCore.recordingCount(), recordings);
}

void TestGraph::aPanMovesTheLinesItHas_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::addColumn<QCPRange>("before");
    QTest::addColumn<QCPRange>("after");
    QTest::newRow("linear") << QCPScale() << QCPRange(100'000, 200'000) << QCPRange(150'000, 250'000);
    QTest::newRow("log") << QCPScale::log() << QCPRange(1e4, 1e5) << QCPRange(3e4, 3e5);
}

void TestGraph::aPanMovesTheLinesItHas()
{
    QFETCH(QCPScale, scale);
    QFETCH(QCPRange, before);
    QFETCH(QCPRange, after);
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* graph = denseGraphDrawn(mPlot);
    graph->setComponentPens({ QPen(Qt::red, 2) });
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, Qt::blue, Qt::blue, QCP::PixelLength { 4 }));
    graph->setScatterSkip(9999);
    mPlot->xAxis->setScale(scale);
    mPlot->xAxis->setRange(after); // a zoom prepares the view only, the pan after it the lines beside
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mPlot->xAxis->setRange(before);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(settles(graph));
    const int recordings = graph->mCore.recordingCount();
    const quint64 built = QCPLineExtruder::extruderCallCount();

    mPlot->xAxis->setRange(after);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(graph->mCore.recordingCount(), recordings);
    QCOMPARE(QCPLineExtruder::extruderCallCount(), built);
    const QImage frame = mPlot->grabFramebuffer();
    const QRect rect = mPlot->axisRect()->rect();
    const auto inPixelsOf = [&](const QRect& r)
    { return QRectF(r.topLeft() * frame.devicePixelRatio(), r.size() * frame.devicePixelRatio()).toRect(); };
    const QRect cameIntoView = inPixelsOf(rect.adjusted(rect.width() * 9 / 10, 0, -2, 0));
    QVERIFY2(draws(frame, cameIntoView, isRed), "the lines end before the edge");
    QVERIFY2(draws(frame, cameIntoView, isBlue), "the markers end before the edge");
}

// About ten seconds in epoch seconds, with ends computed on their own: each is rounded in its own way.
void TestGraph::aPanOfAFewSecondsIsNoZoom()
{
    const double start = 1.7e9;
    std::vector<double> keys(2000), values(2000, 1.0);
    for (std::size_t i = 0; i < keys.size(); ++i)
        keys[i] = start + 0.02 * double(i);
    auto* graph = mPlot->addGraph().get();
    graph->setData(keys, values);
    mPlot->xAxis->setRange(start + 10, start + 20.1);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const int recordings = graph->mCore.recordingCount();

    for (int step = 1; step <= 50; ++step)
    {
        mPlot->xAxis->setRange(start + (10 + 0.0373 * step), start + (20.1 + 0.0373 * step));
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
    }

    QCOMPARE(graph->mCore.recordingCount(), recordings);
}

// Each frame of a zoom is made for itself. The first pan after it makes the lines beside the view.
void TestGraph::aZoomPreparesOnlyTheView()
{
    auto* graph = denseGraphDrawn(mPlot);
    const auto recordedKeys = [&] { return graph->mCore.recordedList().keyWindow->keys; };
    const auto binnedKeys = [&]
    { return QCPRange(graph->mL2Result->keyAt(0), graph->mL2Result->keyAt(graph->mL2Result->size() - 1)); };

    mPlot->xAxis->setRange(200'000, 250'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(recordedKeys(), QCPRange(193'750, 256'250));
    QVERIFY2(binnedKeys().size() < 63'500, "the zoom binned rows it does not show");

    mPlot->xAxis->setRange(210'000, 260'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(recordedKeys(), QCPRange(160'000, 310'000));
    QVERIFY2(binnedKeys().size() > 149'000, "the pan has no lines beside the view");

    mPlot->xAxis->setRange(200'000, 225'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(recordedKeys(), QCPRange(196'875, 228'125));
    QVERIFY(settles(graph));
    QCOMPARE(recordedKeys(), QCPRange(196'875, 228'125));
}

// Nothing records them again after the zoom, so a long bar from beside the view would stay away.
void TestGraph::aZoomKeepsTheErrorBarsBesideTheView()
{
    auto points = mPlot->add<QCPGraph>();
    points->setData(QVector<double> { 2, 3, 3.5, 7 }, QVector<double> { 1, 1, 1, 1 });
    auto* bars = mPlot->add<QCPErrorBars>().get();
    bars->setDataPlottable(points);
    bars->setErrorType(QCPErrorBars::etKeyError);
    bars->setData(QVector<double> { 5, 0, 0, 0 });
    mPlot->yAxis->setRange(0, 2);
    mPlot->xAxis->setRange(0, 10);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    mPlot->xAxis->setRange(4, 6);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY(bars->selectTest(QPointF(mPlot->xAxis->coordToPixel(5), mPlot->yAxis->coordToPixel(1)), false) >= 0);
}

// A pan past the window leaves rows the recording was not made over: it must be remade, and the
// new view must be covered, not left partly empty.
void TestGraph::panPastTheWindowRecordsFreshLines()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    const int n = 1'000'000;
    std::vector<double> keys(n);
    std::vector<double> values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(i * 1e-4);
    }
    mg->setData(std::move(keys), std::vector<std::vector<double>> { std::move(values) });
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->xAxis->setRange(0, n / 10.0);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const int recordings = mg->mCore.recordingCount();
    QVERIFY(recordings > 0);

    // Three view widths away: outside the window the recording covers.
    const double lower = n / 2.0;
    mPlot->xAxis->setRange(lower, lower + n / 10.0);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY2_WITH_TIMEOUT(mg->mCore.recordingCount() > recordings,
                              "the panned view was never drawn fresh", 5000);
    QVERIFY2(draws(renderOf(mPlot), mPlot->axisRect()->rect(), isRed),
             "the panned view has no lines");
}

// The lines a pan leaves behind are the ones of the viewport it was made for: once the pan
// settles, they must be the lines of the view the next frame shows.
void TestGraph::theSettleAfterAPanRecordsAgain()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    auto* mg = denseGraphDrawn(mPlot);
    const int recordings = mg->mCore.recordingCount();
    const double width = mPlot->xAxis->range().size();
    const double lower = mPlot->xAxis->range().lower - width / 4.0;
    mPlot->xAxis->setRange(lower, lower + width);
    mPlot->replot(QCustomPlot::rpImmediateRefresh); // the pan frame itself is a translation
    QCOMPARE(mg->mCore.recordingCount(), recordings);
    QTRY_COMPARE_WITH_TIMEOUT(mg->mCore.recordingCount(), recordings + 1, 2000);
}

// A log key axis draws the line where the data is: the recording holds data coordinates, so
// whatever a linear-axis frame would have put elsewhere must not leak through.
void TestGraph::logKeyAxisLinesMatchTheData()
{
    const int n = 1000;
    std::vector<double> keys(n);
    std::vector<double> values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[i] = std::pow(10.0, i * 0.01);
        values[i] = i * 0.01;
    }
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::move(keys), std::vector<std::vector<double>> { std::move(values) });
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1.0, std::pow(10.0, 9.99));
    mPlot->yAxis->setRange(0.0, 9.99);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage image = renderOf(mPlot);
    for (int i = 100; i < 1000; i += 150)
    {
        const QPoint expected(qRound(mPlot->xAxis->coordToPixel(std::pow(10.0, i * 0.01))),
                              qRound(mPlot->yAxis->coordToPixel(i * 0.01)));
        QVERIFY2(inkNear(image, expected, 1),
                 qPrintable(QString("no line at key %1").arg(std::pow(10.0, i * 0.01))));
    }
}

// An export does not wait for the event loop: it must resample itself and show the lines it was
// asked for, not an empty frame.
void TestGraph::exportBeforeTheFirstResampleHasTheLines()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    const int n = 1'000'000;
    std::vector<double> keys(n);
    std::vector<double> values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(i * 1e-4);
    }
    mg->setData(std::move(keys), std::vector<std::vector<double>> { std::move(values) });
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);

    // No replot first: the export is the first frame.
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    QVERIFY2(draws(image, mPlot->axisRect()->rect(), isRed),
             "the export right after setData has no lines");
}

// One command per component: the colours ride on the line, they are not a command each.
void TestGraph::colouredLineIsOneCommandPerComponent()
{
    const int n = 1000;
    std::vector<double> keys(n);
    std::vector<std::vector<double>> columns(3, std::vector<double>(n));
    for (int i = 0; i < n; ++i)
    {
        keys[i] = i;
        for (int c = 0; c < 3; ++c)
            columns[c][i] = std::sin(i * 0.01 + c);
    }
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::move(keys), std::move(columns));
    mg->setDataRange(QCPRange(-1.0, 1.0));
    mg->setColorValues(std::vector<double>(n, 0.0));
    QVERIFY(mg->hasColorValues());
    mPlot->xAxis->setRange(0, n);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(mg->componentCount(), 3);
    QCOMPARE(mg->mCore.recordedCommandCount(), 3);
}

// The waterfall shifts each row through its own source: the drawn lines must sit at the offsets.
void TestGraph::waterfallDrawsItsOffsets()
{
    auto* wf = mPlot->add<QCPWaterfallGraph>().get();
    const int n = 64;
    std::vector<double> keys(n);
    for (int i = 0; i < n; ++i)
        keys[i] = i;
    std::vector<std::vector<double>> columns(3, std::vector<double>(n, 0.0));
    wf->setData(std::move(keys), std::move(columns));
    wf->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom);
    wf->setOffsets({ 0.0, 1.0, 2.0 });
    wf->setComponentPens({ QPen(Qt::red, 2), QPen(Qt::red, 2), QPen(Qt::red, 2) });
    mPlot->xAxis->setRange(0, n - 1);
    mPlot->yAxis->setRange(-0.5, 2.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage image = renderOf(mPlot);
    const int x = mPlot->axisRect()->rect().center().x();
    for (int row = 0; row < 3; ++row)
    {
        const int y = qRound(mPlot->yAxis->coordToPixel(row));
        QVERIFY2(inkAt(image, x, y),
                 qPrintable(QString("row %1 is not drawn at its offset").arg(row)));
    }
}

void TestGraph::logKeyAxisBigGraphIsThinned()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    const int n = 1000000;
    std::vector<double> keys(n);
    std::vector<double> values(n);
    for (int i = 0; i < n; ++i)
    {
        keys[i] = std::pow(10.0, i * 1e-5);
        values[i] = std::sin(i * 1e-4);
    }
    mg->setData(std::move(keys), std::vector<std::vector<double>> { std::move(values) });
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1.0, 1e10);
    mPlot->yAxis->setRange(-1.5, 1.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const int points = mg->mCore.recordedPolylinePointCount();
    const int budget = 4 * mPlot->axisRect()->width();
    QVERIFY2(points > 0, "nothing was recorded");
    QVERIFY2(points <= budget,
             qPrintable(QString("%1 points recorded for a %2 pixel wide axis").arg(points).arg(budget)));
}

// A fill is one fillBetween command over the whole window, in data space: the replays turn it into
// a ribbon (GPU) or a polygon (QPainter), not one strip per frame.
void TestGraph::fillIsOneRibbonCommand()
{
    auto* mg = threeColumnGraph(mPlot);
    const QCPHandle<QCPFillBetween> band = mPlot->axisRect()->fillBetween(
        QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
        { .brush = QColor(255, 0, 0, 64), .firstComponent = 1, .secondComponent = 2 });
    QVERIFY(band);
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(-1, 5);
    renderOf(mPlot);

    const qcp::FillBetweenCmd* fill = nullptr;
    int fills = 0;
    int painterCommands = 0;
    for (int i = 0; i < band->mCore.recordedCommandCount(); ++i)
    {
        const qcp::QCPDrawCommand& command = band->mCore.recordedList().commands[i];
        if (const auto* candidate = std::get_if<qcp::FillBetweenCmd>(&command))
        {
            fill = candidate;
            ++fills;
        }
        painterCommands += std::get_if<qcp::PainterCmd>(&command) != nullptr;
    }
    QCOMPARE(fills, 1);
    QCOMPARE(painterCommands, 0);
    QVERIFY(fill);
    QCOMPARE(fill->upper->size(), std::size_t(3));
    QCOMPARE(fill->lower->size(), std::size_t(3));
    QCOMPARE(fill->brush.color().alpha(), 64);
    QVERIFY(qcp::commandKind(band->mCore.recordedList().commands[0]).gpu);
}

// A fill between two components is still one ribbon: both edges are series of the same length.
void TestGraph::fillBetweenComponentsIsOneRibbon()
{
    auto* mg = threeColumnGraph(mPlot);
    const QCPHandle<QCPFillBetween> band = mPlot->axisRect()->fillBetween(
        QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
        { .brush = QBrush(Qt::red), .firstComponent = 1, .secondComponent = 2 });
    QVERIFY(band);
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(-1, 5);
    renderOf(mPlot);

    const qcp::FillBetweenCmd* fill = nullptr;
    for (const qcp::QCPDrawCommand& command : band->mCore.recordedList().commands)
        if (const auto* candidate = std::get_if<qcp::FillBetweenCmd>(&command))
            fill = candidate;
    QVERIFY(fill);
    QCOMPARE(fill->upper->size(), fill->lower->size());
    QCOMPARE((*fill->upper)[0], QPointF(1, 0));
    QCOMPARE((*fill->lower)[0], QPointF(1, 2));
    QCOMPARE((*fill->upper)[1], QPointF(2, 1));
    QCOMPARE((*fill->lower)[1], QPointF(2, 3));
}

namespace {
//! A pair of one-column graphs on the default axes: the owner and the graph it fills to.
struct FillPair
{
    QCPGraph* owner = nullptr;
    QCPGraph* partner = nullptr;
};

FillPair twoGraphs(QCustomPlot* plot, const std::vector<double>& keys,
                   const std::vector<double>& ownerValues,
                   const std::vector<double>& partnerValues)
{
    auto* owner = plot->add<QCPGraph>().get();
    auto* partner = plot->add<QCPGraph>().get();
    owner->setData(keys, std::vector<std::vector<double>>{ownerValues});
    partner->setData(keys, std::vector<std::vector<double>>{partnerValues});
    owner->setComponentPens({QPen(Qt::NoPen)});
    partner->setComponentPens({QPen(Qt::NoPen)});
    return {owner, partner};
}
} // namespace

void TestGraph::aFillToAnotherGraphFillsTheBand()
{
    FillPair pair = twoGraphs(mPlot, {0, 1, 2}, {1, 2, 1}, {3, 4, 3});
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                            QCPHandle<QCPGraph>(pair.partner),
                                            { .brush = QBrush(Qt::blue) }));
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(0, 5);

    const QImage image = renderOf(mPlot);
    QVERIFY2(isBlue(image.pixelColor(pixelOf(mPlot, 1, 3))), "the band is not drawn");
    QVERIFY2(!isBlue(image.pixelColor(pixelOf(mPlot, 1, 0.5))), "the band leaks below the owner");
    QVERIFY2(!isBlue(image.pixelColor(pixelOf(mPlot, 1, 4.5))), "the band leaks above the partner");
}

void TestGraph::aFillToAnotherGraphCropsAndInterpolates()
{
    FillPair pair = twoGraphs(mPlot, {0, 0.5, 1, 1.5}, {1, 1, 1, 1}, {2, 2, 2, 2});
    // The partner covers 0..1 only: the band must stop where its series ends, not run on to 1.5.
    pair.partner->setData(std::vector<double>{0, 1}, std::vector<std::vector<double>>{{2, 2}});
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                            QCPHandle<QCPGraph>(pair.partner),
                                            { .brush = QBrush(Qt::blue) }));
    mPlot->xAxis->setRange(-0.25, 1.75);
    mPlot->yAxis->setRange(0, 3);

    const QImage image = renderOf(mPlot);
    QVERIFY2(isBlue(image.pixelColor(pixelOf(mPlot, 0.5, 1.5))),
             "the interpolated band is missing over the common range");
    QVERIFY2(!isBlue(image.pixelColor(pixelOf(mPlot, 1.25, 1.5))),
             "the band is drawn past the partner's last key");
}

void TestGraph::noOverlapNoBand()
{
    FillPair pair = twoGraphs(mPlot, {0, 1}, {1, 1}, {2, 2});
    pair.partner->setData(std::vector<double>{2, 3}, std::vector<std::vector<double>>{{2, 2}});
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                            QCPHandle<QCPGraph>(pair.partner),
                                            { .brush = QBrush(Qt::blue) }));
    mPlot->xAxis->setRange(-0.5, 3.5);
    mPlot->yAxis->setRange(0, 4);

    QVERIFY2(!draws(renderOf(mPlot), mPlot->axisRect()->rect(), isBlue),
             "a band is drawn with no common key range");
}

void TestGraph::aFillToAGraphOfAnotherSystemIsAMisuse()
{
    MisuseScope misuse;
    FillPair pair = twoGraphs(mPlot, {0, 1}, {1, 1}, {2, 2});
    auto* otherRect = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(otherRect)));
    auto* other = otherRect->axis(QCPAxis::atBottom)->axisRect()->add<QCPGraph>(
            otherRect->axis(QCPAxis::atBottom), otherRect->axis(QCPAxis::atLeft)).get();
    other->setData(std::vector<double>{0, 1}, std::vector<std::vector<double>>{{2, 2}});

    QVERIFY(!mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                           QCPHandle<QCPGraph>(other),
                                           { .brush = QBrush(Qt::blue) }));
    QCOMPARE(MisuseScope::count(), std::size_t(1));
}

namespace
{
// 2.x's channel: the owner on y, the partner on y2 at 30, which y2's 0..40 places at y's 3.
FillPair graphsOnTwoValueAxes(QCustomPlot* plot)
{
    FillPair pair = twoGraphs(plot, {0, 1, 2}, {1, 1, 1}, {30, 30, 30});
    pair.partner->setSystem(QCPHandle<QCPCoordinateSystem>(plot->axisRect()->system(plot->xAxis, plot->yAxis2)));
    plot->xAxis->setRange(-0.5, 2.5);
    plot->yAxis->setRange(0, 4);
    plot->yAxis2->setRange(0, 40);
    return pair;
}
} // namespace

void TestGraph::aFillToAGraphOnAnotherValueAxis()
{
    FillPair pair = graphsOnTwoValueAxes(mPlot);
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                            QCPHandle<QCPGraph>(pair.partner),
                                            { .brush = QBrush(Qt::blue) }));

    const QImage image = renderOf(mPlot);
    QVERIFY2(isBlue(image.pixelColor(pixelOf(mPlot, 1, 2))), "the band is not drawn");
    QVERIFY2(!isBlue(image.pixelColor(pixelOf(mPlot, 1, 0.5))), "the band leaks below the owner");
    QVERIFY2(!isBlue(image.pixelColor(pixelOf(mPlot, 1, 3.5))),
             "the band ignores the partner's value axis");
}

void TestGraph::theBandFollowsTheOtherValueAxis()
{
    FillPair pair = graphsOnTwoValueAxes(mPlot);
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                            QCPHandle<QCPGraph>(pair.partner),
                                            { .brush = QBrush(Qt::blue) }));
    QVERIFY(isBlue(renderOf(mPlot).pixelColor(pixelOf(mPlot, 1, 2.5))));

    mPlot->yAxis2->setRange(0, 60); // the partner's 30 is now y's 2
    QImage image = renderOf(mPlot);
    QVERIFY2(isBlue(image.pixelColor(pixelOf(mPlot, 1, 1.5))), "the band is gone");
    QVERIFY2(!isBlue(image.pixelColor(pixelOf(mPlot, 1, 2.5))),
             "the band did not follow the partner's value axis");

    mPlot->yAxis->setRange(0, 8); // and this graph's own: the partner, mid-height, is y's 4
    image = renderOf(mPlot);
    QVERIFY2(isBlue(image.pixelColor(pixelOf(mPlot, 1, 3))),
             "the band did not follow this graph's value axis");
    QVERIFY2(!isBlue(image.pixelColor(pixelOf(mPlot, 1, 5))), "the band leaks above the partner");
}

void TestGraph::aPartnerMovedToAnotherSystemDrawsNoBand()
{
    FillPair pair = twoGraphs(mPlot, {0, 1, 2}, {1, 1, 1}, {2, 2, 2});
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                            QCPHandle<QCPGraph>(pair.partner),
                                            { .brush = QBrush(Qt::blue) }));
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(0, 3);
    QVERIFY2(isBlue(renderOf(mPlot).pixelColor(pixelOf(mPlot, 1, 1.5))), "the band is not drawn");

    auto* otherRect = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(otherRect)));
    pair.partner->setSystem(QCPHandle<QCPCoordinateSystem>(otherRect->system(otherRect->axis(QCPAxis::atBottom),
                                              otherRect->axis(QCPAxis::atLeft))));
    QVERIFY2(!draws(renderOf(mPlot), mPlot->axisRect()->rect(), isBlue),
             "the band survived the partner moving to another system");
}

void TestGraph::aPartnerDataChangeRedrawsTheBand()
{
    FillPair pair = twoGraphs(mPlot, {0, 1, 2}, {1, 1, 1}, {3, 3, 3});
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                            QCPHandle<QCPGraph>(pair.partner),
                                            { .brush = QBrush(Qt::blue) }));
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(0, 6);
    QVERIFY2(isBlue(renderOf(mPlot).pixelColor(pixelOf(mPlot, 1, 2))), "the band is not drawn");

    pair.partner->setData(std::vector<double>{0, 1, 2}, std::vector<std::vector<double>>{{0, 0, 0}});
    const QImage image = renderOf(mPlot);
    QVERIFY2(!isBlue(image.pixelColor(pixelOf(mPlot, 1, 2))), "the old band is still drawn");
    QVERIFY2(isBlue(image.pixelColor(pixelOf(mPlot, 1, 0.5))), "the new band is not drawn");
}

void TestGraph::aPartnerOnAnotherLayerRedrawsTheBand()
{
    QVERIFY(mPlot->addLayer(QStringLiteral("partnerLayer")));
    FillPair pair = twoGraphs(mPlot, {0, 1, 2}, {1, 1, 1}, {3, 3, 3});
    pair.partner->setLayer(mPlot->layer(QStringLiteral("partnerLayer")));
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                            QCPHandle<QCPGraph>(pair.partner),
                                            { .brush = QBrush(Qt::blue) }));
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(0, 6);
    QVERIFY2(isBlue(renderOf(mPlot).pixelColor(pixelOf(mPlot, 1, 2))), "the band is not drawn");

    pair.partner->setData(std::vector<double>{0, 1, 2}, std::vector<std::vector<double>>{{0, 0, 0}});
    const QImage image = renderOf(mPlot);
    QVERIFY2(!isBlue(image.pixelColor(pixelOf(mPlot, 1, 2))),
             "a partner on another layer left the old band");
    QVERIFY2(isBlue(image.pixelColor(pixelOf(mPlot, 1, 0.5))),
             "a partner on another layer did not redraw the band");
}

void TestGraph::theBandStaysOnTheGpuRibbon()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    FillPair pair = twoGraphs(mPlot, { 0, 1, 2, 3, 4 }, { 1, 1, 1, 1, 1 }, { 3, 3, 3, 3, 3 });
    const QCPHandle<QCPFillBetween> band
        = mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(pair.owner),
                                         QCPHandle<QCPGraph>(pair.partner),
                                         { .brush = QBrush(Qt::blue) });
    QVERIFY(band);
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 4);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mPlot->plottableRhiLayer(pair.owner->layer()));

    const qcp::FillBetweenCmd* fill = nullptr;
    for (const qcp::QCPDrawCommand& command : band->mCore.recordedList().commands)
        if (const auto* candidate = std::get_if<qcp::FillBetweenCmd>(&command))
            fill = candidate;
    QVERIFY(fill);
    QCOMPARE(fill->upper->size(), fill->lower->size());
    QVERIFY(fill->upper->size() >= 2);

    const QImage frame = mPlot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const QPoint probe(qRound(mPlot->xAxis->coordToPixel(2) * dpr),
                       qRound(mPlot->yAxis->coordToPixel(2) * dpr));
    QVERIFY2(isBlue(frame.pixelColor(probe)), "the GPU frame does not show the band");
}

// The order the drawing API keeps on both replays: the fill, then the graph's bars, then its lines.
void TestGraph::fillsDrawUnderErrorBarsUnderLines()
{
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    mg->setComponentPens({ QPen(Qt::red, 3), QPen(Qt::red, 3), QPen(Qt::red, 3) });
    mg->setComponentLineStyle(0, QCPGraph::lsLine);
    const QCPHandle<QCPFillBetween> band = mPlot->axisRect()->fillBetween(
        QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
        { .brush = QBrush(Qt::green), .firstComponent = 1, .secondComponent = 2 });
    QVERIFY(band);
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    const QImage image = renderOf(mPlot);

    int fills = 0;
    for (const qcp::QCPDrawCommand& command : band->mCore.recordedList().commands)
        fills += std::get_if<qcp::FillBetweenCmd>(&command) != nullptr;
    QVERIFY2(fills >= 1, "the fill recorded no band");
    int bars = -1, line = -1;
    const auto& commands = mg->mCore.recordedList().commands;
    for (int i = 0; i < int(commands.size()); ++i)
    {
        if (bars < 0 && std::get_if<qcp::ErrorBarsCmd>(&commands[i]))
            bars = i;
        if (line < 0 && std::get_if<qcp::PolylineDataCmd>(&commands[i]))
            line = i;
    }
    QVERIFY2(bars >= 0 && line >= 0, "a command is missing");
    QVERIFY2(bars < line, "bars must record before the lines");
    const auto indexIn = [&](const QCPLayerable* who)
    {
        const auto drawn = mPlot->layer("main")->children();
        for (int i = 0; i < drawn.size(); ++i)
            if (drawn[i].get() == who)
                return i;
        return -1;
    };
    QVERIFY2(indexIn(band.get()) >= 0 && indexIn(band.get()) < indexIn(mg),
             "the fill must draw under its lines");

    QVERIFY2(isRedish(image.pixelColor(pixelOf(mPlot, 2.5, 5.0))),
             "the line must draw over the fill");
    const QColor between = image.pixelColor(pixelOf(mPlot, 2.5, 4.0));
    QVERIFY2(between.green() > between.red() + 60, "the fill must be visible between the bars");
}

// The same order on the GPU replay: a line crossing an opaque fill keeps its pixel.
void TestGraph::fillsDrawUnderLinesOnTheGpu()
{
    if (!showWithRhi(mPlot))
        QSKIP("no exposed window with a QRhi in this environment");
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    mg->setComponentPens({ QPen(Qt::red, 3), QPen(Qt::red, 3), QPen(Qt::red, 3) });
    mg->setComponentLineStyle(0, QCPGraph::lsLine);
    QVERIFY(mPlot->axisRect()->fillBetween(QCPHandle<QCPGraph>(mg), QCPHandle<QCPGraph>(mg),
                                   { .brush = QBrush(Qt::green), .firstComponent = 1,
                                     .secondComponent = 2 }));
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mPlot->plottableRhiLayer(mg->layer()));
    const QImage frame = mPlot->grabFramebuffer();
    QVERIFY2(isRedish(colourAt(frame, pixelOf(mPlot, 2.5, 5.0))),
             "the line must draw over the fill on the GPU");
    const QColor between = colourAt(frame, pixelOf(mPlot, 2.5, 4.0));
    QVERIFY2(between.green() > between.red() + 60, "the fill must be visible between the bars");
}

// A fill whose edge crosses its target between two rows is two lobes, on the GPU as in an export:
// under the line on the left, over it on the right, and nothing on the far side of either.
void TestGraph::aCrossingFillIsTwoLobesOnTheGpu()
{
    if (!showWithRhi(mPlot))
        QSKIP("no exposed window with a QRhi in this environment");
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 0, 1 }, std::vector<std::vector<double>> { { -1, 1 } });
    mg->setComponentLineStyle(0, QCPGraph::lsNone);
    mg->setComponentFill({ .owner = 0, .target = 0.0, .brush = QBrush(Qt::green) });
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setRange(-1, 1);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QImage frame = mPlot->grabFramebuffer();
    const auto green = [&](double key, double value)
    {
        const QColor c = colourAt(frame, pixelOf(mPlot, key, value));
        return c.green() > c.red() + 60;
    };
    QVERIFY2(green(0.25, -0.25) && green(0.75, 0.25), "a lobe is missing");
    QVERIFY2(!green(0.6, -0.2) && !green(0.4, 0.2), "the fill reaches past where the edges cross");
}

// Error bars are one command: the replay builds every stem and cap from the centres and spans.
void TestGraph::errorBarsAreOneCommand()
{
    auto* mg = errorBarGraph(mPlot, 5, 1.0);
    mPlot->xAxis->setRange(-0.5, 4.5);
    mPlot->yAxis->setRange(0, 10);
    renderOf(mPlot);

    const qcp::ErrorBarsCmd* bars = nullptr;
    int count = 0;
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
        if (const auto* candidate = std::get_if<qcp::ErrorBarsCmd>(&command))
        {
            bars = candidate;
            ++count;
        }
    QCOMPARE(count, 1);
    QVERIFY(bars);
    QCOMPARE(bars->centres->size(), std::size_t(5));
    QVERIFY(!bars->spans);
    QVERIFY(bars->ends);
    QCOMPARE(bars->ends->size(), std::size_t(10));
    QCOMPARE((*bars->centres)[2], QPointF(2, 5));
    QCOMPARE((*bars->ends)[4], QPointF(2, 3));
    QCOMPARE((*bars->ends)[5], QPointF(2, 7));
    QVERIFY(bars->whiskerWidth > 0.0);
}

// Dense bars stay the translucent band they were: a fillBetween at the bars' colour, alpha 64.
void TestGraph::denseErrorBarsAreABand()
{
    auto* mg = errorBarGraph(mPlot, 2000, 0.01);
    mg->setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = QCP::PixelLength { 6 } });
    mPlot->xAxis->setRange(0, 20);
    mPlot->yAxis->setRange(0, 10);
    renderOf(mPlot);

    int fills = 0, bars = 0;
    const qcp::FillBetweenCmd* fill = nullptr;
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
    {
        if (const auto* candidate = std::get_if<qcp::FillBetweenCmd>(&command))
        {
            fill = candidate;
            ++fills;
        }
        bars += std::get_if<qcp::ErrorBarsCmd>(&command) != nullptr;
    }
    QCOMPARE(fills, 1);
    QCOMPARE(bars, 0);
    QVERIFY(fill);
    QCOMPARE(fill->brush.color().alpha(), 64);
}

// The icon recording is a summary of its own: one segment per component, not the plot's lines.
// A marker style with no pen of its own takes the component's pen, in the legend as on the plot.
void TestGraph::legendIconMarkerTakesTheComponentPen()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 0, 1 }, std::vector<std::vector<double>> { { 0, 1 } });
    mg->setComponentPens({ QPen(Qt::red, 2) });
    mg->setComponentLineStyle(0, QCPGraph::lsNone);
    mg->setComponentScatterStyle(0, QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 10 }));
    QImage image(40, 20, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QCPPainter painter(&image);
    mg->drawLegendIcon(&painter, QRectF(0, 0, 40, 20));
    painter.end();
    QCOMPARE(image.pixelColor(20, 10).rgb(), QColor(Qt::red).rgb());
}

void TestGraph::legendIconShowsEachComponent()
{
    auto* mg = threeColumnGraph(mPlot);
    mg->setComponentPens({ QPen(Qt::red, 3), QPen(Qt::green, 3), QPen(Qt::blue, 3) });
    QImage image(60, 20, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QCPPainter painter(&image);
    mg->drawLegendIcon(&painter, QRectF(0, 0, 60, 20));
    painter.end();
    QCOMPARE(image.pixelColor(10, 10).rgb(), QColor(Qt::red).rgb());
    QCOMPARE(image.pixelColor(30, 10).rgb(), QColor(Qt::green).rgb());
    QCOMPARE(image.pixelColor(50, 10).rgb(), QColor(Qt::blue).rgb());

    int lines = 0;
    for (const qcp::QCPDrawCommand& command : mg->mCore.iconRecordedList().commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
        {
            ++lines;
            QCOMPARE(line->points->size(), std::size_t(2));
        }
    QCOMPARE(lines, 3);
}

// --- R1-R4: the multigraph behaves as 2.x's QCPGraph ---

namespace
{
bool greenNear(const QImage& img, QPoint p)
{
    return dominantNear(img, p,
                        [](QColor c) { return c.green() - std::max(c.red(), c.blue()) > 80; });
}

bool magentaNear(const QImage& img, QPoint p, int radius)
{
    for (int dx = -radius; dx <= radius; ++dx)
        for (int dy = -radius; dy <= radius; ++dy)
        {
            const QColor c = img.pixelColor(p + QPoint(dx, dy));
            if (c.red() > 150 && c.blue() > 150 && c.green() < 100)
                return true;
        }
    return false;
}

//! The red and blue lines, selectable by rows, with a green selected pen on both.
QCPGraph* selectableLines(QCustomPlot* plot)
{
    auto* mg = redAndBlueHorizontalLines(plot);
    mg->setSelectable(QCP::stDataRange);
    for (int i = 0; i < mg->componentCount(); ++i)
        mg->setComponentSelectedPen(i, QPen(Qt::green, 5));
    return mg;
}

} // namespace

// 2.x: setSelection on the graph selects those rows; they draw with the selected pen. The rows are
// shared by every column.
void TestGraph::setSelectionDrawsTheSelectedSegments()
{
    auto* mg = selectableLines(mPlot);
    renderOf(mPlot); // a recording exists: the selection must replace it
    const QCPDataSelection rows(QCPDataRange(0, 2));
    mg->setSelection(rows);

    QCOMPARE(mg->componentSelection(0), rows);
    QCOMPARE(mg->componentSelection(1), rows);
    QCOMPARE(mg->selection(), rows);
    const QImage img = renderOf(mPlot);
    QVERIFY2(greenNear(img, pixelOf(mPlot, 0.5, 1)), "the selected red segment is not selected");
    QVERIFY2(greenNear(img, pixelOf(mPlot, 0.5, 2)), "the selected blue segment is not selected");
}

// A styled decorator is the user's choice: its pen draws the selected rows, as in 2.x.
void TestGraph::theDecoratorPenIsUsed()
{
    auto* mg = redAndBlueHorizontalLines(mPlot);
    mg->setSelectable(QCP::stDataRange);
    mg->setSelection(QCPDataSelection(QCPDataRange(0, 5)));
    renderOf(mPlot); // a recording exists: the decorator's pen must replace it
    mg->selectionDecorator()->setPen(QPen(Qt::green, 5));

    const QImage img = renderOf(mPlot);
    QVERIFY2(greenNear(img, pixelOf(mPlot, 2, 1)), "the decorator pen was not used");
    QVERIFY2(greenNear(img, pixelOf(mPlot, 2, 2)), "the decorator pen was not used");
}

void TestGraph::aDecoratorStyledBackToDefaultCountsAsUsers()
{
    auto* mg = selectableLines(mPlot);
    mg->setSelection(QCPDataSelection(QCPDataRange(0, 2)));
    QVERIFY(!mg->selectionDecorator()->isStyled());
    mg->selectionDecorator()->setPen(QPen(QColor(80, 80, 255), 2.5));
    QVERIFY(mg->selectionDecorator()->isStyled());

    QImage img = renderOf(mPlot);
    QVERIFY2(!greenNear(img, pixelOf(mPlot, 0.5, 1)), "the component selected pen was used");
    QVERIFY2(!greenNear(img, pixelOf(mPlot, 0.5, 2)), "the component selected pen was used");

    QCPSelectionDecorator fresh;
    QVERIFY(!fresh.isStyled());
    mg->selectionDecorator()->copyFrom(&fresh);
    QVERIFY(!mg->selectionDecorator()->isStyled());
    img = renderOf(mPlot);
    QVERIFY2(greenNear(img, pixelOf(mPlot, 0.5, 1)), "the component selected pen was not used");
    QVERIFY2(greenNear(img, pixelOf(mPlot, 0.5, 2)), "the component selected pen was not used");

    QCPSelectionDecoratorBracket bracket;
    QVERIFY(!bracket.isStyled());
    bracket.setBracketWidth(QCP::PixelLength { 10 });
    QVERIFY(bracket.isStyled());
}

void TestGraph::freshDecoratorsStayUnstyled()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    auto* curve = mPlot->add<QCPCurve>().get();
    auto* bars = mPlot->add<QCPBars>().get();
    auto* candles = mPlot->add<QCPFinancial>().get();
    const auto unstyled = [&]
    {
        QVERIFY(!graph->selectionDecorator()->isStyled());
        QVERIFY(!curve->selectionDecorator()->isStyled());
        QVERIFY(!bars->selectionDecorator()->isStyled());
        QVERIFY(!candles->selectionDecorator()->isStyled());
    };
    unstyled();
    QCOMPARE(bars->selectionDecorator()->brush().color(), QColor(160, 160, 255));
    const auto theme = QCPTheme::dark(mPlot);
    mPlot->setTheme(theme);
    unstyled();
    QCPSelectionDecorator fresh;
    graph->selectionDecorator()->copyFrom(&fresh);
    unstyled();
}

// The bracket decorator draws its brackets at the ends of the selected rows.
void TestGraph::theBracketDecoratorDraws()
{
    auto* mg = redAndBlueHorizontalLines(mPlot);
    mg->setSelectable(QCP::stDataRange);
    auto bracket = std::make_unique<QCPSelectionDecoratorBracket>();
    bracket->setBracketStyle(QCPSelectionDecoratorBracket::bsSquareBracket);
    bracket->setBracketPen(QPen(QColor(220, 0, 220), 3));
    bracket->setBracketWidth(QCP::PixelLength { 10 });
    bracket->setBracketHeight(QCP::PixelLength { 40 });
    mg->setSelectionDecorator(std::move(bracket));
    mg->setSelection(QCPDataSelection(QCPDataRange(1, 3)));

    const QImage img = renderOf(mPlot);
    // The square bracket's stroke runs 20 px above and under the row's point.
    const QPoint open = pixelOf(mPlot, 1, 1) + QPoint(0, 14);
    const QPoint close = pixelOf(mPlot, 2, 1) + QPoint(0, 14);
    QVERIFY2(magentaNear(img, open, 2), "no opening bracket");
    QVERIFY2(magentaNear(img, close, 2), "no closing bracket");
}

namespace
{
constexpr int kThinnedRows = 60'000; // raw rows, far more than the pixels, and markers thinned to the pixels

double noise(int row) { return double((quint64(row) * 2654435761u) % 900 + 100) / 1000.0; } // never near 0

//! \a rows of noise between 0 and 1, all in view, their bins on screen when there are that many. Selected
//! rows are blue.
QCPGraph* noisyGraph(QCustomPlot* plot, int rows)
{
    std::vector<double> keys(static_cast<std::size_t>(rows)), values(static_cast<std::size_t>(rows));
    for (int i = 0; i < rows; ++i)
    {
        keys[std::size_t(i)] = i;
        values[std::size_t(i)] = noise(i);
    }
    auto* mg = plot->add<QCPGraph>().get();
    mg->setData(std::move(keys), std::move(values));
    mg->setSelectable(QCP::stMultipleDataRanges);
    mg->setComponentPens({ QPen(Qt::red, 1) });
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 3));
    plot->xAxis->setRange(-0.02 * rows, 1.02 * rows);
    plot->yAxis->setRange(-0.1, 1.1);
    plot->replot(QCustomPlot::rpImmediateRefresh);
    return mg;
}

//! The points drawn in blue, lines and markers.
std::vector<QPointF> selectedPoints(const std::vector<qcp::QCPDrawCommand>& commands)
{
    std::vector<QPointF> points;
    const auto append = [&points](const std::vector<QPointF>& drawn)
    { std::ranges::copy_if(drawn, std::back_inserter(points), [](const QPointF& p) { return qIsFinite(p.x()); }); };
    for (const qcp::QCPDrawCommand& command : commands)
    {
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command);
            line && line->pen.color() == QColor(Qt::blue))
            append(*line->points);
        if (const auto* markers = std::get_if<qcp::MarkersCmd>(&command);
            markers && markers->style->pen().color() == QColor(Qt::blue))
            append(*markers->points);
    }
    return points;
}

bool isAmong(const std::vector<QPointF>& points, QPointF wanted)
{
    return std::ranges::find(points, wanted) != points.end();
}
} // namespace

void TestGraph::aClickedRowIsDrawnSelected_data()
{
    QTest::addColumn<int>("rows");
    QTest::addColumn<QCPGraph::LineStyle>("style");
    QTest::addColumn<bool>("hasMarkers");
    for (const int rows : { 6, kThinnedRows, kResampledRows })
        for (const bool hasMarkers : { false, true })
            for (const auto& [name, style] : { std::pair("line", QCPGraph::lsLine),
                                               std::pair("steps", QCPGraph::lsStepLeft),
                                               std::pair("impulses", QCPGraph::lsImpulse) })
                QTest::addRow("%d rows, %s%s", rows, name, hasMarkers ? ", markers" : "")
                    << rows << style << hasMarkers;
}

// A row is drawn where it is, also when the line on screen has no vertex there, and one row has no segment.
void TestGraph::aClickedRowIsDrawnSelected()
{
    QFETCH(int, rows);
    QFETCH(QCPGraph::LineStyle, style);
    QFETCH(bool, hasMarkers);
    auto* mg = noisyGraph(mPlot, rows);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mg->setLineStyle(style);
    if (hasMarkers)
        mg->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 5 }));
    const double pixel = rows > 6 ? mPlot->xAxis->range().size() / mPlot->axisRect()->width() : 0.0;
    QList<int> clicks { 0, 3, 2 * rows / 3, rows - 1 };
    for (int row = rows / 2; row < std::min(rows, rows / 2 + 60); ++row) // every place in a bin
        clicks.append(row);
    for (const int row : clicks)
    {
        mg->setSelection(QCPDataSelection(QCPDataRange(row, row + 1)));
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QCOMPARE(bool(mg->mL2Result), rows >= kResampledRows);
        const QPointF clicked(row, noise(row));
        const std::vector<QPointF> drawn = selectedPoints(mg->mCore.recordedList().commands);
        // A thinned line draws a row up to a pixel beside its key.
        QVERIFY2(std::ranges::any_of(drawn, [&](const QPointF& p)
                                     { return p.y() == clicked.y() && qAbs(p.x() - clicked.x()) <= pixel; }),
                 qPrintable(QString::number(row)));
        const bool atItsValue = std::ranges::all_of(drawn, [&](const QPointF& p)
                                                    { return p.y() == clicked.y() || p.y() == 0.0; });
        QVERIFY2(atItsValue, qPrintable(QString::number(row))); // 0: the foot of an impulse
        const QPoint underTheTip(0, style == QCPGraph::lsImpulse ? 3 : 0);
        QVERIFY2(blueNear(renderOf(mPlot), pixelOf(mPlot, clicked.x(), clicked.y()) + underTheTip),
                 qPrintable(QString::number(row)));
    }
}

void TestGraph::aFewRowsInsideOnePixelAreDrawnSelected()
{
    auto* mg = noisyGraph(mPlot, kResampledRows);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    const int first = kResampledRows / 2;
    mg->setSelection(QCPDataSelection(QCPDataRange(first, first + 10)));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const auto rows = std::views::iota(first, first + 10);
    const int lowest = std::ranges::min(rows, {}, noise);
    const int highest = std::ranges::max(rows, {}, noise);
    const std::vector<QPointF> drawn = selectedPoints(mg->mCore.recordedList().commands);
    QVERIFY(isAmong(drawn, QPointF(lowest, noise(lowest))));
    QVERIFY(isAmong(drawn, QPointF(highest, noise(highest))));
    for (const QPointF& point : drawn)
        QVERIFY(point.x() >= first && point.x() < first + 10);
}

void TestGraph::theSelectedRowsOfANoisyLineAreDrawn_data()
{
    QTest::addColumn<int>("rows");
    QTest::newRow("thinned") << kThinnedRows;
    QTest::newRow("summarised") << kResampledRows;
}

// A rect over a noisy line selects many ranges of a row or two. Each pixel shows the ones it holds.
void TestGraph::theSelectedRowsOfANoisyLineAreDrawn()
{
    QFETCH(int, rows);
    auto* mg = noisyGraph(mPlot, rows);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QCPDataSelection band;
    const auto isInBand = [](double value) { return value >= 0.4 && value <= 0.6; };
    for (int i = 0; i < rows; ++i)
        if (isInBand(noise(i)))
            band.addDataRange(QCPDataRange(i, i + 1), false);
    band.simplify();
    mg->setSelection(band);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const std::vector<QPointF> drawn = selectedPoints(mg->mCore.recordedList().commands);
    const double width = mPlot->axisRect()->width();
    QVERIFY2(drawn.size() <= 8.0 * width, qPrintable(QString::number(drawn.size())));
    for (const QPointF& point : drawn)
        QVERIFY2(isInBand(point.y()), qPrintable(QString::number(point.y())));
    const QImage image = renderOf(mPlot);
    for (int part = 1; part < 20; ++part)
        for (const double value : { 0.42, 0.5, 0.58 })
            QVERIFY2(blueNear(image, pixelOf(mPlot, part * rows / 20.0, value)),
                     qPrintable(QStringLiteral("%1 %2").arg(part).arg(value)));
    QVERIFY(!blueNear(image, pixelOf(mPlot, rows / 2.0, 0.8)));
}

void TestGraph::aClickedRowOnALogAxisIsDrawnSelected()
{
    auto* mg = noisyGraph(mPlot, kResampledRows);
    QCPScale base2 = QCPScale::log(2.0);
    mPlot->xAxis->setScale(base2);
    mPlot->xAxis->setRange(1, kResampledRows);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    for (const int row : { 1, 2, 500, 50'001, 100'003 })
    {
        mg->setSelection(QCPDataSelection(QCPDataRange(row, row + 1)));
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QVERIFY(mg->mL2Result);
        const std::vector<QPointF> drawn = selectedPoints(mg->mCore.recordedList().commands);
        QVERIFY2(isAmong(drawn, QPointF(row, noise(row))), qPrintable(QString::number(row)));
        QVERIFY2(blueNear(renderOf(mPlot), pixelOf(mPlot, row, noise(row))), qPrintable(QString::number(row)));
    }
    mg->setSelection(QCPDataSelection(QCPDataRange(0, 1))); // key 0 has no place on a log axis
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(selectedPoints(mg->mCore.recordedList().commands).empty());
}

// Two selected rows far apart hold only the edges of their bins: both are drawn.
void TestGraph::selectedRowsOnBothSidesOfAGapAreDrawn()
{
    std::vector<double> keys(std::size_t(kResampledRows), 0.0), values(std::size_t(kResampledRows), 0.5);
    const int left = kResampledRows / 2;
    for (int i = 0; i < kResampledRows; ++i)
        keys[std::size_t(i)] = i <= left ? i : i + 20'000;
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::move(keys), std::move(values));
    mg->setSelectable(QCP::stMultipleDataRanges);
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 3));
    mPlot->xAxis->setRange(0, kResampledRows + 20'000);
    mPlot->yAxis->setRange(0, 1);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mg->setSelection(QCPDataSelection(QCPDataRange(left, left + 2)));
    const QImage image = renderOf(mPlot);
    QVERIFY(blueNear(image, pixelOf(mPlot, left, 0.5)));
    QVERIFY(blueNear(image, pixelOf(mPlot, left + 1 + 20'000, 0.5)));
}

namespace
{
//! A few rows, any of them selectable; selected ones are blue.
QCPGraph* smallGraph(QCustomPlot* plot, std::vector<double> keys, std::vector<double> values)
{
    auto* mg = plot->add<QCPGraph>().get();
    plot->xAxis->setRange(-1, double(keys.size()));
    plot->yAxis->setRange(-1, 5);
    mg->setData(std::move(keys), std::move(values));
    mg->setSelectable(QCP::stMultipleDataRanges);
    mg->setComponentPens({ QPen(Qt::red, 1) });
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 3));
    return mg;
}
} // namespace

void TestGraph::selectedRowsAroundAHoleAtOneKeyAreDrawn()
{
    auto* mg = smallGraph(mPlot, { 0, 1, 1, 1 }, { 0, 1, qQNaN(), 2 });
    mg->setAdaptiveSampling(false);
    mg->setSelection(QCPDataSelection(QCPDataRange(1, 4)));
    const QImage image = renderOf(mPlot);
    QVERIFY(blueNear(image, pixelOf(mPlot, 1, 1)));
    QVERIFY(blueNear(image, pixelOf(mPlot, 1, 2)));
}

// Without a line, a selected row is seen only as a marker, and only some have one.
void TestGraph::selectedRowsBetweenTheDrawnMarkersAreDrawn()
{
    auto* mg = smallGraph(mPlot, { 0, 1, 2, 3, 4, 5 }, { 1, 1, 1, 1, 1, 1 });
    mg->setLineStyle(QCPGraph::lsNone);
    mg->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 5 }));
    mg->setScatterSkip(2); // rows 0 and 3
    mg->setSelection(QCPDataSelection(QCPDataRange(1, 3)));
    QImage image = renderOf(mPlot);
    QVERIFY(blueNear(image, pixelOf(mPlot, 1, 1)) && blueNear(image, pixelOf(mPlot, 2, 1)));

    mg->setSelection(QCPDataSelection(QCPDataRange(1, 5))); // row 3 stands for them
    image = renderOf(mPlot);
    QVERIFY(blueNear(image, pixelOf(mPlot, 3, 1)));
    QVERIFY(!blueNear(image, pixelOf(mPlot, 2, 1)));
}

void TestGraph::aSelectedRangeEndingInRowsWithoutAKeyIsDrawn()
{
    constexpr int rows = kResampledRows;
    constexpr int first = rows / 2;
    std::vector<double> keys(rows), values(rows);
    for (int i = 0; i < rows; ++i)
    {
        keys[std::size_t(i)] = i;
        values[std::size_t(i)] = noise(i);
    }
    keys[std::size_t(first + 9)] = qQNaN();
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->viewData(std::span<const double>(keys), std::vector { std::span<const double>(values) }, qcp::unowned);
    mg->setSelectable(QCP::stMultipleDataRanges);
    mg->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 5 }));
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 3));
    mPlot->xAxis->setRange(0, rows);
    mPlot->yAxis->setRange(0, 1.1);
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    QCPDataSelection selection(QCPDataRange(first, first + 10));
    selection += QCPDataRange(first + 5000, first + 20'000);
    mg->setSelection(selection);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mg->mL2Result);

    const std::vector<QPointF> drawn = selectedPoints(mg->mCore.recordedList().commands);
    const auto countIn = [&](int begin, int end)
    { return std::ranges::count_if(drawn, [&](const QPointF& p) { return p.x() >= begin && p.x() < end; }); };
    QVERIFY(countIn(first, first + 9) > 0);
    QVERIFY(countIn(first + 5000, first + 20'000) > 50);
}

void TestGraph::theDotOfASelectedRowFollowsThePen()
{
    auto* mg = smallGraph(mPlot, { 0, 1, 2 }, { 1, 1, 1 });
    const auto dots = [&]
    {
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        std::vector<QCPScatterStyle> styles;
        for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
            if (const auto* markers = std::get_if<qcp::MarkersCmd>(&command))
                styles.push_back(*markers->style);
        return styles;
    };
    mg->setSelection(QCPDataSelection(QCPDataRange(1, 2)));
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 3, Qt::DashLine));
    QCOMPARE(dots().size(), 1u);
    QCOMPARE(dots().front().pen().style(), Qt::SolidLine);
    mg->setComponentSelectedPen(0, Qt::NoPen);
    QCOMPARE(dots().size(), 0u);
}

void TestGraph::aSelectedRowWithNothingToDrawAddsNothing()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(QVector<double> { 0, 1, 2, 3 }, QVector<double> { 1, 1, qQNaN(), 1 });
    mg->setSelectable(QCP::stMultipleDataRanges);
    mg->setComponentSelectedPen(0, QPen(Qt::blue, 1));
    mPlot->xAxis->setRange(-1, 4);
    mPlot->yAxis->setRange(0, 2);
    mg->setSelection(QCPDataSelection(QCPDataRange(2, 3))); // no value
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(selectedPoints(mg->mCore.recordedList().commands).empty());

    mg->setSelection(QCPDataSelection(QCPDataRange(8, 9))); // no such row
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(selectedPoints(mg->mCore.recordedList().commands).empty());

    mg->setSelectable(QCP::stWhole); // the whole line is selected: it needs no point of its own
    mg->setSelection(QCPDataSelection(QCPDataRange(1, 2)));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(std::ranges::none_of(mg->mCore.recordedList().commands,
                                 [](const qcp::QCPDrawCommand& c) { return std::holds_alternative<qcp::MarkersCmd>(c); }));
}

// With colours by value, a selected line keeps its colours: so does a row on its own.
void TestGraph::aSelectedRowIsDrawnInItsColour()
{
    auto* mg = noisyGraph(mPlot, kResampledRows);
    std::vector<double> colours(std::size_t(kResampledRows), 0.0);
    const int row = kResampledRows / 2 + 1;
    colours[std::size_t(row)] = 1.0;
    mg->setColorValues(std::move(colours));
    mg->setSelection(QCPDataSelection(QCPDataRange(row, row + 1)));
    QTRY_VERIFY_WITH_TIMEOUT(!mg->pipeline().isBusy(), 10'000);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const qcp::MarkersCmd* dot = nullptr;
    for (const qcp::QCPDrawCommand& command : mg->mCore.recordedList().commands)
        if (const auto* markers = std::get_if<qcp::MarkersCmd>(&command))
            dot = markers;
    QVERIFY(dot && dot->points->size() == 1 && dot->colours && dot->colours->size() == 1);
    QCOMPARE(dot->points->front(), QPointF(row, noise(row)));
    QCOMPARE(dot->colours->front(), qcp::runColor(mg->mColor, mg->mColor.bucket(row)).rgba());
}

// SciQLopPlots' Escape: setSelection(QCPDataSelection()) on every selected graph must clear what
// each component had.
void TestGraph::clearingTheSelectionClearsEveryComponent()
{
    auto* mg = selectableLines(mPlot);
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(0, 5)));
    mg->setComponentSelection(1, QCPDataSelection(QCPDataRange(2, 4)));
    QVERIFY(mg->selected());

    mg->setSelection(QCPDataSelection());

    QVERIFY(!mg->selected());
    QVERIFY(mg->componentSelection(0).isEmpty());
    QVERIFY(mg->componentSelection(1).isEmpty());
    const QImage img = renderOf(mPlot);
    QVERIFY2(redNear(img, pixelOf(mPlot, 2, 1)), "the red line is still drawn selected");
    QVERIFY2(blueNear(img, pixelOf(mPlot, 3, 2)), "the blue line is still drawn selected");
}

// Only the selected rows take the selected pen: the rest of the line keeps its own.
void TestGraph::aPartialSelectionKeepsTheRestNormal()
{
    auto* mg = selectableLines(mPlot);
    mg->setComponentSelection(0, QCPDataSelection(QCPDataRange(0, 2)));

    const QImage img = renderOf(mPlot);
    QVERIFY2(greenNear(img, pixelOf(mPlot, 0.5, 1)), "the selected segment is not selected");
    QVERIFY2(redNear(img, pixelOf(mPlot, 2.5, 1)), "the unselected segment took the selected pen");
    QVERIFY2(redNear(img, pixelOf(mPlot, 3.5, 1)), "the unselected segment took the selected pen");
    QVERIFY2(blueNear(img, pixelOf(mPlot, 0.5, 2)), "the other component took the selection");
}

// 2.x's legend code finds a graph's row by its plottable.
void TestGraph::itemWithPlottableFindsAGraphRow()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 1.0, 2.0 },
                std::vector<std::vector<double>> { { 10.0, 20.0 }, { 1.0, 2.0 } });
    QCOMPARE(mPlot->legend->itemCount(), 1);

    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(mg)));
    QCPLegendItem* row = mPlot->legend->itemWithPlottable(QCPHandle<QCPPlottable>(mg));
    QVERIFY(row != nullptr);
    QCOMPARE(row, mPlot->legend->item(0).get());
    QVERIFY(qobject_cast<QCPGroupLegendItem*>(row) != nullptr);
}

// And casts it to a plottable row to reach the plottable.
void TestGraph::aGraphRowCastsToAPlottableRow()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 1.0, 2.0 }, std::vector<double> { 10.0, 20.0 });
    auto* row = qobject_cast<QCPPlottableLegendItem*>(mPlot->legend->item(0));
    QVERIFY(row != nullptr);
    QCOMPARE(row->plottable().get(), static_cast<QCPPlottable*>(mg));
}

// F-3 (overrules 5c R-2): setBrush recolours a fill and keeps where it fills to.
void TestGraph::setBrushKeepsAFillsConstantTarget()
{
    auto* mg = redAndBlueHorizontalLines(mPlot);
    mg->setComponentFill({ .owner = 0, .target = 5.0, .brush = QBrush(Qt::green) });
    const QBrush brush(QColor(255, 0, 0, 120));
    mg->setBrush(brush);

    const auto toConstant = mg->componentFill(0);
    QVERIFY(toConstant.has_value());
    QCOMPARE(toConstant->target, 5.0);
    QCOMPARE(mg->effectiveFillBrush(*toConstant), brush);
}

// A band made with the default brush takes the graph's brush, as 2.x's channel did.
// 2.x fills toward zero: on a negative log range zero is beyond the upper bound.
void TestGraph::aNegativeLogRangeFillsToTheUpperBound()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 0, 1, 2 }, std::vector<double> { -10, -10, -10 });
    mg->setBrush(QBrush(QColor(255, 0, 0, 120)));
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(-100, -1);
    renderOf(mPlot);

    const auto fill = mg->componentFill(0);
    QVERIFY(fill.has_value());
    const auto rows = mg->fillRows(*fill, *mg->dataSource().get(), 0, 3);
    QCOMPARE(int(rows.size()), 3);
    for (const auto& row : rows)
    {
        QCOMPARE(row.a, -10.0);
        QCOMPARE(row.b, -1.0);
    }
}

void TestGraph::aNegativeLogRangeImpulsesStartAtTheUpperBound()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 0, 1, 2 }, std::vector<double> { -10, -10, -10 });
    mg->setComponentPens({ QPen(Qt::red, 5) });
    mg->setLineStyle(QCPGraph::lsImpulse);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(-100, -1);

    const QImage img = renderOf(mPlot);
    QVERIFY2(redNear(img, pixelOf(mPlot, 1, -3)), "no impulse between the value and zero's side");
    QVERIFY2(!redNear(img, pixelOf(mPlot, 1, -40)), "the impulse runs to the far bound");
}

// --- 5c final review ---

namespace
{
//! One red line at value 1 over keys 0..4 with a green selected pen, selectable as \a type.
QCPGraph* oneRedLine(QCustomPlot* plot, std::optional<QCP::SelectionType> type = std::nullopt)
{
    auto* mg = plot->add<QCPGraph>().get();
    mg->setData(std::vector<double> { 0, 1, 2, 3, 4 }, std::vector<double> { 1, 1, 1, 1, 1 });
    mg->setComponentPens({ QPen(Qt::red, 5) });
    mg->setComponentSelectedPen(0, QPen(Qt::green, 5));
    if (type)
        mg->setSelectable(*type);
    plot->xAxis->setRange(0, 4);
    plot->yAxis->setRange(0, 3);
    renderOf(plot); // lays the axis rect out: clicks are placed in pixels
    return mg;
}

//! What a click at (key, value) hands the graph: the hit details of its selectTest.
QVariant clickDetails(QCustomPlot* plot, QCPGraph* mg, double key, double value)
{
    QVariant details;
    const double distance = mg->selectTest(QPointF(pixelOf(plot, key, value)), false, &details);
    return distance >= 0 ? details : QVariant();
}
} // namespace

// Whether a content change of \a partner still dirties \a owner (a registered dependent).
// C1: 2.x's default selection type is stWhole: a click selects the whole graph, drawn selected.
void TestGraph::aClickOnADefaultGraphSelectsTheWholeGraph()
{
    auto* mg = oneRedLine(mPlot);
    QCOMPARE(mg->selectable(), QCP::stWhole);
    renderOf(mPlot);
    bool changed = false;
    mg->selectEvent(nullptr, false, clickDetails(mPlot, mg, 2, 1), &changed);

    QVERIFY(changed);
    QVERIFY(mg->selected());
    const QImage img = renderOf(mPlot);
    QVERIFY2(greenNear(img, pixelOf(mPlot, 0.5, 1)), "the start of the line is not drawn selected");
    QVERIFY2(greenNear(img, pixelOf(mPlot, 3.5, 1)), "the end of the line is not drawn selected");
}

// C1: an additive click on a whole-selected graph toggles it off (2.x).
void TestGraph::anAdditiveClickOnAWholeSelectedGraphDeselectsIt()
{
    auto* mg = oneRedLine(mPlot);
    bool changed = false;
    mg->selectEvent(nullptr, false, clickDetails(mPlot, mg, 2, 1), &changed);
    QVERIFY(mg->selected());

    changed = false;
    mg->selectEvent(nullptr, true, clickDetails(mPlot, mg, 3, 1), &changed);

    QVERIFY(changed);
    QVERIFY2(!mg->selected(), "the additive click did not deselect the graph");
    QVERIFY(mg->componentSelection(0).isEmpty());
}

// C1: with rows, an additive click on a selected row deselects that row (2.x's toggle).
void TestGraph::anAdditiveClickOnASelectedRowDeselectsIt()
{
    auto* mg = oneRedLine(mPlot, QCP::stDataRange);
    bool changed = false;
    mg->selectEvent(nullptr, false, clickDetails(mPlot, mg, 2, 1), &changed);
    QCOMPARE(mg->componentSelection(0), QCPDataSelection(QCPDataRange(2, 3)));

    changed = false;
    mg->selectEvent(nullptr, true, clickDetails(mPlot, mg, 2, 1), &changed);

    QVERIFY(changed);
    QVERIFY2(mg->componentSelection(0).isEmpty(), "the additive click did not toggle the row off");
    QVERIFY(!mg->selected());
}

// C1: a rect selection keeps the type: stSingleData selects one row.
void TestGraph::aRectSelectionHonoursStSingleData()
{
    auto* mg = oneRedLine(mPlot, QCP::stSingleData);
    renderOf(mPlot);
    const QRectF rect(QPointF(pixelOf(mPlot, 0.5, 2)), QPointF(pixelOf(mPlot, 3.5, 0)));
    const QCPDataSelection hit = mg->selectTestRect(rect, true);
    QCOMPARE(hit.dataPointCount(), 3);

    bool changed = false;
    mg->selectEvent(nullptr, false, QVariant::fromValue(hit), &changed);

    QCOMPARE(mg->selection().dataPointCount(), 1);
    QCOMPARE(mg->componentSelection(0).dataPointCount(), 1);
}

// I1: a type that drops the selection drops it from every component, and the graph redraws.
void TestGraph::makingAGraphUnselectableClearsEveryComponent()
{
    auto* mg = selectableLines(mPlot);
    mg->setSelection(QCPDataSelection(QCPDataRange(0, 5)));
    renderOf(mPlot);

    mg->setSelectable(QCP::stNone);

    QVERIFY(!mg->selected());
    QVERIFY(mg->componentSelection(0).isEmpty());
    QVERIFY(mg->componentSelection(1).isEmpty());
    mg->setComponentSelection(1, QCPDataSelection()); // recomputes the union of the components
    QVERIFY2(!mg->selected(), "the old selection came back from the components");
    const QImage img = renderOf(mPlot);
    QVERIFY2(redNear(img, pixelOf(mPlot, 2, 1)), "the red line is still drawn selected");
}

// I4: 2.x's 1D accessors answer 0 outside the data, as the old graph's did.
void TestGraph::theDataAccessorsAnswerZeroOutsideTheData()
{
    auto* mg = rampGraph(mPlot, 5);
    QCOMPARE(mg->dataMainKey(5), 0.0);
    QCOMPARE(mg->dataMainKey(-1), 0.0);
    QCOMPARE(mg->dataSortKey(99), 0.0);
    QCOMPARE(mg->dataMainValue(5), 0.0);
    QCOMPARE(mg->dataValueRange(5), QCPRange(0, 0));
    QCOMPARE(mg->dataPixelPosition(5), QPointF());
}

// I4: a rolling window keeps a selection of rows that are gone; the bracket must not read them.
void TestGraph::aBracketOnASelectionBeyondTheDataDoesNotReadPastIt()
{
    auto* mg = rampGraph(mPlot, 100);
    mg->setSelectable(QCP::stDataRange);
    mg->setSelectionDecorator(std::make_unique<QCPSelectionDecoratorBracket>());
    mg->rescaleAxes();
    mg->setSelection(QCPDataSelection(QCPDataRange(90, 100)));
    renderOf(mPlot);

    mg->removeDataBefore(50);
    QCOMPARE(mg->dataCount(), 50);
    renderOf(mPlot); // ASan: no read past the 50 rows
}

// I5: the per-vertex lookup is a search, not a scan; it must still answer every row right, on the
// raw rows and on a resampled source's keys.
void TestGraph::manySelectedRangesMarkEachRow()
{
    const int rows = 2000;
    auto* mg = rampGraph(mPlot, rows);
    auto* twin = rampGraph(mPlot, rows); // another source object: the key branch
    mg->setSelectable(QCP::stMultipleDataRanges);
    QCPDataSelection every2nd;
    for (int i = 0; i < rows; i += 2)
        every2nd.addDataRange(QCPDataRange(i, i + 1), false);
    mg->setSelection(every2nd);
    QCOMPARE(mg->componentSelection(0).dataRangeCount(), rows / 2);

    std::vector<qsizetype> all(static_cast<std::size_t>(rows));
    std::iota(all.begin(), all.end(), 0);
    const std::vector<QPointF> line = mg->mDataSource->linesInData(0, 0, rows, 0.0);
    const std::vector<char> raw = mg->selectedVertices(0, *mg->dataSource().get(), line, all);
    const std::vector<char> keyed = mg->selectedVertices(0, *twin->dataSource().get(), line, all);
    for (int i = 0; i < rows; ++i)
    {
        QCOMPARE(bool(raw[std::size_t(i)]), i % 2 == 0);
        QCOMPARE(bool(keyed[std::size_t(i)]), i % 2 == 0);
    }
}

// M1: 2.x's properties and the scatterStyle getter.
void TestGraph::theTwoXPropertiesAnswer()
{
    auto* mg = rampGraph(mPlot, 5, 2);
    QVERIFY(mg->setProperty("lineStyle", QVariant::fromValue(QCPGraph::lsStepLeft)));
    QCOMPARE(mg->lineStyle(), QCPGraph::lsStepLeft);
    QVERIFY(mg->setProperty("scatterSkip", 3));
    QCOMPARE(mg->property("scatterSkip").toInt(), 3);
    QVERIFY(mg->setProperty("adaptiveSampling", false));
    QCOMPARE(mg->property("adaptiveSampling").toBool(), false);
    const QCPScatterStyle disc(QCPScatterStyle::ssDisc,QCP::PixelLength { 7 });
    QVERIFY(mg->setProperty("scatterStyle", QVariant::fromValue(disc)));
    QCOMPARE(mg->property("scatterStyle").value<QCPScatterStyle>().shape(), QCPScatterStyle::ssDisc);
    QCOMPARE(mg->property("scatterStyle").value<QCPScatterStyle>().size().px, 7.0);
    QCOMPARE(mg->scatterStyle().shape(), QCPScatterStyle::ssDisc);
    QCOMPARE(mg->scatterStyle().size().px, 7.0);
    mg->setComponentScatterStyle(1, QCPScatterStyle(QCPScatterStyle::ssCross));
    QCOMPARE(mg->scatterStyle().shape(), QCPScatterStyle::ssDisc); // component 0's
    auto* empty = mPlot->add<QCPGraph>().get();
    empty->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssSquare));
    QCOMPARE(empty->scatterStyle().shape(), QCPScatterStyle::ssSquare); // the one data will take
}

// M2: iSelectPlottablesBeyondAxisRect lets a click outside the rect reach the graph (2.x).
void TestGraph::aGraphIsSelectableBeyondTheRectWhenAsked()
{
    auto* mg = oneRedLine(mPlot);
    renderOf(mPlot);
    const QPointF outside = QPointF(mPlot->axisRect()->rect().left() - 4, pixelOf(mPlot, 0, 1).y());
    QCOMPARE(mg->selectTest(outside, false), -1.0);

    mPlot->setInteraction(QCP::iSelectPlottablesBeyondAxisRect, true);

    const double distance = mg->selectTest(outside, false);
    QVERIFY2(distance >= 0 && distance < 10, qPrintable(QString::number(distance)));
}

// M10: a fill brush for a component without a fill changes nothing, so nothing re-records.
void TestGraph::aFillBrushWithoutAFillDoesNotDirty()
{
    auto* mg = rampGraph(mPlot, 5);
    renderOf(mPlot);
    const quint64 generation = mg->mCore.generation();
    mg->setComponentFillBrush(0, QBrush(Qt::red));
    QCOMPARE(mg->mCore.generation(), generation);
}

// Both bounds are included, so an interval of one key holds that key.
void TestGraph::removeDataBetweenEqualKeysRemovesThatKey()
{
    auto* mg = rampGraph(mPlot, 6);
    mg->removeData(2.0, 2.0);
    QCOMPARE(mg->dataCount(), 5);
    QCOMPARE(mg->dataSource().keyAt(2), 3.0);
    mg->removeData(2.0, 2.0); // gone already
    QCOMPARE(mg->dataCount(), 5);
}

void TestGraph::componentSetterOutOfRangeReportsOnce()
{
    test_misuse::Scoped misuse;
    auto* mg = rampGraph(mPlot, 4, 2);
    const QString name = mg->component(0).name;
    const QPen pen = mg->component(0).pen;
    const auto change = [&](const char* what, const std::function<void(int)>& setter)
    {
        for (const int index : { -1, 2, 5 })
        {
            test_misuse::calls.clear();
            setter(index);
            QVERIFY2(test_misuse::calls.size() == 1, what);
        }
    };

    change("setComponentName", [&](int i) { mg->setComponentName(i, "x"); });
    change("setComponentPen", [&](int i) { mg->setComponentPen(i, QPen(Qt::red, 3)); });
    change("setComponentSelectedPen", [&](int i) { mg->setComponentSelectedPen(i, QPen(Qt::red)); });
    change("setComponentInLegend", [&](int i) { mg->setComponentInLegend(i, false); });
    change("setComponentVisible", [&](int i) { mg->setComponentVisible(i, false); });
    change("setComponentLineStyle", [&](int i) { mg->setComponentLineStyle(i, QCPGraph::lsStepLeft); });
    change("setComponentScatterStyle",
           [&](int i) { mg->setComponentScatterStyle(i, QCPScatterStyle(QCPScatterStyle::ssCross)); });
    change("setComponentSelection",
           [&](int i) { mg->setComponentSelection(i, QCPDataSelection(QCPDataRange(0, 1))); });
    QCOMPARE(mg->component(0).name, name);
    QCOMPARE(mg->component(0).pen, pen);
    QVERIFY(mg->component(1).visible);
    QVERIFY(mg->component(1).inLegend);
}

void TestGraph::longComponentListsStopAtTheLastComponent()
{
    test_misuse::Scoped misuse;
    auto* mg = rampGraph(mPlot, 4, 2);
    mg->setComponentNames({ "a", "b", "c" });
    mg->setComponentPens({ QPen(Qt::red), QPen(Qt::blue), QPen(Qt::green) });
    QCOMPARE(mg->component(1).name, QStringLiteral("b"));
    QCOMPARE(test_misuse::calls.size(), std::size_t(0));
}

void TestGraph::setComponentPenToItsThemedPenSticks()
{
    auto* mg = rampGraph(mPlot, 4, 1);
    QVERIFY(mg->component(0).themed);
    mg->setComponentPen(0, mg->component(0).pen);
    QVERIFY2(!mg->component(0).themed, "a pen named here is the component's own, even one it shows");
}

namespace
{
constexpr auto anyStyle = [](const QCPScatterStyle&) { return true; };

//! The points of the recorded markers whose style \a wanted accepts.
template <typename Wanted>
std::vector<QPointF> markerPoints(const QCPDrawList& recorded, const Wanted& wanted)
{
    std::vector<QPointF> points;
    for (const qcp::QCPDrawCommand& command : recorded.commands)
        if (const auto* markers = std::get_if<qcp::MarkersCmd>(&command); markers && wanted(*markers->style))
            points.insert(points.end(), markers->points->begin(), markers->points->end());
    return points;
}

std::vector<QPointF> pointsInView(const QCustomPlot& plot, std::vector<QPointF> points)
{
    std::erase_if(points, [&](const QPointF& point)
                  { return !plot.xAxis->range().contains(point.x()) || !plot.yAxis->range().contains(point.y()); });
    return points;
}

std::set<std::pair<int, int>> pixelsOf(const QCustomPlot& plot, const std::vector<QPointF>& points)
{
    std::set<std::pair<int, int>> pixels;
    for (const QPointF& point : points)
        pixels.insert({ int(plot.xAxis->coordToPixel(point.x())), int(plot.yAxis->coordToPixel(point.y())) });
    return pixels;
}

//! Whether each of \a wanted is in \a found or beside one that is: the cells of the markers are not
//! cut where the pixels are, nor where the view ends.
bool covers(const std::set<std::pair<int, int>>& found, const std::set<std::pair<int, int>>& wanted)
{
    return std::ranges::all_of(wanted, [&](const std::pair<int, int>& pixel)
    {
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                if (found.contains({ pixel.first + dx, pixel.second + dy }))
                    return true;
        return false;
    });
}

//! Points around the middle of the view, most of them near it: a pixel column has many rows, and few
//! are its lowest or its highest.
std::vector<QPointF> cloudOf(int rows)
{
    std::mt19937 random(5);
    std::normal_distribution<double> value(100, 20);
    std::vector<QPointF> points;
    for (int i = 0; i < rows; ++i)
        points.emplace_back(1.0 + 99.0 * i / (rows - 1), std::max(1.0, value(random)));
    return points;
}

QCPGraph* cloudGraph(QCustomPlot* plot, const std::vector<QPointF>& points)
{
    std::vector<double> keys, values;
    for (const QPointF& point : points)
    {
        keys.push_back(point.x());
        values.push_back(point.y());
    }
    auto* graph = plot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, QCP::PixelLength { 3 }));
    graph->setData(std::move(keys), std::move(values));
    const bool negative = points.front().x() < 0;
    plot->xAxis->setRange(negative ? QCPRange(-100, -1) : QCPRange(1, 100));
    plot->yAxis->setRange(negative ? QCPRange(-200, -1) : QCPRange(1, 200));
    plot->replot(QCustomPlot::rpImmediateRefresh);
    if (!settles(graph))
        qWarning("cloudGraph: the graph is still busy");
    plot->replot(QCustomPlot::rpImmediateRefresh);
    return graph;
}
}

void TestGraph::aCloudHasAMarkerWhereverItHasRows_data()
{
    QTest::addColumn<int>("rows");
    QTest::addColumn<QCPScale>("scale");
    QTest::newRow("some rows") << 80'000 << QCPScale();
    QTest::newRow("many rows") << 300'000 << QCPScale();
    QTest::newRow("rows for several threads") << 1'500'000 << QCPScale();
    QTest::newRow("log axes") << 300'000 << QCPScale::log();
    QTest::newRow("symlog axes") << 300'000 << QCPScale::symlog(10);
}

void TestGraph::aCloudOnNegativeLogAxesHasItsMarkers()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->yAxis->setScale(QCPScale::log());
    std::vector<QPointF> points = cloudOf(300'000);
    std::ranges::transform(points, points.begin(), [](const QPointF& point) { return -point; });
    std::ranges::reverse(points);
    const auto* graph = cloudGraph(mPlot, points);

    const std::vector<QPointF> marked = markerPoints(graph->mCore.recordedList(), anyStyle);
    QVERIFY(covers(pixelsOf(*mPlot, marked), pixelsOf(*mPlot, pointsInView(*mPlot, points))));
}

void TestGraph::aCloudHasAMarkerWhereverItHasRows()
{
    QFETCH(int, rows);
    QFETCH(QCPScale, scale);
    mPlot->xAxis->setScale(scale);
    mPlot->yAxis->setScale(scale);
    const std::vector<QPointF> points = cloudOf(rows);
    const auto* graph = cloudGraph(mPlot, points);

    const std::vector<QPointF> marked = markerPoints(graph->mCore.recordedList(), anyStyle);
    QVERIFY2(covers(pixelsOf(*mPlot, marked), pixelsOf(*mPlot, pointsInView(*mPlot, points))), "a part of the cloud has no marker");
    QVERIFY2(marked.size() < std::size_t(rows), "rows that share a pixel have a marker each");
}

void TestGraph::aCloudKeepsItsMarkersInAPanAndNotInAZoom()
{
    const std::vector<QPointF> points = cloudOf(300'000);
    const auto* graph = cloudGraph(mPlot, points);
    const int recordings = graph->mCore.recordingCount();

    mPlot->yAxis->setRange(51, 250);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(graph->mCore.recordingCount(), recordings);

    for (const QCPRange& values : { QCPRange(90, 110), QCPRange(20, 40), QCPRange(99, 101) })
    {
        mPlot->yAxis->setRange(values);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        const std::vector<QPointF> marked = markerPoints(graph->mCore.recordedList(), anyStyle);
        QVERIFY2(covers(pixelsOf(*mPlot, marked), pixelsOf(*mPlot, pointsInView(*mPlot, points))),
                 qPrintable(QString("%1 markers from %2 on").arg(marked.size()).arg(values.lower)));
    }
}

void TestGraph::aCloudIsDrawnOnTheWidestLogAxes()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->yAxis->setScale(QCPScale::log());
    const auto* graph = cloudGraph(mPlot, cloudOf(100'000));
    for (const QCPRange& range : { QCPRange(1e-250, 1000), QCPRange(1, 1e200), QCPRange(1e-100, 1e200) })
    {
        mPlot->xAxis->setRange(range);
        mPlot->yAxis->setRange(range);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QVERIFY(!markerPoints(graph->mCore.recordedList(), anyStyle).empty());
    }
}

void TestGraph::eachPixelOfTheSelectedRowsHasASelectedMarker()
{
    const std::vector<QPointF> points = cloudOf(300'000);
    auto* graph = cloudGraph(mPlot, points);
    graph->setSelectable(QCP::stMultipleDataRanges);
    graph->setComponentSelectedPen(0, QPen(Qt::blue, 3));
    QCPDataSelection selection;
    for (qsizetype row = 0; row < 300'000; row += 100)
        selection.addDataRange(QCPDataRange(row, row + 1));
    graph->setSelection(selection);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    std::vector<QPointF> selected;
    for (std::size_t row = 0; row < points.size(); row += 100)
        selected.push_back(points[row]);
    const auto isBlue = [](const QCPScatterStyle& style) { return style.pen().color() == QColor(Qt::blue); };
    const std::vector<QPointF> marked = markerPoints(graph->mCore.recordedList(), isBlue);
    QVERIFY(covers(pixelsOf(*mPlot, marked), pixelsOf(*mPlot, pointsInView(*mPlot, selected))));
    for (const QPointF& point : marked)
        QVERIFY(std::ranges::binary_search(selected, point.x(), {}, &QPointF::x));
}

void TestGraph::theMarkersLeftOutStayTheSameInAPan()
{
    std::vector<double> rows(1000);
    std::iota(rows.begin(), rows.end(), 0.0);
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(rows, rows);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, QCP::PixelLength { 3 }));
    graph->setScatterSkip(6);
    for (const double lower : { 200.0, 500.0, 503.0 })
    {
        mPlot->xAxis->setRange(lower, lower + 10);
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        const std::vector<QPointF> marked = markerPoints(graph->mCore.recordedList(), anyStyle);
        QVERIFY(!marked.empty());
        for (const QPointF& point : marked)
            QCOMPARE(int(point.x()) % 7, 0);
    }
}

void TestGraph::fewRowsHaveAMarkerEach()
{
    const std::vector<QPointF> points = cloudOf(20'000);
    const auto* graph = cloudGraph(mPlot, points);
    QCOMPARE(markerPoints(graph->mCore.recordedList(), anyStyle), points);
}

void TestGraph::aBurstOfEditsIsShownOnce()
{
    const auto graph = mPlot->axisRect()->line(std::vector<double> { 0.0 }, std::vector<double> { 0.0 });
    QVERIFY(graph);
    QCoreApplication::processEvents();
    QSignalSpy replots(mPlot, &QCustomPlot::afterReplot);
    for (int i = 1; i <= 500; ++i)
        graph->addData(double(i), double(i));
    QCOMPARE(replots.count(), 0);
    QTRY_COMPARE(replots.count(), 1);
    QCoreApplication::processEvents();
    QCOMPARE(replots.count(), 1);
    QVERIFY(mPlot->xAxis->range().upper >= 500.0);
}
