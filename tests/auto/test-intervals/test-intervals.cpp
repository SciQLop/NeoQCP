#include "test-intervals.h"
#include "internals.h"
#include "painting/draw-commands.h"
#include "misuse.h"
#include "../misuse-recorder.h"
#include "qcustomplot.h"
#include "reference-image.h"
#include "plottables/lane-layout.h"
#include <QPointer>
#include "plottables/intervals-algo.h"
#include "plottables/plottable-intervals.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QtWidgets/qtestsupport_widgets.h>
#include <limits>
#include <numeric>

using qcp::detail::Internals;

void TestIntervals::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
}

void TestIntervals::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestIntervals::lanesAreAppendedInFirstSeenOrder()
{
    QCPLaneLayout layout;
    QCOMPARE(layout.laneIndex("MSA"), 0);
    QCOMPARE(layout.laneIndex("MGF"), 1);
    QCOMPARE(layout.laneIndex("MSA"), 0);
    QCOMPARE(layout.laneNames(), QStringList({"MSA", "MGF"}));
    QCOMPARE(layout.visibleLaneCount(), 2);
}

void TestIntervals::bandsStackFromTheTopOfTheAxisRect()
{
    QCPLaneLayout layout;
    layout.setLaneHeight(14);
    layout.laneIndex("A");
    layout.laneIndex("B");
    const QRect rect(10, 20, 300, 200);
    const auto a = layout.laneBand(0, rect);
    const auto b = layout.laneBand(1, rect);
    QVERIFY(a && b);
    QCOMPARE(a->top, 20.0);
    QCOMPARE(a->bottom, 34.0);
    QCOMPARE(b->top, 34.0);
    QCOMPARE(layout.totalHeight(), 28);
}

void TestIntervals::hiddenLaneHasNoBand()
{
    QCPLaneLayout layout;
    layout.laneIndex("A");
    layout.laneIndex("B");
    layout.setDisplayOrder({"B"});
    QVERIFY(!layout.laneBand(0, QRect(0, 0, 100, 100)));
    QCOMPARE(layout.laneBand(1, QRect(0, 0, 100, 100))->top, 0.0);
    QVERIFY(!layout.laneVisible(0));
}

void TestIntervals::displayOrderReordersAndHides()
{
    QCPLaneLayout layout;
    layout.laneIndex("A");
    layout.laneIndex("B");
    QSignalSpy spy(&layout, &QCPLaneLayout::changed);
    layout.setDisplayOrder({"B", "A", "C"});
    QCOMPARE(layout.displayOrder(), QStringList({"B", "A", "C"}));
    QCOMPARE(layout.laneNames(), QStringList({"A", "B", "C"}));
    QCOMPARE(spy.count(), 1);
}

void TestIntervals::renameKeepsTheIndex()
{
    QCPLaneLayout layout;
    layout.laneIndex("A");
    layout.renameLane("A", "Z");
    QCOMPARE(layout.laneIndex("Z"), 0);
    test_misuse::Scoped misuse;
    layout.renameLane("missing", "Y");
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(layout.laneNames(), QStringList { "Z" });
}

// A name another lane holds is refused: one misuse report, and the lane names stay as they were.
void TestIntervals::renameToAUsedNameIsMisuse()
{
    QCPLaneLayout layout;
    layout.laneIndex("A");
    layout.laneIndex("B");
    test_misuse::Scoped misuse;
    layout.renameLane("A", "B");
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(layout.laneNames(), QStringList({ "A", "B" }));
}

void TestIntervals::laneAtInvertsLaneBand()
{
    QCPLaneLayout layout;
    layout.setLaneHeight(10);
    layout.laneIndex("A");
    layout.laneIndex("B");
    const QRect rect(0, 50, 100, 100);
    QCOMPARE(layout.laneAt(55, rect), 0);
    QCOMPARE(layout.laneAt(65, rect), 1);
    QCOMPARE(layout.laneAt(75, rect), -1);
    QCOMPARE(layout.laneAt(40, rect), -1);
}

// A lanes plot labels its lanes with y-axis ticks, which follow the axis rect. The bands must
// follow it too, or bars and names drift apart whenever the plot isn't at its natural height.
void TestIntervals::lanesPlacementSplitsTheAxisRect()
{
    QCPLaneLayout layout;
    layout.setLaneHeight(18);
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    layout.laneIndices({ "A", "B", "C" });
    const QRect rect(0, 10, 100, 90);
    const auto b = layout.laneBand(1, rect);
    QVERIFY(b);
    QCOMPARE(b->top, 40.0);
    QCOMPARE(b->bottom, 70.0);
    QCOMPARE(layout.laneAt(45, rect), 1);
    QCOMPARE(layout.laneAt(95, rect), 2);
    QCOMPARE(layout.lanePixelHeight(rect), 30.0);
    QCOMPARE(layout.lanePixelHeight(QRect(0, 0, 100, 54)), 18.0); // natural height
}

void TestIntervals::busShapeHasAngledEnds()
{
    const QPolygonF hex = qcp::intervals::busShape(QRectF(0, 0, 40, 14), 4);
    QCOMPARE(hex, QPolygonF({ { 0, 7 }, { 4, 0 }, { 36, 0 }, { 40, 7 }, { 36, 14 }, { 4, 14 } }));
    // Too narrow for the full slant: the ends meet in the middle, a diamond-like shape.
    const QPolygonF narrow = qcp::intervals::busShape(QRectF(0, 0, 6, 14), 4);
    QCOMPARE(narrow[1], QPointF(3, 0));
    QCOMPARE(narrow[2], QPointF(3, 0));
}

void TestIntervals::fanTriangulatesAConvexPolygon()
{
    std::vector<float> out;
    qcp::intervals::appendFan(out, qcp::intervals::busShape(QRectF(0, 0, 40, 14), 4), { 1, 0, 0, 1 });
    QCOMPARE(out.size(), std::size_t { 4 * 3 * 6 }); // 4 triangles, 3 vertices, x y r g b a
}

void TestIntervals::labelsElideOrHide()
{
    const QFontMetricsF fm(QFont{});
    using qcp::intervals::fittedLabel;
    QCOMPARE(fittedLabel(fm, "burst mode", fm.horizontalAdvance("burst mode") + 1), QString("burst mode"));
    const auto elided = fittedLabel(fm, "burst mode", fm.horizontalAdvance(QStringLiteral("burs…")) + 1);
    QVERIFY(elided && elided->endsWith(QChar(0x2026)) && elided->size() >= 4);
    QVERIFY(!fittedLabel(fm, "burst mode", fm.horizontalAdvance(QStringLiteral("b…"))));
    QCOMPARE(fittedLabel(fm, "LM", fm.horizontalAdvance("LM") + 1), QString("LM")); // short text fits whole
}

namespace {
qcp::intervals::Columns columns(std::vector<double> start, std::vector<double> stop,
                                std::vector<int> lane)
{
    const auto n = start.size();
    qcp::intervals::Columns c;
    c.start = std::move(start);
    c.stop = std::move(stop);
    c.lane = std::move(lane);
    c.category.assign(n, 0);
    c.ids.resize(n);
    std::iota(c.ids.begin(), c.ids.end(), qint64 { 100 });
    return c;
}
} // namespace

void TestIntervals::invalidColumnsAreReported()
{
    using qcp::intervals::invalidColumns;
    QVERIFY(!invalidColumns(columns({0, 1}, {1, 2}, {0, 0})));
    auto shortStop = columns({0, 1}, {1, 2}, {0, 0});
    shortStop.stop.pop_back();
    QVERIFY(invalidColumns(shortStop));
    QVERIFY(invalidColumns(columns({2}, {1}, {0})));
    QVERIFY(invalidColumns(columns({std::nan("")}, {1}, {0})));
    auto badLabels = columns({0}, {1}, {0});
    badLabels.labels = QStringList { "a", "b" };
    QVERIFY(invalidColumns(badLabels));
    auto noIds = columns({0, 1}, {1, 2}, {0, 0});
    noIds.ids.clear();
    QVERIFY(!invalidColumns(noIds));
}

void TestIntervals::groupByLaneSortsEachLane()
{
    const auto lanes = qcp::intervals::groupByLane(columns({5, 1, 3}, {6, 2, 9}, {0, 1, 0}), 2);
    QCOMPARE(lanes.size(), std::size_t { 2 });
    QVERIFY(lanes[0].rows == (std::vector<qsizetype> { 2, 0 }));
    QCOMPARE(lanes[0].maxDuration, 6.0);
    QVERIFY(lanes[1].rows == (std::vector<qsizetype> { 1 }));
}

void TestIntervals::visibleRowsIncludesLongBarsStartingBeforeRange()
{
    const auto lanes = qcp::intervals::groupByLane(columns({0, 40, 60}, {100, 41, 61}, {0, 0, 0}), 1);
    const auto [b, e] = qcp::intervals::candidateRange(lanes[0], 50, 55);
    QCOMPARE(b, 0);
    QCOMPARE(e, 2); // rows 0 (long) and 1 (ends before 50, filtered by the caller)
}

void TestIntervals::pixelBarsAreAtLeastOnePixelWide()
{
    const auto bar = qcp::intervals::toPixelBar(10.2, 10.2, 0, 14, 3, 7);
    QVERIFY(bar.instant);
    QVERIFY(bar.x1 - bar.x0 >= 1.0);
    const auto reversed = qcp::intervals::toPixelBar(30, 20, 0, 14, 3, 7);
    QCOMPARE(reversed.x0, 20.0);
    QVERIFY(!reversed.instant);
}

void TestIntervals::overlappingSameCategoryBarsMerge()
{
    using namespace qcp::intervals;
    std::vector<PixelBar> bars;
    appendMerged(bars, toPixelBar(0, 10, 0, 14, 1, 0));
    appendMerged(bars, toPixelBar(9, 20, 0, 14, 1, 1));
    appendMerged(bars, toPixelBar(19, 30, 0, 14, 2, 2));
    QCOMPARE(bars.size(), std::size_t { 2 });
    QCOMPARE(bars[0].x1, 20.0);
    QCOMPARE(bars[0].row, -1);
    QCOMPARE(bars[1].category, 2);
}

// Same text on both sides: the merged bar can still show it.
void TestIntervals::mergedBarsWithTheSameLabelKeepIt()
{
    using namespace qcp::intervals;
    std::vector<PixelBar> bars;
    appendMerged(bars, toPixelBar(0, 10, 0, 14, 1, 0));
    appendMerged(bars, toPixelBar(9, 20, 0, 14, 1, 1), true);
    QCOMPARE(bars.size(), std::size_t { 1 });
    QCOMPARE(bars[0].row, 0);
    appendMerged(bars, toPixelBar(19, 30, 0, 14, 1, 2), false);
    QCOMPARE(bars[0].row, -1);
}

void TestIntervals::quadIsTwoTriangles()
{
    std::vector<float> out;
    qcp::intervals::appendQuad(out, QRectF(0, 0, 10, 5), { 1, 0, 0, 1 });
    QCOMPARE(out.size(), std::size_t { 36 });
    QCOMPARE(out[0], 0.0f);
    QCOMPARE(out[2], 1.0f); // colour follows position
}

void TestIntervals::millionIntervalsScanQuickly()
{
    const int n = 1'000'000;
    std::vector<double> start(n), stop(n);
    std::vector<int> lane(n);
    for (int i = 0; i < n; ++i)
    {
        start[i] = i;
        stop[i] = i + 0.5;
        lane[i] = i % 20;
    }
    const auto lanes = qcp::intervals::groupByLane(columns(start, stop, lane), 20);
    QElapsedTimer timer;
    timer.start();
    std::vector<qcp::intervals::PixelBar> bars;
    for (const auto& rows : lanes)
    {
        const auto [b, e] = qcp::intervals::candidateRange(rows, 0, n);
        for (int i = b; i < e; ++i)
        {
            const int row = rows.rows[i];
            const double px = start[row] * 1000.0 / n;
            qcp::intervals::appendMerged(
                bars, qcp::intervals::toPixelBar(px, stop[row] * 1000.0 / n, 0, 14, 0, row));
        }
    }
    // Budget sized for virtualized CI runners (~3x slower than a desktop); a quadratic scan
    // of 10^6 rows would still take minutes.
    QVERIFY2(timer.elapsed() < 500, qPrintable(QString::number(timer.elapsed())));
    QVERIFY(bars.size() <= 20 * 1001);
}

namespace {
QCPIntervals* twoBars(QCustomPlot* plot, QCPLaneLayout* layout)
{
    auto* iv = plot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(layout)).get();
    auto c = columns({10, 60}, {40, 90}, { layout->laneIndex("A"), layout->laneIndex("B") });
    c.category = { 0, 1 };
    iv->setData(std::move(c));
    iv->setCategoryColors({ Qt::red, Qt::blue });
    plot->xAxis->setRange(0, 100);
    return iv;
}

QColor pixelAt(const QImage& image, QCustomPlot* plot, double key, double laneCentreFromTop)
{
    const double dpr = image.devicePixelRatio();
    const QRect rect = plot->axisRect()->rect();
    return image.pixelColor(qRound(plot->xAxis->coordToPixel(key) * dpr),
                            qRound((rect.top() + laneCentreFromTop) * dpr));
}

bool showWithRhi(QCustomPlot* plot)
{
    plot->show();
    if (!QTest::qWaitForWindowExposed(plot))
        return false;
    QCoreApplication::processEvents();
    return plot->rhi() != nullptr;
}

// Centred in a bar spanning the axis rect, it covers the middle half whatever the platform font.
QString labelSpanningHalfTheAxisRect(QCustomPlot* plot)
{
    const double advance = QFontMetricsF(plot->font()).horizontalAdvance(QLatin1Char('W'));
    return QString(qMax(1, int(plot->axisRect()->width() / 2.0 / advance)), QLatin1Char('W'));
}

bool isRedish(const QColor& c) { return c.red() > 150 && c.green() < 120 && c.blue() < 120; }
bool isBlueish(const QColor& c) { return c.blue() > 150 && c.red() < 120 && c.green() < 120; }

void press(QWidget* w, QPoint pos, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QMouseEvent e(QEvent::MouseButtonPress, pos, w->mapToGlobal(pos), Qt::LeftButton,
                  Qt::LeftButton, mods);
    QApplication::sendEvent(w, &e);
}

void moveTo(QWidget* w, QPoint pos, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QMouseEvent e(QEvent::MouseMove, pos, w->mapToGlobal(pos), Qt::NoButton, Qt::LeftButton, mods);
    QApplication::sendEvent(w, &e);
}

void release(QWidget* w, QPoint pos, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QMouseEvent e(QEvent::MouseButtonRelease, pos, w->mapToGlobal(pos), Qt::LeftButton,
                  Qt::NoButton, mods);
    QApplication::sendEvent(w, &e);
}

void click(QWidget* w, QPoint pos, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    press(w, pos, mods);
    release(w, pos, mods);
}

//! Bars [10,40] on lane A and [60,90] on lane B, x range [0,100], laid out.
QCPIntervals* laidOutTwoBars(QCustomPlot* plot, QCPLaneLayout* layout)
{
    auto* iv = twoBars(plot, layout);
    plot->setInteractions(QCP::iSelectPlottables | QCP::iMultiSelect);
    plot->replot();
    return iv;
}
} // namespace

void TestIntervals::setDataRejectsInvalidColumns()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, iv->setData(columns({2}, {1}, {0})));
    QCOMPARE(iv->rowCount(), 0);
}

void TestIntervals::emptyDataDrawsNothing()
{
    QCPLaneLayout layout;
    QVERIFY(mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get());
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull()); // must not crash
}

void TestIntervals::barsAreDrawnOnTheirLanes()
{
    QCPLaneLayout layout;
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    twoBars(mPlot, &layout);
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const double laneA = layout.lanePixelHeight(mPlot->axisRect()->rect()) / 2;
    const double laneB = laneA * 3;
    QVERIFY(isRedish(pixelAt(image, mPlot, 25, laneA)));    // inside bar 0
    QVERIFY(isBlueish(pixelAt(image, mPlot, 75, laneB)));   // inside bar 1
    QVERIFY(!isRedish(pixelAt(image, mPlot, 75, laneA)));   // lane A, no bar
}

void TestIntervals::keyRangeSpansAllIntervals()
{
    QCPLaneLayout layout;
    auto* iv = twoBars(mPlot, &layout);
    bool found = false;
    const QCPRange r = iv->getKeyRange(found);
    QVERIFY(found);
    QCOMPARE(r.lower, 10.0);
    QCOMPARE(r.upper, 90.0);
    const QCPRange valueRange = iv->getValueRange(found);
    QVERIFY(valueRange == QCPRange());
    QVERIFY(!found); // never drives the value axis
}

void TestIntervals::categoryColorFallsBackBeyondTheTable()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setCategoryColors({ Qt::red });
    QCOMPARE(iv->categoryColor(0), QColor(Qt::red));
    QVERIFY(iv->categoryColor(1).isValid());
    QVERIFY(iv->categoryColor(1) != iv->categoryColor(2));
}

void TestIntervals::barsRebuildOnlyWhenTheViewChanges()
{
    QCPLaneLayout layout;
    auto* iv = twoBars(mPlot, &layout);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    const auto builds = iv->buildCount();
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(iv->buildCount(), builds);
    mPlot->xAxis->setRange(5, 105);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(iv->buildCount(), builds + 1);
    layout.setLaneHeight(20);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(iv->buildCount(), builds + 2);
}

void TestIntervals::stripPlacementIsTranslucent()
{
    QCPLaneLayout layout; // Placement::Strip by default
    twoBars(mPlot, &layout);
    const QColor c = pixelAt(mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage(), mPlot, 25, 7);
    QVERIFY2(c.red() > 150 && c.green() > 40, qPrintable(c.name())); // red blended with white
}

void TestIntervals::labelIsDrawnOnlyWhenItFits()
{
    QCPLaneLayout layout;
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    layout.setLaneHeight(20);
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    auto c = columns({ 0, 99.5 }, { 60, 99.6 }, { layout.laneIndex("A"), 0 });
    c.labels = QStringList { "wide label", "narrow label" };
    iv->setData(std::move(c));
    iv->setCategoryColors({ Qt::white });
    mPlot->xAxis->setRange(0, 100);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(iv->mLabelRects.size(), std::size_t { 1 });
    QCOMPARE(iv->mLabelRects[0].row, 0);
}

void TestIntervals::stripDrawsLaneNamesOnce()
{
    QCPLaneLayout layout;
    auto* first = twoBars(mPlot, &layout);
    auto* second = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    QVERIFY(first->drawsLaneNames());
    QVERIFY(!second->drawsLaneNames());
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    QVERIFY(!first->drawsLaneNames());
}

void TestIntervals::barsAndLabelsShowOnTheGpu()
{
    mPlot->show();
    if (!QTest::qWaitForWindowExposed(mPlot))
        QSKIP("window not exposed in this environment");
    QCoreApplication::processEvents();
    if (!mPlot->rhi())
        QSKIP("no QRhi available in this environment");
    QCPLaneLayout layout;
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    layout.setLaneHeight(24);
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setCategoryColors({ Qt::red });
    mPlot->xAxis->setRange(0, 100);
    mPlot->replot();
    auto c = columns({ 0 }, { 100 }, { layout.laneIndex("A") });
    c.labels = QStringList { labelSpanningHalfTheAxisRect(mPlot) };
    iv->setData(std::move(c));
    mPlot->replot();
    const QImage frame = mPlot->grabFramebuffer();
    const double laneCentre = layout.lanePixelHeight(mPlot->axisRect()->rect()) / 2;
    QVERIFY(isRedish(pixelAt(frame, mPlot, 5, laneCentre)));
    int nonRed = 0;
    for (double key = 30; key < 70; key += 0.5)
        nonRed += isRedish(pixelAt(frame, mPlot, key, laneCentre)) ? 0 : 1;
    QVERIFY2(nonRed > 5, "label text is hidden under the GPU bars");
}

namespace {
//! A red bar over the whole [0, 100] range with a label covering its middle half, drawn once.
QCPIntervals* drawnLabelledBar(QCustomPlot* plot, QCPLaneLayout* layout)
{
    layout->setPlacement(QCPLaneLayout::Placement::Lanes);
    layout->setLaneHeight(24);
    auto* iv = plot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(layout)).get();
    iv->setCategoryColors({ Qt::red });
    plot->xAxis->setRange(0, 100);
    plot->replot();
    auto c = columns({ 0 }, { 100 }, { layout->laneIndex("A") });
    c.labels = QStringList { labelSpanningHalfTheAxisRect(plot) };
    iv->setData(std::move(c));
    plot->replot();
    return iv;
}

int nonRedBetween(const QImage& frame, QCustomPlot* plot, double from, double to, double fromTop)
{
    int n = 0;
    for (double key = from; key < to; key += 0.5)
        n += isRedish(pixelAt(frame, plot, key, fromTop)) ? 0 : 1;
    return n;
}
} // namespace

void TestIntervals::labelsFollowAPanOnTheGpu()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    QCPLaneLayout layout;
    drawnLabelledBar(mPlot, &layout);
    const double laneCentre = layout.lanePixelHeight(mPlot->axisRect()->rect()) / 2;
    QVERIFY(nonRedBetween(mPlot->grabFramebuffer(), mPlot, 30, 70, laneCentre) > 5);

    // The label covers keys 25..75. A stale overlay would leave its text where keys 65..115
    // now are; drawn again, it is centred in the bar's visible part (keys 40..100), about
    // keys 45..95, so text shows up in 46..62 only if the labels were redrawn.
    mPlot->xAxis->setRange(40, 140);
    mPlot->replot();
    QVERIFY(nonRedBetween(mPlot->grabFramebuffer(), mPlot, 46, 62, laneCentre) > 5);
}

void TestIntervals::selectionOutlineShowsOnTheGpu()
{
    if (!showWithRhi(mPlot))
        QSKIP("no QRhi available in this environment");
    QCPLaneLayout layout;
    auto* iv = drawnLabelledBar(mPlot, &layout);
    QCOMPARE(nonRedBetween(mPlot->grabFramebuffer(), mPlot, 5, 20, 1.5), 0);

    iv->setSelectedRows({ 0 });
    mPlot->replot();
    QVERIFY2(nonRedBetween(mPlot->grabFramebuffer(), mPlot, 5, 20, 1.5) > 5,
             "the selection outline was not drawn");
}

void TestIntervals::mergedBarsGetNoLabel()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    auto c = columns({ 0, 20 }, { 30, 50 }, { layout.laneIndex("A"), layout.laneIndex("A") });
    c.labels = QStringList { "a", "b" };
    iv->setData(std::move(c));
    iv->setCategoryColors({ Qt::red });
    mPlot->xAxis->setRange(0, 100);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(iv->mLabelRects.empty());
}

void TestIntervals::labelLayerFollowsThePlottablesLayer()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    QVERIFY(mPlot->addLayer(QStringLiteral("custom")));
    iv->setLayer(QStringLiteral("custom"));
    QCOMPARE(iv->labelLayer(), mPlot->layer(QStringLiteral("custom.intervals-labels")));
}

namespace {
//! The intervals of the reference images (test-reference-m4e): six bars, two lanes.
qcp::intervals::Columns intervalColumns(QCPLaneLayout& layout)
{
    qcp::intervals::Columns c;
    const int laneA = layout.laneIndex(QStringLiteral("A"));
    const int laneB = layout.laneIndex(QStringLiteral("B"));
    c.start = { 0.2, 1.0, 2.1, 3.0, 4.2, 5.0 };
    c.stop = { 0.8, 1.7, 2.6, 3.9, 4.9, 5.8 };
    c.lane = { laneA, laneB, laneA, laneB, laneA, laneB };
    c.category.assign(c.start.size(), 0);
    c.ids.resize(c.start.size());
    std::iota(c.ids.begin(), c.ids.end(), qint64(101));
    return c;
}

void checkReference(const QImage& image, const QString& name)
{
    QString why;
    QVERIFY2(qcp::test::matchesReference(image, QStringLiteral("test-reference-m4e"), name, &why),
             qPrintable(QStringLiteral("%1: %2").arg(name, why)));
}

//! The non-red pixels of a bar's middle: the label text, or nothing when there is no label.
int labelPixels(const QImage& image, QCustomPlot* plot, double laneCentreFromTop)
{
    int n = 0;
    for (double key = 30; key < 70; key += 0.5)
        n += isRedish(pixelAt(image, plot, key, laneCentreFromTop)) ? 0 : 1;
    return n;
}
} // namespace

void TestIntervals::recordedIntervalsMatchTheirReferences_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("lanes");
    QTest::addColumn<bool>("selected");
    QTest::addColumn<bool>("legend");
    QTest::newRow("plain") << QStringLiteral("intervals-plain.png") << false << false << false;
    QTest::newRow("lanes") << QStringLiteral("intervals-lanes.png") << true << false << false;
    QTest::newRow("selected") << QStringLiteral("intervals-selected.png") << false << true << false;
    QTest::newRow("legend") << QStringLiteral("intervals-legend.png") << false << false << true;
}

void TestIntervals::recordedIntervalsMatchTheirReferences()
{
    QFETCH(QString, name);
    QFETCH(bool, lanes);
    QFETCH(bool, selected);
    QFETCH(bool, legend);
    QCustomPlot plot;
    plot.resize(400, 300);
    QFont font = qcp::test::referenceFont();
    font.setPixelSize(10);
    plot.setFont(font);
    for (QCPAxis* axis : plot.axisRect()->axes())
    {
        axis->setTickLabelFont(font);
        axis->setLabelFont(font);
    }
    QCPLaneLayout layout;
    if (lanes)
        layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    plot.xAxis->setRange(0, 6);
    plot.yAxis->setRange(-0.5, 2.5);
    auto* intervals = plot.add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    intervals->setData(intervalColumns(layout));
    intervals->setCategoryNames(QStringList { QStringLiteral("A") });
    intervals->setCategoryColors(QVector<QColor> { QColor(70, 130, 200) });
    if (selected)
        intervals->setSelectedRows(QVector<qsizetype> { 1, 2 });
    if (legend)
    {
        plot.legend->setVisible(true);
        // The plottable joined the legend as it was made; a second row is refused.
        intervals->addToLegend();
        QCOMPARE(plot.legend->itemCount(), 1);
    }
    plot.replot();
    QVERIFY2(Internals::recordedCommandCount(intervals->mCore) > 0, "the intervals recorded nothing");
    checkReference(plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32), name);
}

void TestIntervals::aPannedIntervalStaysCorrect()
{
    QCPLaneLayout layout;
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    layout.setLaneHeight(24);
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setData(columns({ 10, 150 }, { 40, 190 }, { layout.laneIndex("A"), layout.laneIndex("A") }));
    iv->setCategoryColors({ Qt::red });
    mPlot->xAxis->setRange(0, 100);
    mPlot->yAxis->setRange(-0.5, 0.5);
    const double centre = layout.lanePixelHeight(mPlot->axisRect()->rect()) / 2;
    const int rowY = qRound(mPlot->axisRect()->rect().top() + centre);
    const int oldX = qRound(mPlot->xAxis->coordToPixel(25));
    const QImage before = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QVERIFY2(Internals::recordedCommandCount(iv->mCore) > 0, "the intervals recorded nothing");
    QVERIFY2(isRedish(pixelAt(before, mPlot, 25, centre)), "the visible bar was not drawn");
    const int recordings = iv->mCore.recordingCount();

    // The bars are pixels: a pan remakes the recording, and the bar that was out of view comes in.
    mPlot->xAxis->setRange(100, 300);
    const QImage after = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QCOMPARE(iv->mCore.recordingCount(), recordings + 1);
    const double dpr = after.devicePixelRatio();
    QVERIFY2(!isRedish(after.pixelColor(qRound(oldX * dpr), qRound(rowY * dpr))),
             "a stale recording kept the bar at its old pixels");
    QVERIFY2(isRedish(pixelAt(after, mPlot, 170, centre)),
             "the bar that came into view was not drawn");
}

void TestIntervals::labelsStayAboveTheBars()
{
    QCPLaneLayout layout;
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    layout.setLaneHeight(24);
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setCategoryColors({ Qt::red });
    mPlot->xAxis->setRange(0, 100);
    mPlot->replot();
    auto c = columns({ 0 }, { 100 }, { layout.laneIndex("A") });
    c.labels = QStringList { labelSpanningHalfTheAxisRect(mPlot) };
    iv->setData(std::move(c));
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const double centre = layout.lanePixelHeight(mPlot->axisRect()->rect()) / 2;
    QVERIFY(isRedish(pixelAt(image, mPlot, 5, centre)));
    QVERIFY2(labelPixels(image, mPlot, centre) > 5, "the label is under the bars");
}

namespace {
//! The rows of \a area holding a dark (text) pixel: the height of the text drawn there.
int darkRows(const QImage& image, const QRect& area)
{
    int rows = 0;
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
            if (image.pixelColor(x, y).lightness() < 100)
            {
                ++rows;
                break;
            }
    return rows;
}

//! The columns of \a area holding a dark (text) pixel: the width of the text drawn there.
int darkColumns(const QImage& image, const QRect& area)
{
    return darkRows(image.transformed(QTransform().rotate(90)),
                    QRect(image.height() - 1 - area.bottom(), area.left(), area.height(), area.width()));
}
} // namespace

// The labels are measured with the plot's font, so they are drawn with it too: drawn with the
// painter's leftover font, they took the application's size instead.
void TestIntervals::labelsAndLaneNamesUseThePlotFont()
{
    QFont font = mPlot->font();
    font.setPixelSize(24);
    mPlot->setFont(font);
    const int capHeight = qRound(QFontMetricsF(font).capHeight());
    mPlot->xAxis->setRange(0, 100);
    mPlot->xAxis->setVisible(false); // no tick marks inside the measured areas
    mPlot->yAxis->setVisible(false);

    QCPLaneLayout lanes;
    lanes.setPlacement(QCPLaneLayout::Placement::Lanes);
    lanes.setLaneHeight(40);
    auto* labelled = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&lanes)).get();
    labelled->setCategoryColors({ Qt::red });
    mPlot->replot();
    auto c = columns({ 0 }, { 100 }, { lanes.laneIndex("A") });
    c.labels = QStringList { QStringLiteral("WW") };
    labelled->setData(std::move(c));
    const QRect rect = mPlot->axisRect()->rect();
    const int laneHeight = qRound(lanes.lanePixelHeight(rect));
    const QImage withLabel = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const int label = darkRows(withLabel, QRect(rect.left() + 2, rect.top() + 1, rect.width() - 4,
                                                laneHeight - 2));
    QVERIFY2(label >= capHeight - 2,
             qPrintable(QStringLiteral("label %1 rows high, cap height %2").arg(label).arg(capHeight)));
    delete labelled;

    // A strip's lane is thinner than the font: the name's top is clipped, its width is not.
    QCPLaneLayout strip; // Placement::Strip: the lane names are drawn at the left edge
    auto* named = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&strip)).get();
    named->setData(columns({ 60 }, { 90 }, { strip.laneIndex("A") }));
    const QImage withName = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const int name = darkColumns(withName, QRect(rect.left() + 2, rect.top() + 1, 60, rect.height() - 2));
    const int width = QFontMetrics(font).boundingRect(QLatin1Char('A')).width();
    QVERIFY2(name >= width - 2,
             qPrintable(QStringLiteral("lane name %1 columns wide, glyph %2").arg(name).arg(width)));
}

void TestIntervals::aDataChangeRedrawsTheLabels()
{
    QCPLaneLayout layout;
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    layout.setLaneHeight(24);
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setCategoryColors({ Qt::red });
    mPlot->xAxis->setRange(0, 100);
    mPlot->replot(); // lay the axes out before measuring a label that must fit
    auto c = columns({ 0 }, { 100 }, { layout.laneIndex("A") });
    c.labels = QStringList { labelSpanningHalfTheAxisRect(mPlot) };
    iv->setData(std::move(c));
    const double centre = layout.lanePixelHeight(mPlot->axisRect()->rect()) / 2;
    QVERIFY(labelPixels(mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage(), mPlot, centre) > 5);

    // The labels live on a layer of their own: new data must repaint it too.
    auto again = columns({ 0 }, { 100 }, { layout.laneIndex("A") });
    again.labels = QStringList { QString() };
    iv->setData(std::move(again));
    QCOMPARE(labelPixels(mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage(), mPlot, centre), 0);
}

void TestIntervals::pixelOfIsEmptyWhenItCannotKnow()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    QVERIFY(iv->pixelOf(25, 7) == std::nullopt);
    iv->setKeyAxis({});
    QVERIFY(iv->pixelOf(25, 0) == std::nullopt);
}

void TestIntervals::hitTestOnEmptyPlottable()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    mPlot->replot();
    QCOMPARE(iv->hitTest(QPointF(100, 100)).part, QCPIntervals::HitPart::None);
}

void TestIntervals::hitTestFindsBodyAndEdges()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    const QPointF body = *iv->pixelOf(25, 0);
    QCOMPARE(iv->hitTest(body).part, QCPIntervals::HitPart::Body);
    QCOMPARE(iv->hitTest(body).row, 0);
    QCOMPARE(iv->hitTest(*iv->pixelOf(10, 0) + QPointF(2, 0)).part, QCPIntervals::HitPart::LeftEdge);
    QCOMPARE(iv->hitTest(*iv->pixelOf(40, 0) - QPointF(2, 0)).part, QCPIntervals::HitPart::RightEdge);
    QCOMPARE(iv->hitTest(*iv->pixelOf(50, 0)).part, QCPIntervals::HitPart::Empty);
    QCOMPARE(iv->hitTest(*iv->pixelOf(50, 0)).lane, 0);
}

// A bar shrunk to a few pixels has no room for edge zones inside it: they sit just outside its
// ends, so it can still be resized; a press inside moves it.
void TestIntervals::narrowBarResizesFromJustOutside()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setData(columns({ 50 }, { 50.5 }, { layout.laneIndex("A") }));
    mPlot->xAxis->setRange(0, 100);
    mPlot->replot();
    const QRectF bar = iv->barRect(0);
    const double y = bar.center().y();
    QCOMPARE(iv->hitTest(bar.center()).part, QCPIntervals::HitPart::Body);
    QCOMPARE(iv->hitTest(QPointF(bar.left() - 2, y)).part, QCPIntervals::HitPart::LeftEdge);
    QCOMPARE(iv->hitTest(QPointF(bar.right() + 2, y)).part, QCPIntervals::HitPart::RightEdge);
}

void TestIntervals::instantEventHasOnlyBody()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setData(columns({ 50 }, { 50 }, { layout.laneIndex("A") }));
    mPlot->xAxis->setRange(0, 100);
    mPlot->replot();
    const QRectF bar = iv->barRect(0);
    QCOMPARE(iv->hitTest(QPointF(bar.left() - 2, bar.center().y())).part, QCPIntervals::HitPart::Body);
    QCOMPARE(iv->hitTest(QPointF(bar.right() + 2, bar.center().y())).part, QCPIntervals::HitPart::Body);
}

void TestIntervals::hiddenLaneIsNotHit()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    const QPointF onB = *iv->pixelOf(75, 1);
    layout.setDisplayOrder({ "A" });
    mPlot->replot();
    QVERIFY(iv->hitTest(onB).row != 1);
}

void TestIntervals::clickSelectsAndCtrlClickToggles()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    click(mPlot, iv->pixelOf(25, 0)->toPoint());
    QCOMPARE(iv->selectedRows(), QVector<qsizetype>({ 0 }));
    click(mPlot, iv->pixelOf(75, 1)->toPoint(), Qt::ControlModifier);
    QCOMPARE(iv->selectedRows(), QVector<qsizetype>({ 0, 1 }));
    click(mPlot, iv->pixelOf(25, 0)->toPoint(), Qt::ControlModifier);
    QCOMPARE(iv->selectedRows(), QVector<qsizetype>({ 1 }));
    QCOMPARE(iv->selectedIds(), QVector<qint64>({ 101 }));
}

void TestIntervals::clickOnEmptyLaneClearsSelection()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    iv->setSelectedRows({ 0, 1 });
    click(mPlot, iv->pixelOf(50, 0)->toPoint());
    QVERIFY(iv->selectedRows().isEmpty());
}

void TestIntervals::shiftDragSelectsRowsInTheRect()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    const QPoint from = iv->pixelOf(5, 0)->toPoint();
    const QPoint to = iv->pixelOf(95, 1)->toPoint();
    press(mPlot, from, Qt::ShiftModifier);
    moveTo(mPlot, to, Qt::ShiftModifier);
    release(mPlot, to, Qt::ShiftModifier);
    QCOMPARE(iv->selectedRows(), QVector<qsizetype>({ 0, 1 }));
}

void TestIntervals::selectTestRectFindsRows()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    const QRectF rect(*iv->pixelOf(0, 1) - QPointF(0, 3), *iv->pixelOf(100, 1) + QPointF(0, 3));
    const QCPDataSelection sel = iv->selectTestRect(rect, false);
    QCOMPARE(sel, QCPDataSelection(QCPDataRange(1, 2)));
}

void TestIntervals::moveShiftsBothEdges()
{
    using namespace qcp::intervals;
    const auto edits = applyDrag({ { 3, 10, 40, 0 } }, DragKind::Move, 5, 0, { 0 });
    QCOMPARE(edits.size(), std::size_t { 1 });
    QCOMPARE(edits[0].row, 3);
    QCOMPARE(edits[0].start, 15.0);
    QCOMPARE(edits[0].stop, 45.0);
}

void TestIntervals::resizeNeverCrossesTheOtherEdge()
{
    using namespace qcp::intervals;
    QCOMPARE(applyDrag({ { 0, 10, 40, 0 } }, DragKind::ResizeLeft, 50, 0, { 0 })[0].start, 40.0);
    QCOMPARE(applyDrag({ { 0, 10, 40, 0 } }, DragKind::ResizeRight, -50, 0, { 0 })[0].stop, 10.0);
    QCOMPARE(applyDrag({ { 0, 10, 40, 0 } }, DragKind::ResizeRight, 5, 0, { 0 })[0].start, 10.0);
}

void TestIntervals::laneDeltaClampsAtEdges()
{
    using qcp::intervals::shiftLane;
    QCOMPARE(shiftLane(0, -1, { 0, 1, 2 }), 0);
    QCOMPARE(shiftLane(2, 5, { 0, 1, 2 }), 2);
    QCOMPARE(shiftLane(1, 1, { 0, 1, 2 }), 2);
}

void TestIntervals::laneDeltaSkipsHiddenLanes()
{
    using qcp::intervals::shiftLane;
    QCOMPARE(shiftLane(0, 1, { 0, 2 }), 2);
    QCOMPARE(shiftLane(1, 1, { 0, 2 }), 1); // hidden lane: stays
}

void TestIntervals::snapToStepAlignsTheEdge()
{
    QCOMPARE(qcp::intervals::snapToStep(12, 5, 10), 8.0);
    QCOMPARE(qcp::intervals::snapToStep(12, 5, 0), 5.0);
}

void TestIntervals::snapToEdgesLandsOnTheClosestCandidate()
{
    using qcp::intervals::snapToEdges;
    QCOMPARE(snapToEdges({ 10, 40 }, 4.5, { 45.5, 100 }, 2), 5.5);
    QCOMPARE(snapToEdges({ 10, 40 }, 4.5, { 50, 100 }, 2), 4.5);
    QCOMPARE(snapToEdges({ 10 }, 0, {}, 2), 0.0);
}

namespace {
constexpr double keyTolerance = 0.6; // ~2 px at 100 keys over ~350 px

QCPIntervals* editableTwoBars(QCustomPlot* plot, QCPLaneLayout* layout,
                              QCPIntervals::EditModes modes)
{
    auto* iv = laidOutTwoBars(plot, layout);
    iv->setEditable(true);
    iv->setEditModes(modes);
    return iv;
}

void drag(QCustomPlot* plot, QPointF from, QPointF to)
{
    press(plot, from.toPoint());
    moveTo(plot, to.toPoint());
    release(plot, to.toPoint());
}

//! Bars on a vertical key axis: the y axis runs the keys, the x axis carries lanes side by side.
QCPIntervals* verticalBars(QCustomPlot* plot, QCPLaneLayout* layout,
                           QCPIntervals::EditModes modes = {})
{
    layout->setPlacement(QCPLaneLayout::Placement::Lanes);
    auto* iv = plot->axisRect()
                   ->add<QCPIntervals>(plot->yAxis, plot->xAxis, QCPHandle<QCPLaneLayout>(layout))
                   .get();
    auto c = columns({ 10, 60 }, { 40, 90 },
                     { layout->laneIndex("A"), layout->laneIndex("B") });
    c.category[1] = 1;
    iv->setData(std::move(c));
    iv->setCategoryColors({ Qt::red, Qt::blue });
    plot->yAxis->setRange(0, 100);
    plot->xAxis->setRange(0, 100);
    plot->resize(400, 300);
    iv->setEditable(modes != QCPIntervals::EditModes { });
    iv->setEditModes(modes);
    plot->replot();
    return iv;
}
} // namespace

void TestIntervals::dragBodyEmitsOnceOnReleaseAndLeavesDataAlone()
{
    qRegisterMetaType<QVector<QCPIntervalEdit>>();
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    press(mPlot, iv->pixelOf(25, 0)->toPoint());
    moveTo(mPlot, iv->pixelOf(35, 0)->toPoint());
    QCOMPARE(spy.count(), 0);
    release(mPlot, iv->pixelOf(35, 0)->toPoint());
    QCOMPARE(spy.count(), 1);
    const auto edits = spy.at(0).at(0).value<QVector<QCPIntervalEdit>>();
    QCOMPARE(edits.size(), 1);
    QCOMPARE(edits[0].id, qint64 { 100 });
    QVERIFY(qAbs(edits[0].start - 20) < keyTolerance);
    QVERIFY(qAbs(edits[0].stop - 50) < keyTolerance);
    QCOMPARE(iv->columns().start[0], 10.0);
}

void TestIntervals::clickWithoutMovingEmitsNothing()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    click(mPlot, iv->pixelOf(25, 0)->toPoint());
    QCOMPARE(spy.count(), 0);
    QCOMPARE(iv->selectedRows(), QVector<qsizetype>({ 0 }));
}

void TestIntervals::dragRightEdgeResizes()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Resize);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(40, 0) - QPointF(2, 0), *iv->pixelOf(50, 0) - QPointF(2, 0));
    const auto e = spy.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0];
    QCOMPARE(e.start, 10.0);
    QVERIFY(qAbs(e.stop - 50) < keyTolerance);
}

void TestIntervals::verticalDragChangesLaneOnlyWhenAllowed()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(25, 0), *iv->pixelOf(25, 1));
    QCOMPARE(spy.count(), 0); // moved (vertically) but lane change is off: nothing changed
    iv->setEditModes(QCPIntervals::EditMode::Move | QCPIntervals::EditMode::ChangeLane);
    drag(mPlot, *iv->pixelOf(25, 0), *iv->pixelOf(25, 1));
    QCOMPARE(spy.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0].lane, 1);
}

void TestIntervals::selectedIntervalsMoveTogether()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    iv->setSelectedRows({ 0, 1 });
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(25, 0), *iv->pixelOf(35, 0));
    const auto edits = spy.at(0).at(0).value<QVector<QCPIntervalEdit>>();
    QCOMPARE(edits.size(), 2);
    QVERIFY(qAbs(edits[1].start - 70) < keyTolerance);
}

void TestIntervals::dragOnEmptyLaneCreates()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Create);
    QSignalSpy spy(iv, &QCPIntervals::intervalCreated);
    drag(mPlot, *iv->pixelOf(55, 0), *iv->pixelOf(45, 0));
    QCOMPARE(spy.count(), 1);
    QVERIFY(qAbs(spy.at(0).at(0).toDouble() - 45) < keyTolerance);
    QVERIFY(qAbs(spy.at(0).at(1).toDouble() - 55) < keyTolerance);
    QCOMPARE(spy.at(0).at(2).toInt(), 0);
}

void TestIntervals::notEditableIgnoresDrags()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(25, 0), *iv->pixelOf(35, 0));
    QCOMPARE(spy.count(), 0);
    QVERIFY(!iv->gestureActive());
}

// External times (orbit events) are the only candidates: the neighbour's edge at 60 is ignored.
void TestIntervals::snapToTimesLandsExactly()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    iv->setSnapTimes({ 62.0, 5.0 });
    QCOMPARE(iv->snapMode(), QCPIntervals::SnapMode::Times);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(25, 0), *iv->pixelOf(46, 0)); // stop 40 -> ~61
    QCOMPARE(spy.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0].stop, 62.0);
}

void TestIntervals::snapToEdgesLandsExactly()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    iv->setSnap(QCPIntervals::SnapMode::Edges);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(25, 0), *iv->pixelOf(44, 0)); // stop 40 -> ~59, bar 1 starts at 60
    QCOMPARE(spy.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0].stop, 60.0);
}

void TestIntervals::snapToStepLandsOnMultiples()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    iv->setSnap(QCPIntervals::SnapMode::Step, 5);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(25, 0), *iv->pixelOf(32.3, 0)); // start 10 -> ~17.3 -> 15
    QCOMPARE(spy.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0].start, 15.0);
}

void TestIntervals::setDataDuringDragCancelsGesture()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    press(mPlot, iv->pixelOf(25, 0)->toPoint());
    moveTo(mPlot, iv->pixelOf(35, 0)->toPoint());
    iv->setData(columns({ 0 }, { 1 }, { 0 }));
    release(mPlot, iv->pixelOf(35, 0)->toPoint());
    QCOMPARE(spy.count(), 0);
    QVERIFY(!iv->gestureActive());
}

void TestIntervals::cursorFollowsThePart()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout,
                               QCPIntervals::EditMode::Move | QCPIntervals::EditMode::Resize | QCPIntervals::EditMode::Create);
    QVERIFY(iv->hoverCursor(*iv->pixelOf(25, 0), Qt::NoModifier) == Qt::SizeAllCursor);
    QVERIFY(iv->hoverCursor(*iv->pixelOf(10, 0) + QPointF(2, 0), Qt::NoModifier) == Qt::SizeHorCursor);
    QVERIFY(iv->hoverCursor(*iv->pixelOf(50, 0), Qt::NoModifier) == Qt::CrossCursor);
    iv->setEditable(false);
    QVERIFY(!iv->hoverCursor(*iv->pixelOf(25, 0), Qt::NoModifier));
}

namespace {
void key(QWidget* w, Qt::Key k)
{
    QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
}
} // namespace

void TestIntervals::deleteKeyRequestsTheSelectedIds()
{
    qRegisterMetaType<QVector<qint64>>();
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Delete);
    iv->setSelectedRows({ 1 });
    QSignalSpy spy(iv, &QCPIntervals::deleteRequested);
    key(mPlot, Qt::Key_Delete);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).value<QVector<qint64>>(), QVector<qint64>({ 101 }));
}

void TestIntervals::arrowsNudgeBySnapStepOrOnePixel()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    iv->setSelectedRows({ 0 });
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    iv->setSnap(QCPIntervals::SnapMode::Step, 5);
    key(mPlot, Qt::Key_Right);
    QCOMPARE(spy.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0].start, 15.0);
    iv->setSnap(QCPIntervals::SnapMode::None);
    key(mPlot, Qt::Key_Left);
    const double start = spy.at(1).at(0).value<QVector<QCPIntervalEdit>>()[0].start;
    QVERIFY(start < 10.0 && start > 9.0);
}

void TestIntervals::upDownChangeLaneWhenAllowed()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::ChangeLane);
    iv->setSelectedRows({ 0 });
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    key(mPlot, Qt::Key_Down);
    QCOMPARE(spy.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0].lane, 1);
    key(mPlot, Qt::Key_Right); // EditMode::Move is off
    QCOMPARE(spy.count(), 1);
}

void TestIntervals::escapeCancelsTheGesture()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    press(mPlot, iv->pixelOf(25, 0)->toPoint());
    moveTo(mPlot, iv->pixelOf(35, 0)->toPoint());
    key(mPlot, Qt::Key_Escape);
    release(mPlot, iv->pixelOf(35, 0)->toPoint());
    QCOMPARE(spy.count(), 0);
}

void TestIntervals::keysFollowThePlottableToAnotherPlot()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    iv->setSelectedRows({ 0 });
    QKeyEvent here(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
    QApplication::sendEvent(mPlot, &here);
    QVERIFY(here.isAccepted()); // a nudge, taken from its own plot

    QCustomPlot other;
    other.resize(400, 300);
    other.show();
    auto moved = other.add(mPlot->take(QCPHandle<QCPIntervals>(iv)));
    QVERIFY(moved);
    other.replot();

    // The keys of the plot it left no longer reach it; the ones of the plot it joined do.
    QKeyEvent stale(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
    QApplication::sendEvent(mPlot, &stale);
    QVERIFY(!stale.isAccepted());
    QKeyEvent fresh(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
    QApplication::sendEvent(&other, &fresh);
    QVERIFY(fresh.isAccepted());
}

// A plottable taken out of a plot and kept aside hears none of its keys any more: its selection
// and edit modes survive the take, but the plot's Delete is for what is still in the plot.
void TestIntervals::aTakenPlottableTakesNoKeysFromThePlotItLeft()
{
    qRegisterMetaType<QVector<qint64>>();
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Delete);
    iv->setSelectedRows({ 1 });
    QSignalSpy taken(iv, &QCPIntervals::deleteRequested);
    auto line = mPlot->add<QCPItemLine>();
    line->setSelected(true);
    QSignalSpy item(line.get(), &QCPItem::deleteRequested);

    auto keep = mPlot->take(QCPHandle<QCPIntervals>(iv));
    QVERIFY(keep != nullptr);
    QVERIFY(iv->selected());

    QKeyEvent del(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
    QApplication::sendEvent(mPlot, &del);
    QCOMPARE(taken.count(), 0);
    QCOMPARE(item.count(), 1);
    QVERIFY(!del.isAccepted());
}

void TestIntervals::keysAreNotConsumedWhenNotEditable()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    iv->setSelectedRows({ 0 });
    QSignalSpy spy(iv, &QCPIntervals::deleteRequested);
    QKeyEvent e(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
    QApplication::sendEvent(mPlot, &e);
    QCOMPARE(spy.count(), 0);
    QVERIFY(!e.isAccepted()); // left to the plot, which leaves it to its parent
}

void TestIntervals::setDataDropsSelectionOfVanishedIds()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    iv->setSelectedRows({ 1 });
    iv->setData(columns({ 10 }, { 40 }, { 0 }));
    QVERIFY(iv->selectedRows().isEmpty());
    QVERIFY(iv->selectedIds().isEmpty());
    mPlot->replot(); // must not read the vanished row
}

void TestIntervals::setDataSelectionFollowsTheId()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    iv->setSelectedRows({ 1 }); // id 101
    auto c = columns({ 60, 10 }, { 90, 40 }, { 1, 0 });
    c.ids = { 101, 100 };
    iv->setData(std::move(c));
    QCOMPARE(iv->selectedRows(), QVector<qsizetype>({ 0 }));
    QCOMPARE(iv->selectedIds(), QVector<qint64>({ 101 }));
}

void TestIntervals::addDataAppendsRowsAndKeepsSelection()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    iv->setSelectedRows({ 1 }); // id 101
    auto more = columns({ 70 }, { 95 }, { 1 });
    more.ids = { 102 };
    more.labels = QStringList { "new" };
    iv->addData(std::move(more));
    QCOMPARE(iv->rowCount(), 3);
    QCOMPARE(iv->columns().start, (std::vector<double> { 10, 60, 70 }));
    QCOMPARE(iv->columns().labels, (QStringList { "", "", "new" }));
    QCOMPARE(iv->selectedIds(), QVector<qint64>({ 101 }));
}

void TestIntervals::addDataRejectsInvalidColumns()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    auto bad = columns({ 5 }, { 2 }, { 0 });
    bool threw = false;
    try
    {
        iv->addData(std::move(bad));
    }
    catch (const std::invalid_argument&)
    {
        threw = true;
    }
    QVERIFY(threw);
    QCOMPARE(iv->rowCount(), 2);
}

void TestIntervals::addDataWithoutIdsNumbersRows()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    auto initial = columns({ 0, 10 }, { 5, 20 }, { 0, 1 });
    initial.ids.clear();
    iv->setData(std::move(initial));
    QCOMPARE(iv->columns().ids, (std::vector<qint64> { 0, 1 }));

    auto more = columns({ 20 }, { 30 }, { 0 });
    more.ids.clear();
    iv->addData(std::move(more));
    QCOMPARE(iv->columns().ids, (std::vector<qint64> { 0, 1, 2 }));
    more = columns({ 40 }, { 50 }, { 1 });
    more.ids.clear();
    iv->addData(std::move(more));
    QCOMPARE(iv->columns().ids, (std::vector<qint64> { 0, 1, 2, 3 }));

    auto explicitIds = columns({ 0, 10 }, { 5, 20 }, { 0, 1 });
    explicitIds.ids = { 5, 9 };
    iv->setData(std::move(explicitIds));
    more = columns({ 20 }, { 30 }, { 0 });
    more.ids.clear();
    iv->addData(std::move(more));
    QCOMPARE(iv->columns().ids, (std::vector<qint64> { 5, 9, 10 }));

    auto negativeIds = columns({ 0, 10 }, { 5, 20 }, { 0, 1 });
    negativeIds.ids = { -5, -2 };
    iv->setData(std::move(negativeIds));
    more = columns({ 20 }, { 30 }, { 0 });
    more.ids.clear();
    iv->addData(std::move(more));
    QCOMPARE(iv->columns().ids, (std::vector<qint64> { -5, -2, 0 }));
}

void TestIntervals::duplicateIdsAreInvalid()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    auto duplicate = columns({ 10, 20 }, { 40, 50 }, { 0, 1 });
    duplicate.ids = { 100, 100 };
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, iv->setData(std::move(duplicate)));
    QCOMPARE(iv->rowCount(), 2);
    QCOMPARE(iv->columns().ids.front(), qint64 { 100 });
    QCOMPARE(iv->columns().ids.back(), qint64 { 101 });

    auto repeated = columns({ 70, 80 }, { 95, 99 }, { 0, 1 });
    repeated.ids = { 102, 102 };
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, iv->addData(std::move(repeated)));
    QCOMPARE(iv->rowCount(), 2);
}

void TestIntervals::addDataIdAlreadyPresentReportsMisuse()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout); // ids 100 and 101
    test_misuse::Scoped misuse;
    auto clashing = columns({ 70, 80 }, { 95, 99 }, { 0, 1 });
    clashing.ids = { 102, 100 };
    iv->addData(std::move(clashing));
    QCOMPARE(iv->rowCount(), 2);
    QCOMPARE(iv->columns().start, (std::vector<double> { 10, 60 }));
    QCOMPARE(iv->columns().ids, (std::vector<qint64> { 100, 101 }));
    QCOMPARE(test_misuse::calls.size(), size_t { 1 });
    const QString what = QString::fromStdString(test_misuse::calls.front().what);
    QVERIFY(what.contains(QStringLiteral("100")));
    QVERIFY(!what.contains(QStringLiteral("102")));
}

void TestIntervals::addDataNumberingPastTheIdLimitReportsMisuse()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    {
        auto nearLimit = columns({ 10 }, { 40 }, { 0 });
        nearLimit.ids = { std::numeric_limits<qint64>::max() - 2 };
        iv->setData(std::move(nearLimit));
        test_misuse::Scoped misuse;
        auto crossing = columns({ 70, 80, 90 }, { 95, 99, 100 }, { 0, 1, 0 });
        crossing.ids.clear();
        iv->addData(std::move(crossing));
        QCOMPARE(iv->rowCount(), 1);
        QCOMPARE(iv->columns().ids,
                 (std::vector<qint64> { std::numeric_limits<qint64>::max() - 2 }));
        QCOMPARE(test_misuse::calls.size(), size_t { 1 });
    }
    {
        auto highest = columns({ 10 }, { 40 }, { 0 });
        highest.ids = { std::numeric_limits<qint64>::max() };
        iv->setData(std::move(highest));
        test_misuse::Scoped misuse;
        auto more = columns({ 70 }, { 95 }, { 0 });
        more.ids.clear();
        iv->addData(std::move(more));
        QCOMPARE(iv->rowCount(), 1);
        QCOMPARE(iv->columns().ids, (std::vector<qint64> { std::numeric_limits<qint64>::max() }));
        QCOMPARE(test_misuse::calls.size(), size_t { 1 });
    }
}

void TestIntervals::verticalLaneNamesHugTheTopEdge()
{
    QCPLaneLayout layout;
    layout.setLaneHeight(24);
    layout.laneIndex(QStringLiteral("long lane name"));
    layout.laneIndex(QStringLiteral("s"));
    mPlot->setBackground(Qt::white);
    mPlot->yAxis->grid()->setVisible(false);
    mPlot->xAxis->grid()->setVisible(false);
    mPlot->yAxis->setTicks(false);
    mPlot->xAxis->setTicks(false);
    auto* iv = mPlot->axisRect()
                   ->add<QCPIntervals>(mPlot->yAxis, mPlot->xAxis,
                                       QCPHandle<QCPLaneLayout>(&layout))
                   .get();
    QVERIFY(iv);
    mPlot->yAxis->setRange(0, 100);
    mPlot->xAxis->setRange(0, 100);
    mPlot->replot();
    const QImage image
        = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    const double dpr = image.devicePixelRatio();
    const QRect rect = mPlot->axisRect()->rect();
    const auto topmostDark = [&](int left, int right)
    {
        for (int y = rect.top() + 4; y < rect.top() + rect.height() / 3; ++y)
            for (int x = left + 6; x < right - 4; ++x)
            {
                const QColor color = image.pixelColor(qRound(x * dpr), qRound(y * dpr));
                if (color.red() < 128 && color.green() < 128 && color.blue() < 128)
                    return y;
            }
        return -1;
    };
    const int longTop = topmostDark(rect.left(), rect.left() + 24);
    const int shortTop = topmostDark(rect.left() + 24, rect.left() + 48);
    QVERIFY2(longTop >= 0, "the long lane name drew no ink in its lane band");
    QVERIFY2(shortTop >= 0, "the short lane name drew no ink in its lane band");
    QVERIFY2(qAbs(longTop - shortTop) <= 3,
             qPrintable(QStringLiteral("lane names hug different ends: %1 and %2")
                            .arg(longTop)
                            .arg(shortTop)));
}

void TestIntervals::removeDataUsesTheRowStart()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    iv->setSelectedRows({ 1 });
    iv->removeDataBefore(20); // start 10 goes, start 60 stays
    QCOMPARE(iv->rowCount(), 1);
    QCOMPARE(iv->columns().start.front(), 60.0);
    QCOMPARE(iv->selectedIds(), QVector<qint64>({ 101 }));
    auto another = columns({ 20 }, { 30 }, { 0 });
    another.ids = { 102 };
    iv->addData(std::move(another));
    iv->removeDataAfter(60);
    QCOMPARE(iv->columns().start.front(), 60.0);
    QCOMPARE(iv->rowCount(), 2);
    iv->addData(columns({ 20 }, { 30 }, { 0 }));
    iv->removeData(60, 60); // both bounds included, start 60 goes
    QCOMPARE(iv->rowCount(), 2);
    QCOMPARE(iv->columns().start.front(), 20.0);
}

void TestIntervals::removeDataWithNaNReportsMisuse()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    test_misuse::Scoped misuse;
    iv->removeDataBefore(std::nan(""));
    iv->removeDataAfter(std::nan(""));
    iv->removeData(std::nan(""), 20);
    QCOMPARE(test_misuse::calls.size(), std::size_t(3));
    QCOMPARE(iv->rowCount(), 2);
}

void TestIntervals::clearDataEmptiesTheTimeline()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    iv->setSelectedRows({ 0 });
    iv->clearData();
    QCOMPARE(iv->rowCount(), 0);
    QVERIFY(iv->selectedIds().isEmpty());
    iv->clearData(); // already empty: quiet
    QCOMPARE(iv->rowCount(), 0);
}

void TestIntervals::removingADraggedRowEndsTheDrag()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    press(mPlot, iv->pixelOf(25, 0)->toPoint());
    moveTo(mPlot, iv->pixelOf(35, 0)->toPoint());
    QVERIFY(iv->gestureActive());
    iv->removeData(10, 40); // removes the row the drag moves
    QVERIFY(!iv->gestureActive());
    release(mPlot, iv->pixelOf(35, 0)->toPoint());
    QCOMPARE(spy.count(), 0);
}

void TestIntervals::removingAnotherRowKeepsTheDragOnItsId()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    press(mPlot, iv->pixelOf(65, 1)->toPoint()); // bar B, row 1, id 101
    moveTo(mPlot, iv->pixelOf(75, 1)->toPoint());
    QVERIFY(iv->gestureActive());
    iv->removeDataBefore(20); // removes bar A (row 0); bar B shifts to row 0
    QCOMPARE(iv->rowCount(), 1);
    QCOMPARE(iv->columns().ids.front(), qint64 { 101 });
    QVERIFY(iv->gestureActive());
    release(mPlot, iv->pixelOf(75, 1)->toPoint());
    QCOMPARE(spy.count(), 1);
    const auto edits = spy.at(0).at(0).value<QVector<QCPIntervalEdit>>();
    QCOMPARE(edits.size(), 1);
    QCOMPARE(edits[0].id, qint64 { 101 });
    QVERIFY(qAbs(edits[0].start - 70) < keyTolerance);
}

void TestIntervals::verticalKeyAxisDrawsBarsUpAlongIt()
{
    QCPLaneLayout layout;
    auto* iv = verticalBars(mPlot, &layout);
    const QPointF a = *iv->pixelOf(25, 0);
    const QPointF b = *iv->pixelOf(25, 1);
    QVERIFY2(a.x() < b.x(), "vertical key axis lanes do not stand side by side");
    QVERIFY(qAbs(a.y() - mPlot->yAxis->coordToPixel(25)) < 1e-6);
    QCOMPARE(iv->hitTest(a).row, 0);
    QCOMPARE(iv->hitTest(b).lane, 1); // its bar starts further up
    QCOMPARE(iv->hitTest(*iv->pixelOf(75, 1)).row, 1);
    const QRectF first = iv->barRect(0);
    const double span = mPlot->yAxis->coordToPixel(10) - mPlot->yAxis->coordToPixel(40);
    QVERIFY2(qAbs(first.height() - span) < 1, "bars on a vertical key axis do not run up");
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const QColor atFirst = image.pixelColor(qRound(a.x()), qRound(a.y()));
    QVERIFY2(isRedish(atFirst), qPrintable(atFirst.name()));
    const QPointF onSecond = *iv->pixelOf(75, 1);
    QVERIFY2(isBlueish(image.pixelColor(qRound(onSecond.x()), qRound(onSecond.y()))),
             "the second lane's bar is not at its lane's x");
}

void TestIntervals::verticalKeyAxisDragsAndCreatesAlongIt()
{
    QCPLaneLayout layout;
    auto* iv = verticalBars(mPlot, &layout,
                            QCPIntervals::EditMode::Move | QCPIntervals::EditMode::ChangeLane
                                | QCPIntervals::EditMode::Create);
    qRegisterMetaType<QVector<QCPIntervalEdit>>();
    QSignalSpy edits(iv, &QCPIntervals::intervalsEdited);
    QSignalSpy created(iv, &QCPIntervals::intervalCreated);
    drag(mPlot, *iv->pixelOf(25, 0), *iv->pixelOf(35, 0));
    QCOMPARE(edits.count(), 1);
    auto first = edits.at(0).at(0).value<QVector<QCPIntervalEdit>>();
    QCOMPARE(first[0].id, qint64 { 100 });
    QVERIFY(qAbs(first[0].start - 20) < 1.0);
    QVERIFY(qAbs(first[0].stop - 50) < 1.0);
    drag(mPlot, *iv->pixelOf(25, 0), *iv->pixelOf(25, 1));
    auto moved = edits.at(1).at(0).value<QVector<QCPIntervalEdit>>();
    QCOMPARE(moved[0].lane, 1);
    drag(mPlot, *iv->pixelOf(50, 0), *iv->pixelOf(55, 0));
    QCOMPARE(created.count(), 1);
    QCOMPARE(created.at(0).at(2).toInt(), 0);
    QVERIFY(created.at(0).at(0).toDouble() < created.at(0).at(1).toDouble());
}

void TestIntervals::verticalKeyAxisArrowKeysWorkAlongIt()
{
    QCPLaneLayout layout;
    auto* iv = verticalBars(mPlot, &layout,
                            QCPIntervals::EditMode::Move | QCPIntervals::EditMode::ChangeLane);
    iv->setSelectedRows({ 0 });
    QSignalSpy edits(iv, &QCPIntervals::intervalsEdited);
    key(mPlot, Qt::Key_Up);
    QCOMPARE(edits.count(), 1);
    QVERIFY(edits.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0].start > 10.0);
    key(mPlot, Qt::Key_Right);
    QCOMPARE(edits.count(), 2);
    QCOMPARE(edits.at(1).at(0).value<QVector<QCPIntervalEdit>>()[0].lane, 1);
    iv->setSnap(QCPIntervals::SnapMode::Step, 5);
    iv->setSelectedRows({ 0 });
    key(mPlot, Qt::Key_Up);
    QCOMPARE(edits.at(2).at(0).value<QVector<QCPIntervalEdit>>()[0].start, 15.0);
}

void TestIntervals::verticalKeyAxisLabelsRunAlongIt()
{
    QCPLaneLayout layout;
    auto* iv = verticalBars(mPlot, &layout);
    auto c = columns({ 0 }, { 100 }, { layout.laneIndex("A") });
    c.labels = QStringList { QStringLiteral("wide label") };
    iv->setData(std::move(c));
    mPlot->replot();
    QCOMPARE(iv->mLabelRects.size(), std::size_t { 1 });
    const QRectF label = iv->mLabelRects[0].rect;
    QVERIFY2(label.height() > label.width(),
             "a label on a vertical key axis does not run along the bar");
}

namespace {
//! A second timeline on the same layout with one bar at [60,90] on lane A.
QCPIntervals* siblingOnLaneA(QCustomPlot* plot, QCPLaneLayout* layout)
{
    auto* iv = plot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(layout)).get();
    iv->setData(columns({ 60 }, { 90 }, { layout->laneIndex("A") }));
    return iv;
}
} // namespace

void TestIntervals::clickReachesABarUnderASiblingsEmptySpace()
{
    QCPLaneLayout layout;
    auto* a = laidOutTwoBars(mPlot, &layout);
    auto* b = siblingOnLaneA(mPlot, &layout);
    mPlot->replot();
    click(mPlot, a->pixelOf(25, 0)->toPoint());
    QCOMPARE(a->selectedRows(), QVector<qsizetype>({ 0 }));
    QVERIFY(b->selectedRows().isEmpty());
}

void TestIntervals::plottableAtPrefersABarOverASiblingsEmptySpace()
{
    QCPLaneLayout layout;
    auto* b = siblingOnLaneA(mPlot, &layout);
    auto* a = laidOutTwoBars(mPlot, &layout);
    QCOMPARE(mPlot->plottableAt(*a->pixelOf(25, 0)), a);
    QCOMPARE(mPlot->plottableAt(*a->pixelOf(75, 0)), b);
}

void TestIntervals::pressOnASiblingsBarStartsNoCreate()
{
    QCPLaneLayout layout;
    auto* a = laidOutTwoBars(mPlot, &layout);
    auto* b = siblingOnLaneA(mPlot, &layout);
    b->setEditable(true);
    b->setEditModes(QCPIntervals::EditMode::Create);
    mPlot->replot();
    QSignalSpy spy(b, &QCPIntervals::intervalCreated);
    drag(mPlot, *a->pixelOf(25, 0), *a->pixelOf(35, 0));
    QCOMPARE(spy.count(), 0);
}

void TestIntervals::aSiblingsBarShowsNoCreateCursor()
{
    // The press there reaches the sibling's bar: see pressOnASiblingsBarStartsNoCreate().
    QCPLaneLayout layout;
    auto* a = laidOutTwoBars(mPlot, &layout);
    auto* b = siblingOnLaneA(mPlot, &layout);
    b->setEditable(true);
    b->setEditModes(QCPIntervals::EditMode::Create);
    mPlot->replot();
    QVERIFY(!b->hoverCursor(*a->pixelOf(25, 0), Qt::NoModifier));
    QVERIFY(b->hoverCursor(*a->pixelOf(50, 0), Qt::NoModifier) == Qt::CrossCursor);
}

namespace {
void hover(QWidget* w, QPoint pos, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QMouseEvent e(QEvent::MouseMove, pos, w->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, mods);
    QApplication::sendEvent(w, &e);
}

// \a state is the modifier state the platform reports with the key: some count the key itself, some do not.
void shiftKey(QWidget* w, QEvent::Type type, Qt::KeyboardModifiers state)
{
    QKeyEvent e(type, Qt::Key_Shift, state);
    QApplication::sendEvent(w, &e);
}
} // namespace

void TestIntervals::shiftShowsTheRubberBandCursor()
{
    // The press there starts a rubber band: see shiftDragSelectsRowsInTheRect().
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    const QPoint bar = iv->pixelOf(25, 0)->toPoint();
    const QPoint gap = iv->pixelOf(50, 0)->toPoint();
    hover(mPlot, bar);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeAllCursor);
    hover(mPlot, bar, Qt::ShiftModifier);
    QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor);
    hover(mPlot, gap, Qt::ShiftModifier);
    QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor);
    hover(mPlot, gap);
    QCOMPARE(mPlot->cursor().shape(), Qt::ArrowCursor);

    iv->setEditable(false); // the rubber band needs no editing
    hover(mPlot, bar);
    QCOMPARE(mPlot->cursor().shape(), Qt::ArrowCursor);
    hover(mPlot, bar, Qt::ShiftModifier);
    QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor);
}

void TestIntervals::theCursorFollowsShiftUnderAStillMouse()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    hover(mPlot, iv->pixelOf(25, 0)->toPoint());
    for (const Qt::KeyboardModifiers state : { Qt::NoModifier, Qt::ShiftModifier })
    {
        shiftKey(mPlot, QEvent::KeyPress, state);
        QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor);
        shiftKey(mPlot, QEvent::KeyRelease, state);
        QCOMPARE(mPlot->cursor().shape(), Qt::SizeAllCursor);
    }
}

void TestIntervals::shiftMidDragKeepsThePressCursor()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    const QPoint bar = iv->pixelOf(25, 0)->toPoint();
    hover(mPlot, bar);
    press(mPlot, bar);
    shiftKey(mPlot, QEvent::KeyPress, Qt::NoModifier);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeAllCursor);
    release(mPlot, bar, Qt::ShiftModifier);
    QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor); // the next press starts a rubber band
}

void TestIntervals::shiftAfterTheLeaveShowsNothing()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    hover(mPlot, iv->pixelOf(25, 0)->toPoint());
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(mPlot, &leave);
    shiftKey(mPlot, QEvent::KeyPress, Qt::NoModifier);
    QCOMPARE(mPlot->cursor().shape(), Qt::ArrowCursor);
}

void TestIntervals::verticalOnlyCreateEmitsNothing()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Create);
    QSignalSpy spy(iv, &QCPIntervals::intervalCreated);
    drag(mPlot, *iv->pixelOf(50, 0), *iv->pixelOf(50, 1));
    QCOMPARE(spy.count(), 0);
}

void TestIntervals::dragBackToTheStartEmitsNothing()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Move);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    press(mPlot, iv->pixelOf(25, 0)->toPoint());
    moveTo(mPlot, iv->pixelOf(35, 0)->toPoint());
    moveTo(mPlot, iv->pixelOf(25, 0)->toPoint());
    release(mPlot, iv->pixelOf(25, 0)->toPoint());
    QCOMPARE(spy.count(), 0);
}

void TestIntervals::nudgeClampedAtTheTopLaneEmitsNothing()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::ChangeLane);
    iv->setSelectedRows({ 0 });
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    key(mPlot, Qt::Key_Up);
    QCOMPARE(spy.count(), 0);
}

void TestIntervals::deleteReachesEveryEditableTimeline()
{
    qRegisterMetaType<QVector<qint64>>();
    QCPLaneLayout layout;
    auto* a = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Delete);
    auto* b = siblingOnLaneA(mPlot, &layout);
    b->setEditable(true);
    b->setEditModes(QCPIntervals::EditMode::Delete);
    a->setSelectedRows({ 0 });
    b->setSelectedRows({ 0 });
    QSignalSpy spyA(a, &QCPIntervals::deleteRequested);
    QSignalSpy spyB(b, &QCPIntervals::deleteRequested);
    key(mPlot, Qt::Key_Delete);
    QCOMPARE(spyA.count(), 1);
    QCOMPARE(spyB.count(), 1);
}

void TestIntervals::hiddenTimelineDoesNotConsumeKeys()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Delete);
    iv->setSelectedRows({ 0 });
    iv->setVisible(false);
    QSignalSpy spy(iv, &QCPIntervals::deleteRequested);
    QKeyEvent e(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
    QApplication::sendEvent(mPlot, &e);
    QCOMPARE(spy.count(), 0);
    QVERIFY(!e.isAccepted());
}

void TestIntervals::createWithStepSnapsBothEnds()
{
    QCPLaneLayout layout;
    auto* iv = editableTwoBars(mPlot, &layout, QCPIntervals::EditMode::Create);
    iv->setSnap(QCPIntervals::SnapMode::Step, 5);
    QSignalSpy spy(iv, &QCPIntervals::intervalCreated);
    drag(mPlot, *iv->pixelOf(52.3, 0), *iv->pixelOf(43.1, 0));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toDouble(), 45.0);
    QCOMPARE(spy.at(0).at(1).toDouble(), 50.0);
}

void TestIntervals::firstVisibleTimelineDrawsLaneNames()
{
    QCPLaneLayout layout;
    auto* first = twoBars(mPlot, &layout);
    auto* second = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    first->setVisible(false);
    QVERIFY(!first->drawsLaneNames());
    QVERIFY(second->drawsLaneNames());
}

void TestIntervals::laneIndicesNotifiesOnce()
{
    QCPLaneLayout layout;
    layout.laneIndex("B");
    QSignalSpy spy(&layout, &QCPLaneLayout::changed);
    QCOMPARE(layout.laneIndices({ "A", "B", "C", "A" }), QVector<int>({ 1, 0, 2, 1 }));
    QCOMPARE(spy.count(), 1);
    layout.laneIndices({ "C", "B" });
    QCOMPARE(spy.count(), 1); // nothing new
}

void TestIntervals::labelCentresInTheVisiblePart()
{
    QCPLaneLayout layout;
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    auto c = columns({ -400 }, { 60 }, { layout.laneIndex("A") });
    c.labels = QStringList { "long interval" };
    iv->setData(std::move(c));
    mPlot->xAxis->setRange(0, 100);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QCOMPARE(iv->mLabelRects.size(), std::size_t { 1 });
    const QRectF label = iv->mLabelRects[0].rect;
    const double visibleCentre = (mPlot->axisRect()->rect().left() + mPlot->xAxis->coordToPixel(60)) / 2;
    QVERIFY2(qAbs(label.center().x() - visibleCentre) < 2, "label is not centred in the visible part");
}

namespace {
//! One red bar on lane A (keys 20..80) and an empty lane B, drawn with the painter.
QImage waveImage(QCustomPlot* plot, QCPLaneLayout* layout, QCPIntervals::Style style)
{
    layout->setPlacement(QCPLaneLayout::Placement::Lanes);
    auto* iv = plot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(layout)).get();
    iv->setStyle(style);
    iv->setCategoryColors({ Qt::red });
    iv->setData(columns({ 20 }, { 80 }, { layout->laneIndex("A") }));
    layout->laneIndex("B");
    plot->xAxis->setRange(0, 100);
    return plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
}

QColor background(QCustomPlot* plot) { return plot->backgroundBrush().color(); }
} // namespace

void TestIntervals::waveStyleCutsTheBarCorners()
{
    QCPLaneLayout layout;
    const QImage bars = waveImage(mPlot, &layout, QCPIntervals::Style::Bars);
    const double lane = layout.lanePixelHeight(mPlot->axisRect()->rect());
    QVERIFY(isRedish(pixelAt(bars, mPlot, 20.2, 3)));          // square corner
    mPlot->removePlottable(QCPHandle<QCPPlottable>(mPlot->plottable(0))); // not delete: the plot keeps a pointer to it
    const QImage wave = waveImage(mPlot, &layout, QCPIntervals::Style::Wave);
    QVERIFY(!isRedish(pixelAt(wave, mPlot, 20.2, 3)));         // cut corner
    QVERIFY(isRedish(pixelAt(wave, mPlot, 50, lane / 2)));     // body
}

void TestIntervals::waveStyleDrawsAnIdleBaseline()
{
    QCPLaneLayout layout;
    const QImage wave = waveImage(mPlot, &layout, QCPIntervals::Style::Wave);
    const double lane = layout.lanePixelHeight(mPlot->axisRect()->rect());
    QVERIFY(pixelAt(wave, mPlot, 10, lane / 2) != background(mPlot));    // idle line before the bar
    QCOMPARE(pixelAt(wave, mPlot, 10, lane / 2 - 4), pixelAt(wave, mPlot, 10, 3)); // only a thin line
    mPlot->removePlottable(QCPHandle<QCPPlottable>(mPlot->plottable(0))); // not delete: the plot keeps a pointer to it
    const QImage bars = waveImage(mPlot, &layout, QCPIntervals::Style::Bars);
    QCOMPARE(pixelAt(bars, mPlot, 10, lane / 2), pixelAt(bars, mPlot, 10, 3));    // no line with bars
}

void TestIntervals::waveStyleShadesEveryOtherLane()
{
    QCPLaneLayout layout;
    const QImage wave = waveImage(mPlot, &layout, QCPIntervals::Style::Wave);
    const double lane = layout.lanePixelHeight(mPlot->axisRect()->rect());
    QVERIFY(pixelAt(wave, mPlot, 10, 3) != pixelAt(wave, mPlot, 10, lane + 3));
}

void TestIntervals::freeShiftRangeStaysInTheGap()
{
    using qcp::intervals::freeShiftRange;
    const std::vector<qcp::intervals::Span> obstacles { { 0, 10 }, { 50, 70 } };
    const auto range = freeShiftRange(20, 30, obstacles);
    QVERIFY(range);
    QCOMPARE(range->first, -10.0);  // start may go back to 10
    QCOMPARE(range->second, 20.0);  // stop may go up to 50
    QVERIFY(!freeShiftRange(5, 20, obstacles));  // already overlapping: no constraint
    const auto open = freeShiftRange(80, 90, obstacles);
    QVERIFY(open && open->first == -10.0 && std::isinf(open->second));
}

namespace {
//! Lane A: [10, 30] and [50, 70]. Lane B: [40, 60]. Every edit mode, overlaps forbidden.
QCPIntervals* forbiddingBars(QCustomPlot* plot, QCPLaneLayout* layout,
                             bool forbid = true)
{
    layout->setPlacement(QCPLaneLayout::Placement::Lanes);
    auto* iv = plot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(layout)).get();
    const int a = layout->laneIndex("A"), b = layout->laneIndex("B");
    iv->setData(columns({ 10, 50, 40 }, { 30, 70, 60 }, { a, a, b }));
    iv->setEditable(true);
    iv->setEditModes(QCPIntervals::EditModes(QCPIntervals::EditMode::Move | QCPIntervals::EditMode::Resize
                                             | QCPIntervals::EditMode::ChangeLane | QCPIntervals::EditMode::Create));
    iv->setForbidOverlap(forbid);
    plot->setInteractions(QCP::iSelectPlottables | QCP::iMultiSelect);
    plot->xAxis->setRange(0, 100);
    plot->replot();
    return iv;
}

QCPIntervalEdit firstEdit(const QSignalSpy& spy)
{
    return spy.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0];
}
} // namespace

void TestIntervals::forbidStopsAMoveAtTheNeighbour()
{
    QCPLaneLayout layout;
    auto* iv = forbiddingBars(mPlot, &layout);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(20, 0), *iv->pixelOf(50, 0)); // +30 would reach [40, 60]
    QCOMPARE(firstEdit(spy).start, 30.0);
    QCOMPARE(firstEdit(spy).stop, 50.0);
}

void TestIntervals::forbidStopsAResizeAtTheNeighbour()
{
    QCPLaneLayout layout;
    auto* iv = forbiddingBars(mPlot, &layout);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(30, 0) - QPointF(2, 0), *iv->pixelOf(65, 0));
    QCOMPARE(firstEdit(spy).stop, 50.0);
    drag(mPlot, *iv->pixelOf(50, 0) + QPointF(2, 0), *iv->pixelOf(15, 0));
    QCOMPARE(spy.at(1).at(0).value<QVector<QCPIntervalEdit>>()[0].start, 30.0);
}

void TestIntervals::forbidStopsACreateAtTheNeighbour()
{
    QCPLaneLayout layout;
    auto* iv = forbiddingBars(mPlot, &layout);
    QSignalSpy spy(iv, &QCPIntervals::intervalCreated);
    drag(mPlot, *iv->pixelOf(40, 0), *iv->pixelOf(85, 0));
    QCOMPARE(spy.size(), 1);
    QVERIFY(qAbs(spy.at(0).at(0).toDouble() - 40) < keyTolerance);
    QCOMPARE(spy.at(0).at(1).toDouble(), 50.0);
}

void TestIntervals::forbidKeepsTheLaneWhenTheTargetIsTaken()
{
    QCPLaneLayout layout;
    auto* iv = forbiddingBars(mPlot, &layout);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(20, 0), *iv->pixelOf(45, 1)); // [35, 55] in B overlaps [40, 60]
    QCOMPARE(firstEdit(spy).lane, 0);
    QCOMPARE(firstEdit(spy).stop, 50.0);
}

void TestIntervals::forbidClampsASelectionByItsTightestBlock()
{
    QCPLaneLayout layout;
    auto* iv = forbiddingBars(mPlot, &layout);
    iv->setSelectedRows({ 0, 2 }); // [10, 30] in A, [40, 60] in B: B is free to the right
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(20, 0), *iv->pixelOf(45, 0)); // +25: A's block hits 50 after +20
    const auto edits = spy.at(0).at(0).value<QVector<QCPIntervalEdit>>();
    QCOMPARE(edits.size(), 2);
    for (const auto& e : edits)
        QCOMPARE(e.stop - (e.id == 100 ? 30.0 : 60.0), 20.0);
}

void TestIntervals::forbidClampsANudge()
{
    QCPLaneLayout layout;
    auto* iv = forbiddingBars(mPlot, &layout);
    iv->setSnap(QCPIntervals::SnapMode::Step, 50);
    iv->setSelectedRows({ 0 });
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    QVERIFY(iv->nudge(1, 0)); // +50 would land on [50, 70]
    QCOMPARE(firstEdit(spy).stop, 50.0);
}

void TestIntervals::drawModeAllowsOverlaps()
{
    QCPLaneLayout layout;
    auto* iv = forbiddingBars(mPlot, &layout, false);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    drag(mPlot, *iv->pixelOf(20, 0), *iv->pixelOf(50, 0));
    QVERIFY(qAbs(firstEdit(spy).stop - 60) < keyTolerance);
}

void TestIntervals::packSubRowsUsesTheFirstFreeRow()
{
    const auto c = columns({ 0, 5, 12, 16, 40 }, { 10, 15, 20, 30, 50 }, { 0, 0, 0, 0, 0 });
    const auto lanes = qcp::intervals::groupByLane(c, 1);
    std::vector<int> subRow(c.start.size(), -1);
    QCOMPARE(qcp::intervals::packSubRows(lanes[0], c, subRow), 2);
    QCOMPARE(subRow, (std::vector<int> { 0, 1, 0, 1, 0 }));
}

void TestIntervals::laneRowsMakeALaneTaller()
{
    QCPLaneLayout layout;
    layout.setLaneHeight(10);
    layout.laneIndices({ "A", "B" });
    QObject owner;
    layout.setLaneRows(&owner, { 3, 1 });
    QCOMPARE(layout.totalRows(), 4);
    QCOMPARE(layout.totalHeight(), 40);
    const QRect rect(0, 0, 100, 400);
    QCOMPARE(layout.laneBand(0, rect)->bottom, 30.0);
    QCOMPARE(layout.laneBand(1, rect)->top, 30.0);
    QCOMPARE(layout.laneAt(25, rect), 0);
    QCOMPARE(layout.laneAt(35, rect), 1);
    QObject other;
    layout.setLaneRows(&other, { 1, 2 }); // owners sharing the layout: each lane takes the most
    QCOMPARE(layout.totalRows(), 5);
    layout.removeLaneRows(&owner);
    QCOMPARE(layout.totalRows(), 3);
}

void TestIntervals::stackPutsOverlapsInSubRows()
{
    QCPLaneLayout layout;
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    const int a = layout.laneIndex("A"), b = layout.laneIndex("B");
    iv->setData(columns({ 10, 30, 10 }, { 50, 70, 50 }, { a, a, b }));
    mPlot->xAxis->setRange(0, 100);
    iv->setStackMode(QCPIntervals::StackMode::Time);
    mPlot->replot();
    QCOMPARE(layout.totalRows(), 3);
    const QRectF first = iv->barRect(0), second = iv->barRect(1);
    QVERIFY2(first.bottom() <= second.top(), "overlapping intervals share a row");
    QCOMPARE(iv->hitTest(QPointF(iv->pixelOf(40, a)->x(), second.center().y())).row, 1);
    QCOMPARE(iv->hitTest(QPointF(iv->pixelOf(40, a)->x(), first.center().y())).row, 0);
    iv->setStackMode(QCPIntervals::StackMode::None);
    QCOMPARE(layout.totalRows(), 2);
}

void TestIntervals::stackedLaneHasAnIdleLinePerRow()
{
    QCPLaneLayout layout;
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setStyle(QCPIntervals::Style::Wave);
    iv->setStackMode(QCPIntervals::StackMode::Time);
    iv->setCategoryColors({ Qt::red });
    iv->setData(columns({ 40, 50 }, { 80, 90 }, { layout.laneIndex("A"), layout.laneIndex("A") }));
    mPlot->xAxis->setRange(0, 100);
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const double row = layout.lanePixelHeight(mPlot->axisRect()->rect());
    const QColor background = mPlot->backgroundBrush().color();
    QVERIFY(pixelAt(image, mPlot, 10, row / 2) != background);      // first row's line
    QVERIFY(pixelAt(image, mPlot, 10, row * 1.5) != background);    // second row's line
    QCOMPARE(pixelAt(image, mPlot, 10, row), background);           // nothing between them
}

void TestIntervals::legendListsTheUsedCategories()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    auto c = columns({ 0, 10, 20 }, { 5, 15, 25 }, { layout.laneIndex("A"), 0, 0 });
    c.category = { 2, 0, 2 };
    iv->setData(std::move(c));
    iv->setCategoryNames({ "BASE", "HKM", "LM" });
    iv->setCategoryColors({ Qt::red, Qt::green, Qt::blue });
    const auto entries = iv->legendEntries();
    QCOMPARE(entries.size(), std::size_t { 2 }); // first seen first; HKM is not used
    QCOMPARE(entries[0].first, QString("LM"));
    QCOMPARE(entries[0].second, QColor(Qt::blue));
    QCOMPARE(entries[1].first, QString("BASE"));
    iv->setCategoryOrder({ 0 }); // the legend follows the stacking order
    QCOMPARE(iv->legendEntries()[0].first, QString("BASE"));
}

void TestIntervals::legendItemHasARowPerCategory()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    auto c = columns({ 0, 10 }, { 5, 15 }, { layout.laneIndex("A"), 0 });
    c.category = { 0, 1 };
    iv->setData(std::move(c));
    iv->setCategoryNames({ "BASE", "HKM" });
    mPlot->legend->clearItems();
    iv->addToLegend(QCPHandle<QCPLegend>(mPlot->legend));
    QCOMPARE(mPlot->legend->itemCount(), 1);
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(iv)));
    auto* item = qobject_cast<QCPIntervalsLegendItem*>(mPlot->legend->item(0));
    QVERIFY(item);
    const int twoRows = item->minimumOuterSizeHint().height();
    iv->setCategoryNames({ "BASE", "HKM", "LM" });
    auto more = columns({ 0, 10, 20 }, { 5, 15, 25 }, { 0, 0, 0 });
    more.category = { 0, 1, 2 };
    iv->setData(std::move(more));
    QVERIFY(item->minimumOuterSizeHint().height() > twoRows);
    iv->addToLegend(QCPHandle<QCPLegend>(mPlot->legend)); // only once
    QCOMPARE(mPlot->legend->itemCount(), 1);
    iv->removeFromLegend(QCPHandle<QCPLegend>(mPlot->legend));
    QCOMPARE(mPlot->legend->itemCount(), 0);
}

// QCustomPlot auto-adds plottables to the legend from the base constructor, where the virtual
// addToLegend is not ours yet: the constructor must swap in the category list.
void TestIntervals::autoAddedLegendItemIsTheCategoryList()
{
    mPlot->legend->clearItems();
    QCPLaneLayout layout;
    QVERIFY(mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get());
    QCOMPARE(mPlot->legend->itemCount(), 1);
    QVERIFY(qobject_cast<QCPIntervalsLegendItem*>(mPlot->legend->item(0)));
}

void TestIntervals::usedCategoriesFollowTheOrderThenFirstSeen()
{
    auto c = columns({ 0, 1, 2, 3 }, { 1, 2, 3, 4 }, { 0, 0, 0, 0 });
    c.category = { 3, 1, 3, 0 };
    using qcp::intervals::usedCategories;
    QCOMPARE(usedCategories(c, {}), (std::vector<int> { 3, 1, 0 }));
    QCOMPARE(usedCategories(c, { 0, 7, 0 }), (std::vector<int> { 0, 3, 1 }));
}

void TestIntervals::packByCategoryGivesEachCategoryItsRow()
{
    auto c = columns({ 0, 10, 20, 30 }, { 5, 15, 25, 35 }, { 0, 0, 0, 0 });
    c.category = { 2, 0, 2, 1 };
    const auto lanes = qcp::intervals::groupByLane(c, 1);
    std::vector<int> subRow(4, -1);
    QCOMPARE(qcp::intervals::packByCategory(lanes[0], c, { 0, 1, 2 }, subRow), 3);
    QCOMPARE(subRow, (std::vector<int> { 2, 0, 2, 1 })); // never overlapping, still one row each
}

void TestIntervals::aLargeCategoryCostsOneRow()
{
    constexpr int large = (std::numeric_limits<int>::max)();
    auto c = columns({ 0, 1, 2 }, { 1, 2, 3 }, { 0, 0, 0 });
    c.category = { large, 5, large };

    QCPLaneLayout layout;
    layout.laneIndex("A");
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setData(std::move(c));
    const auto entries = iv->legendEntries();
    QCOMPARE(entries.size(), std::size_t { 2 });
    QCOMPARE(entries[0].first, QString::number(large));
    QVERIFY(entries[0].second.isValid());
    QCOMPARE(entries[1].first, QStringLiteral("5"));
}

void TestIntervals::aNegativeCategoryIsRefused()
{
    auto c = columns({ 0, 1 }, { 1, 2 }, { 0, 0 });
    c.category = { 0, -1 };
    QVERIFY(qcp::intervals::invalidColumns(c));
}

void TestIntervals::aLaneNamedTwiceInTheOrderIsRefused()
{
    const test_misuse::Scoped reports;
    QCPLaneLayout layout;
    layout.laneIndex("A");
    layout.laneIndex("B");
    const QStringList before = layout.displayOrder();
    layout.setDisplayOrder({ "B", "C", "B" });
    QCOMPARE(layout.displayOrder(), before);
    QCOMPARE(layout.laneNames(), QStringList({ "A", "B" })); // the refused call made no lane C
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

namespace {
//! Lane A with BASE (0), HKM (1) and LM (2) windows, stacked by category.
QCPIntervals* modes(QCustomPlot* plot, QCPLaneLayout* layout, std::vector<double> start,
                    std::vector<double> stop, std::vector<int> category)
{
    layout->setPlacement(QCPLaneLayout::Placement::Lanes);
    auto* iv = plot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(layout)).get();
    const int a = layout->laneIndex("A");
    auto c = columns(std::move(start), std::move(stop), std::vector<int>(category.size(), a));
    c.category = std::move(category);
    iv->setData(std::move(c));
    iv->setCategoryNames({ "BASE", "HKM", "LM" });
    iv->setStackMode(QCPIntervals::StackMode::Category);
    plot->xAxis->setRange(0, 100);
    plot->replot();
    return iv;
}
} // namespace

void TestIntervals::categoryStackKeepsRowsAcrossData()
{
    QCPLaneLayout layout;
    auto* iv = modes(mPlot, &layout, { 0, 40 }, { 30, 70 }, { 2, 0 }); // LM first seen
    iv->setCategoryOrder({ 0, 1, 2 });
    QCOMPARE(layout.totalRows(), 2);           // only the categories the lane uses
    const double lmRow = iv->barRect(0).top();
    QVERIFY(lmRow > iv->barRect(1).top());     // BASE above LM, as ordered
    auto c = columns({ 5, 50, 60 }, { 20, 55, 90 }, { 0, 0, 0 }); // another orbit, same modes
    c.category = { 0, 2, 2 };
    iv->setData(std::move(c));
    mPlot->replot();
    QCOMPARE(iv->barRect(1).top(), lmRow);     // LM keeps its row
    QCOMPARE(iv->barRect(2).top(), lmRow);
}

void TestIntervals::categoryStackForbidsOnlyWithinACategory()
{
    QCPLaneLayout layout;
    auto* iv = modes(mPlot, &layout, { 10, 50, 35 }, { 30, 70, 45 }, { 2, 2, 0 });
    iv->setEditable(true);
    iv->setEditModes(QCPIntervals::EditMode::Move);
    iv->setForbidOverlap(true);
    QSignalSpy spy(iv, &QCPIntervals::intervalsEdited);
    const QPointF grab(iv->pixelOf(20, 0)->x(), iv->barRect(0).center().y());
    drag(mPlot, grab, grab + QPointF(iv->pixelOf(45, 0)->x() - iv->pixelOf(20, 0)->x(), 0));
    // +25 would reach the other LM window [50, 70]: stops at 50, crossing BASE [35, 45] freely.
    QCOMPARE(spy.at(0).at(0).value<QVector<QCPIntervalEdit>>()[0].stop, 50.0);
}

void TestIntervals::categoryStackNamesItsRows()
{
    QCPLaneLayout layout;
    auto* iv = modes(mPlot, &layout, { 0, 40 }, { 30, 70 }, { 1, 0 });
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    const auto names = iv->rowNames();
    QCOMPARE(names.size(), std::size_t { 2 });
    QCOMPARE(names[0].second, QString("HKM")); // first seen
    QCOMPARE(names[1].second, QString("BASE"));
    QVERIFY(names[0].first.bottom() <= names[1].first.top());
}

// Drawn in the "BASE" row of a category-stacked lane: the new interval is a BASE window.
void TestIntervals::createdIntervalCarriesItsRowCategory()
{
    QCPLaneLayout layout;
    auto* iv = modes(mPlot, &layout, { 0, 60 }, { 20, 80 }, { 2, 0 }); // rows: LM, BASE
    iv->setEditable(true);
    iv->setEditModes(QCPIntervals::EditMode::Create);
    QSignalSpy spy(iv, &QCPIntervals::intervalCreated);
    const double baseRow = iv->barRect(1).center().y();
    drag(mPlot, QPointF(iv->pixelOf(30, 0)->x(), baseRow), QPointF(iv->pixelOf(50, 0)->x(), baseRow));
    QCOMPARE(spy.size(), 1);
    QCOMPARE(spy.at(0).at(3).toInt(), 0);
    iv->setStackMode(QCPIntervals::StackMode::None); // no category rows: unknown
    mPlot->replot();
    drag(mPlot, QPointF(iv->pixelOf(30, 0)->x(), baseRow), QPointF(iv->pixelOf(50, 0)->x(), baseRow));
    QCOMPARE(spy.at(1).at(3).toInt(), -1);
}


namespace {
void removeOnSelection(QCustomPlot* plot, QCPIntervals* iv)
{
    QObject::connect(iv, &QCPPlottable::selectionChanged, plot,
                     [plot, iv] { plot->removePlottable(QCPHandle<QCPPlottable>(iv));; });
}
} // namespace

void TestIntervals::clickSlotDeletingTheTimelineIsSafe()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    removeOnSelection(mPlot, iv);
    click(mPlot, iv->pixelOf(25, 0)->toPoint());
    QCOMPARE(mPlot->plottableCount(), 0);
}

void TestIntervals::shiftDragSlotDeletingTheTimelineIsSafe()
{
    QCPLaneLayout layout;
    auto* iv = laidOutTwoBars(mPlot, &layout);
    removeOnSelection(mPlot, iv);
    const QPoint to = iv->pixelOf(95, 1)->toPoint();
    press(mPlot, iv->pixelOf(25, 0)->toPoint(), Qt::ShiftModifier);
    moveTo(mPlot, to, Qt::ShiftModifier);
    release(mPlot, to, Qt::ShiftModifier);
    QCOMPARE(mPlot->plottableCount(), 0);
}

namespace {
void removeOnLanesChanged(QCustomPlot* plot, QCPLaneLayout* layout, QCPIntervals* iv)
{
    QObject::connect(
        layout, &QCPLaneLayout::changed, plot,
        [plot, alive = QPointer<QCPIntervals>(iv)] {
            if (alive)
                plot->removePlottable(QCPHandle<QCPPlottable>(alive));
        },
        Qt::SingleShotConnection);
}

QCPIntervals* twoOverlapsOnLaneA(QCustomPlot* plot, QCPLaneLayout* layout)
{
    auto* iv = plot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(layout)).get();
    const int a = layout->laneIndex("A");
    iv->setData(columns({ 10, 30 }, { 50, 70 }, { a, a }));
    return iv;
}
} // namespace

void TestIntervals::lanesChangedSlotDeletingTheTimelineInSetDataIsSafe()
{
    QCPLaneLayout layout;
    auto* iv = twoOverlapsOnLaneA(mPlot, &layout);
    iv->setStackMode(QCPIntervals::StackMode::Time);
    removeOnLanesChanged(mPlot, &layout, iv);
    iv->setData(columns({ 10 }, { 50 }, { 0 }));
    QCOMPARE(mPlot->plottableCount(), 0);
}

void TestIntervals::lanesChangedSlotDeletingTheTimelineInSetStackModeIsSafe()
{
    QCPLaneLayout layout;
    auto* iv = twoOverlapsOnLaneA(mPlot, &layout);
    removeOnLanesChanged(mPlot, &layout, iv);
    iv->setStackMode(QCPIntervals::StackMode::Time);
    QCOMPARE(mPlot->plottableCount(), 0);
}

// A lane another timeline adds makes this one regroup (and re-pack) from its own changed slot.
void TestIntervals::lanesChangedSlotDeletingARegroupedTimelineIsSafe()
{
    QCPLaneLayout layout;
    layout.laneIndex("A");
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setStackMode(QCPIntervals::StackMode::Time);
    iv->setData(columns({ 10, 30 }, { 50, 70 }, { 1, 1 })); // lane 1 is not known yet
    removeOnLanesChanged(mPlot, &layout, iv);
    layout.laneIndex("B");
    QCOMPARE(mPlot->plottableCount(), 0);
}

void TestIntervals::nestedRepacksNotifyOnceAfterTheOuterCall()
{
    QCPLaneLayout layout;
    auto* iv = twoOverlapsOnLaneA(mPlot, &layout);
    iv->setStackMode(QCPIntervals::StackMode::Time);
    iv->setSelection(QCPDataSelection(QCPDataRange(0, 1)));
    QObject::connect(
        iv, &QCPPlottable::selectionChanged, mPlot,
        [iv] {
            iv->setStackMode(QCPIntervals::StackMode::None);
            iv->setCategoryOrder({ 0 });
        },
        Qt::SingleShotConnection);
    QList<qsizetype> rowsWhenNotified;
    QObject::connect(&layout, &QCPLaneLayout::changed, mPlot,
                     [&] { rowsWhenNotified.append(layout.totalRows()); });
    auto c = columns({ 10, 20, 30 }, { 50, 60, 70 }, { 0, 0, 0 });
    std::iota(c.ids.begin(), c.ids.end(), qint64 { 7 }); // the selected id vanishes
    iv->setData(std::move(c));
    QCOMPARE(rowsWhenNotified, QList<qsizetype>({ 1 }));
}

// A changed slot that re-applies the current settings (a view syncing itself back) must not
// notify again: each notify would re-run the slot without end. The slot gives up after a few
// rounds, so the old behaviour shows as a count, not a stack overflow.
void TestIntervals::reapplyingAnUnchangedLayoutSettingDoesNotNotify()
{
    QCPLaneLayout layout;
    layout.setDisplayOrder({ "A", "B" });
    layout.setLaneHeight(20);
    layout.setPlacement(QCPLaneLayout::Placement::Lanes);
    int rounds = 0;
    connect(&layout, &QCPLaneLayout::changed, &layout, [&] {
        if (++rounds > 5)
            return;
        layout.setLaneHeight(layout.laneHeight());
        layout.setPlacement(layout.placement());
        layout.setDisplayOrder(layout.displayOrder());
    });
    layout.setLaneHeight(2); // clamped to 4: re-applying 4 is no change either
    QCOMPARE(rounds, 1);
    rounds = 0;
    layout.setLaneHeight(layout.laneHeight());
    layout.setPlacement(layout.placement());
    layout.setDisplayOrder(layout.displayOrder());
    QCOMPARE(rounds, 0);
}

// Like setStackMode: the same order again must not restack the rows (a bar rebuild).
void TestIntervals::reapplyingTheCategoryOrderDoesNotRestack()
{
    QCPLaneLayout layout;
    auto* iv = modes(mPlot, &layout, { 0, 40 }, { 30, 70 }, { 2, 0 });
    iv->setCategoryOrder({ 0, 1, 2 });
    const quint64 generation = iv->mSubRowGeneration;
    iv->setCategoryOrder({ 0, 1, 2 });
    QCOMPARE(iv->mSubRowGeneration, generation);
}

// The wave style shades its lanes with the key axis's tick label colour, which no setter of the
// plottable moves: the recording must know it read that colour.
void TestIntervals::aTickLabelColourChangeReInksTheWaveBackdrop()
{
    QCPLaneLayout layout;
    mPlot->xAxis->setTickLabelColor(QColor(255, 0, 0));
    const QImage red = waveImage(mPlot, &layout, QCPIntervals::Style::Wave);
    const double lane = layout.lanePixelHeight(mPlot->axisRect()->rect());
    const QColor redInk = pixelAt(red, mPlot, 10, lane + 3); // lane B is the shaded one

    mPlot->xAxis->setTickLabelColor(QColor(0, 0, 255));
    mPlot->replot();
    const QColor blueInk = pixelAt(mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage(), mPlot, 10, lane + 3);

    QVERIFY2(redInk.red() > redInk.blue(), "the shading is not in the tick label colour");
    QVERIFY2(blueInk.blue() > blueInk.red(), "the shading kept the old tick label colour");
}

void TestIntervals::aPlainLegendRowForAnIntervalsPlottableLeaves()
{
    QCPLaneLayout layout;
    auto* iv = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    iv->setData(columns({ 0, 10 }, { 5, 15 }, { layout.laneIndex("A"), 0 }));
    mPlot->legend->clearItems();
    // A group's row for a member is a plain plottable row, not the category list.
    QVERIFY(mPlot->legend->addItem(std::make_unique<QCPPlottableLegendItem>(mPlot->legend, iv)));
    iv->removeFromLegend(QCPHandle<QCPLegend>(mPlot->legend));
    QVERIFY(!mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(iv)));
    QCOMPARE(mPlot->legend->itemCount(), 0);
}

// A plain legend row paints the intervals' icon from a recording of its own, boxed by the unit
// square, and not from the bars: the icon is drawn even with no data at all.
void TestIntervals::theLegendIconIsRecorded()
{
    QCPLaneLayout layout;
    auto* intervals = mPlot->add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
    mPlot->legend->setVisible(true);
    mPlot->legend->clearItems();
    QVERIFY(mPlot->legend->addItem(std::make_unique<QCPPlottableLegendItem>(mPlot->legend, intervals)));
    [[maybe_unused]] const QPixmap painted = mPlot->toPixmap(QCPExportOptions { .size = QSize(300, 200) });
    const QCPDrawList& icon = Internals::iconRecordedList(intervals->mCore);
    QVERIFY2(!icon.commands.empty(), "the legend icon was not recorded");
    // The icon names positions in the icon rect: no data box, or the replay would fit it.
    QVERIFY2(!icon.data.keyBounded && !icon.data.valueBounded,
    "the icon records in the icon rect, not in data coordinates");
}

namespace
{
//! Pixels of the first legend row's icon that are neither the background nor \a fill: the soft
//! edges antialiasing leaves.
int blendedIconPixels(QCustomPlot& plot, const QColor& fill)
{
    // The export paints half a pixel off the grid: a 20 px icon puts every edge between pixels.
    plot.legend->setIconSize(QSize(32, 20));
    // The plot's default forces antialiasing on every plottable: each layerable keeps its own here.
    plot.setAntialiasedElements(QCP::aeNone);
    plot.resize(400, 300);
    const QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300), .scale = 1.0 }).toImage();
    const QRect icon(plot.legend->item(0)->rect().topLeft(), plot.legend->iconSize());
    int blended = 0;
    for (int y = icon.top(); y <= icon.bottom(); ++y)
        for (int x = icon.left(); x <= icon.right(); ++x)
        {
            const QColor pixel = image.pixelColor(x, y);
            if (pixel != QColor(Qt::white) && pixel != fill)
                ++blended;
        }
    return blended;
}
} // namespace

// The icon is drawn with the plottable's antialiasing setting, not the legend row's: the swatch's
// fractional edges stay hard when the intervals are not antialiased, and soften when they are.
void TestIntervals::theLegendIconKeepsTheAntialiasingSetting()
{
    const QColor fill(Qt::red);
    const auto blended = [&](bool antialiased)
    {
        QCustomPlot plot;
        QCPLaneLayout layout;
        auto* intervals = plot.add<QCPIntervals>(QCPHandle<QCPLaneLayout>(&layout)).get();
        intervals->setCategoryColors(QVector<QColor> { fill });
        intervals->setAntialiased(antialiased);
        plot.legend->setVisible(true);
        plot.legend->clearItems();
        QCP_CHECK(plot.legend->addItem(std::make_unique<QCPPlottableLegendItem>(plot.legend, intervals)),
                  "the legend cannot take a row for the intervals");
        return blendedIconPixels(plot, fill);
    };
    QCOMPARE(blended(false), 0);
    QVERIFY2(blended(true) > 0, "the icon of antialiased intervals has hard edges");
}

// The plot owns the layout add<> makes: deleting the plot frees it.
void TestIntervals::laneLayoutFromAdd()
{
    QPointer<QCPLaneLayout> layout;
    {
        QCustomPlot plot;
        const QCPHandle<QCPLaneLayout> handle = plot.add<QCPLaneLayout>();
        QVERIFY(handle);
        QCOMPARE(handle->parent(), static_cast<QObject*>(&plot));
        layout = handle.get();
    }
    QVERIFY(layout.isNull());
}

// A layout given by handle is the one the intervals keep, and no default replaces it on arrival.
void TestIntervals::intervalsTakeTheLayoutHandle()
{
    const QCPHandle<QCPLaneLayout> layout = mPlot->add<QCPLaneLayout>();
    const QCPHandle<QCPIntervals> iv = mPlot->add<QCPIntervals>(layout);
    QVERIFY(iv);
    QCOMPARE(iv->laneLayout().get(), layout.get());
}

// A dead layout handle is one misuse, and the intervals then get the default layout a null one gets.
void TestIntervals::deadLayoutHandleReportsOnce()
{
    test_misuse::Scoped misuse;
    QCPHandle<QCPLaneLayout> dead;
    {
        QCPLaneLayout gone;
        dead = &gone;
    }
    const QCPHandle<QCPIntervals> iv = mPlot->add<QCPIntervals>(dead);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY(iv);
    QVERIFY(iv->laneLayout());
    QCOMPARE(iv->laneLayout()->parent(), static_cast<QObject*>(mPlot));
}
