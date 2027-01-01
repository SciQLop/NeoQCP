#include "test-legend-placement.h"
#include "qcustomplot.h"
#include <vector>

namespace
{
using Points = std::vector<double>;

QPointF centreOf(const QCPLegend& legend)
{
    return QRectF(legend.outerRect()).center();
}

//! Which third of \a rect holds the centre of the legend, across and down.
QPoint placeOf(const QCPLegend& legend, const QCPAxisRect& rect)
{
    const QPointF at = centreOf(legend) - QPointF(rect.rect().topLeft());
    return { int(3 * at.x() / rect.width()), int(3 * at.y() / rect.height()) };
}

QPoint rowCentre(const QCPLegend& legend, int row)
{
    return legend.item(row)->outerRect().center();
}

void drag(QWidget& widget, const QPoint& from, const QPoint& to)
{
    QTest::mousePress(&widget, Qt::LeftButton, { }, from);
    for (const QPoint& at : { (from + to) / 2, to })
    {
        QMouseEvent move(QEvent::MouseMove, at, widget.mapToGlobal(at), Qt::NoButton, Qt::LeftButton, { });
        QCoreApplication::sendEvent(&widget, &move);
    }
    QTest::mouseRelease(&widget, Qt::LeftButton, { }, to);
}
} // namespace

void TestLegendPlacement::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(600, 400);
    mPlot->legend->setVisible(true);
    mPlot->show();
}

void TestLegendPlacement::cleanup()
{
    delete mPlot;
}

void TestLegendPlacement::theLegendGoesWhereItCoversLeast()
{
    auto rect = mPlot->axisRect();
    Points x, y;
    for (int i = 0; i <= 100; ++i)
    {
        x.push_back(i);
        y.push_back(i); // through the top right corner, where the legend starts
    }
    const auto line = rect->line(x, y, { .name = "line" });
    mPlot->rescaleAxes();
    mPlot->replot();
    QCOMPARE(placeOf(*mPlot->legend, *rect), QPoint(2, 0));
    mPlot->legend->setPlacement(QCPLegend::Placement::Best);
    mPlot->replot();
    QCOMPARE(placeOf(*mPlot->legend, *rect), QPoint(0, 0));
    line->setData(x, Points(y.rbegin(), y.rend()));
    mPlot->replot();
    QCOMPARE(placeOf(*mPlot->legend, *rect), QPoint(2, 0));
}

void TestLegendPlacement::aLineThatOnlyPassesCounts()
{
    auto rect = mPlot->axisRect();
    mPlot->legend->setPlacement(QCPLegend::Placement::Best);
    rect->line(Points { -10, 10 }, Points { -10, 10 }, { .name = "two points" });
    mPlot->xAxis->setRange(-5, 5); // both points are out of sight
    mPlot->yAxis->setRange(-5, 5);
    mPlot->replot();
    QCOMPARE(placeOf(*mPlot->legend, *rect), QPoint(0, 0));
}

void TestLegendPlacement::aGapInALineCoversNothing()
{
    auto rect = mPlot->axisRect();
    mPlot->legend->setPlacement(QCPLegend::Placement::Best);
    rect->curve(Points { 0, 1, 2, 3 }, Points { -10, 10, -10, 10 }, Points { 0, qQNaN(), -10, 10 },
                { .name = "a gap, then a line through" });
    mPlot->xAxis->setRange(-5, 5);
    mPlot->yAxis->setRange(-5, 5);
    mPlot->replot();
    QCOMPARE(placeOf(*mPlot->legend, *rect), QPoint(0, 0));
}

void TestLegendPlacement::theLegendStaysWhenNoPlaceIsBetter()
{
    auto rect = mPlot->axisRect();
    mPlot->legend->setPlacement(QCPLegend::Placement::Best);
    rect->insetLayout()->setInsetAlignment(0, Qt::AlignLeft | Qt::AlignBottom);
    rect->line(Points { 0, 1 }, Points { 1, 1 }, { .name = "line" });
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setRange(0, 1.02);
    mPlot->replot();
    QCOMPARE(placeOf(*mPlot->legend, *rect), QPoint(0, 2));
}

void TestLegendPlacement::barsAndBinsCount()
{
    auto rect = mPlot->axisRect();
    mPlot->legend->setPlacement(QCPLegend::Placement::Best);
    rect->bar(Points { 1, 2, 3, 4 }, Points { 1, 1, 4, 4 }, { .name = "bars" });
    mPlot->xAxis->setRange(0.5, 4.5);
    mPlot->yAxis->setRange(0, 4.2);
    mPlot->replot();
    QCOMPARE(placeOf(*mPlot->legend, *rect), QPoint(0, 0));
}

void TestLegendPlacement::aDragMovesTheLegendAndKeepsItInside()
{
    auto rect = mPlot->axisRect();
    rect->line(Points { 0, 1 }, Points { 0, 1 }, { .name = "line" });
    mPlot->setInteractions(QCP::iRangeDrag);
    mPlot->legend->setPlacement(QCPLegend::Placement::Best);
    mPlot->legend->setDraggable(true);
    mPlot->replot();
    const QCPRange range = mPlot->xAxis->range();
    const QPoint from = centreOf(*mPlot->legend).toPoint(), by(120, 90);
    drag(*mPlot, from, from + by);
    mPlot->replot();
    QVERIFY((centreOf(*mPlot->legend) - QPointF(from + by)).manhattanLength() <= 3);
    QCOMPARE(mPlot->xAxis->range(), range); // the legend took the drag
    QVERIFY(mPlot->legend->placement() == QCPLegend::Placement::Fixed);

    drag(*mPlot, from + by, QPoint(-500, 2000));
    mPlot->replot();
    QVERIFY(rect->insetLayout()->rect().adjusted(-1, -1, 1, 1).contains(mPlot->legend->outerRect()));
    QCOMPARE(placeOf(*mPlot->legend, *rect), QPoint(0, 2));
}

void TestLegendPlacement::aFixedLegendDoesNotMove()
{
    mPlot->axisRect()->line(Points { 0, 1 }, Points { 0, 1 }, { .name = "line" });
    mPlot->replot();
    const QRect before = mPlot->legend->outerRect();
    drag(*mPlot, before.center(), before.center() + QPoint(-100, 100));
    mPlot->replot();
    QCOMPARE(mPlot->legend->outerRect(), before);
}

void TestLegendPlacement::bestAgainAfterADrag()
{
    auto rect = mPlot->axisRect();
    rect->line(Points { 0, 1 }, Points { 0, 1 }, { .name = "line" });
    mPlot->rescaleAxes();
    mPlot->legend->setDraggable(true);
    mPlot->replot();
    const QPoint from = centreOf(*mPlot->legend).toPoint();
    drag(*mPlot, from, from + QPoint(-200, 100));
    mPlot->legend->setPlacement(QCPLegend::Placement::Best);
    mPlot->replot();
    QCOMPARE(placeOf(*mPlot->legend, *rect), QPoint(0, 0));
}

void TestLegendPlacement::aClickHidesAndShowsAPlottable()
{
    const auto line = mPlot->axisRect()->line(Points { 0, 1 }, Points { 0, 1 }, { .name = "line" });
    mPlot->legend->setTogglesPlottables(true);
    mPlot->replot();
    const QImage shown = mPlot->toPixmap().toImage();
    const QRect row = mPlot->legend->item(0)->outerRect();
    QTest::mouseClick(mPlot, Qt::LeftButton, { }, row.center());
    QVERIFY(!line->visible());
    QCOMPARE(mPlot->legend->itemCount(), 1); // the row stays
    mPlot->replot();
    QVERIFY(mPlot->toPixmap().toImage().copy(row) != shown.copy(row)); // dimmed
    QTest::mouseClick(mPlot, Qt::LeftButton, { }, row.center());
    QVERIFY(line->visible());
    mPlot->replot();
    QCOMPARE(mPlot->toPixmap().toImage().copy(row), shown.copy(row));
}

void TestLegendPlacement::aClickOnALineRowHidesThatLine()
{
    const auto graph = mPlot->axisRect()->line(Points { 0, 1 }, std::vector<Points> { { 0, 1 }, { 1, 0 } });
    const auto row = qobject_cast<QCPGroupLegendItem*>(mPlot->legend->item(0).get());
    QVERIFY(row);
    row->setExpanded(true);
    mPlot->legend->setTogglesPlottables(true);
    mPlot->replot();
    const QRect rows = row->outerRect(); // the header and two lines
    QTest::mouseClick(mPlot, Qt::LeftButton, { }, QPoint(rows.center().x(), rows.bottom() - 3));
    QVERIFY(graph->visible());
    QVERIFY(graph->component(0).visible);
    QVERIFY(!graph->component(1).visible);
    QTest::mouseClick(mPlot, Qt::LeftButton, { }, QPoint(rows.center().x(), rows.top() + 3));
    QVERIFY(!graph->visible());
}

void TestLegendPlacement::aClickOnAGroupRowHidesTheGroup()
{
    auto rect = mPlot->axisRect();
    const auto a = rect->line(Points { 0, 1 }, Points { 0, 1 }), b = rect->line(Points { 0, 1 }, Points { 1, 0 });
    const auto group = mPlot->add<QCPPlottableGroup>("both");
    group->addMember(a);
    group->addMember(b);
    mPlot->legend->setTogglesPlottables(true);
    mPlot->replot();
    QCOMPARE(mPlot->legend->itemCount(), 1);
    QTest::mouseClick(mPlot, Qt::LeftButton, { }, rowCentre(*mPlot->legend, 0));
    QVERIFY(!group->visible());
    QTest::mouseClick(mPlot, Qt::LeftButton, { }, rowCentre(*mPlot->legend, 0));
    QVERIFY(group->visible());
}

void TestLegendPlacement::aDragIsNotAClick()
{
    const auto line = mPlot->axisRect()->line(Points { 0, 1 }, Points { 0, 1 }, { .name = "line" });
    mPlot->legend->setTogglesPlottables(true);
    mPlot->legend->setDraggable(true);
    mPlot->replot();
    const QPoint from = rowCentre(*mPlot->legend, 0);
    drag(*mPlot, from, from + QPoint(-60, 30));
    QVERIFY(line->visible());
}

void TestLegendPlacement::clicksHideNothingUnlessAsked()
{
    const auto line = mPlot->axisRect()->line(Points { 0, 1 }, Points { 0, 1 }, { .name = "line" });
    mPlot->replot();
    QTest::mouseClick(mPlot, Qt::LeftButton, { }, rowCentre(*mPlot->legend, 0));
    QVERIFY(line->visible());
}

void TestLegendPlacement::aRectsLegendTakesItsRows()
{
    auto first = mPlot->axisRect();
    mPlot->setAxisRectGrid(2, 1);
    const auto second = mPlot->axisRect(1, 0);
    const auto a = first->line(Points { 0, 1 }, Points { 0, 1 }, { .name = "a" });
    const auto b = second->line(Points { 0, 1 }, Points { 0, 1 }, { .name = "b" });
    QVERIFY(!second->legend());
    const auto own = second->addLegend();
    QVERIFY(own);
    QCOMPARE(second->addLegend().get(), own.get());
    QVERIFY(mPlot->legend.get() != own.get());
    QCOMPARE(own->itemCount(), 1);
    QVERIFY(own->hasItemWithPlottable(b));
    QCOMPARE(mPlot->legend->itemCount(), 1);
    QVERIFY(mPlot->legend->hasItemWithPlottable(a));

    const auto c = second->line(Points { 0, 1 }, Points { 1, 0 }, { .name = "c" });
    QVERIFY(own->hasItemWithPlottable(c));
    QVERIFY(!mPlot->legend->hasItemWithPlottable(c));
    c->setWantsLegend(false);
    QCOMPARE(own->itemCount(), 1);
    c->setWantsLegend(true);
    QCOMPARE(own->itemCount(), 2);
    mPlot->replot();
    QVERIFY(second->rect().contains(own->outerRect().center()));
}

void TestLegendPlacement::aRemovedPlottableLeavesTheRectsLegend()
{
    auto rect = mPlot->axisRect();
    const auto own = rect->addLegend();
    const auto line = rect->line(Points { 0, 1 }, Points { 0, 1 });
    QCOMPARE(own->itemCount(), 1);
    line.remove();
    QCOMPARE(own->itemCount(), 0); // at once
    delete rect->line(Points { 0, 1 }, Points { 0, 1 }).get();
    QCOMPARE(own->itemCount(), 0);
    mPlot->replot();
}

void TestLegendPlacement::aPlottableThatChangesRectTakesItsRowAlong()
{
    mPlot->setAxisRectGrid(2, 1);
    const auto second = mPlot->axisRect(1, 0);
    const auto own = second->addLegend();
    const auto line = mPlot->axisRect()->line(Points { 0, 1 }, Points { 0, 1 });
    line->setSystem(second->system(second->xAxis(), second->yAxis()));
    QVERIFY(own->hasItemWithPlottable(line));
    QCOMPARE(mPlot->legend->itemCount(), 0);
    line->setSystem(mPlot->axisRect()->system(mPlot->xAxis, mPlot->yAxis));
    QCOMPARE(own->itemCount(), 0);
    QVERIFY(mPlot->legend->hasItemWithPlottable(line));
}

void TestLegendPlacement::aGroupRowFollowsItsFirstMember()
{
    auto rect = mPlot->axisRect();
    const auto group = mPlot->add<QCPPlottableGroup>("one");
    group->addMember(rect->line(Points { 0, 1 }, Points { 0, 1 }));
    QCOMPARE(mPlot->legend->itemCount(), 1);
    const auto own = rect->addLegend();
    QCOMPARE(mPlot->legend->itemCount(), 0);
    QCOMPARE(own->itemCount(), 1);
}

void TestLegendPlacement::aRemovedRectGivesTheNextRowsToThePlot()
{
    mPlot->setAxisRectGrid(2, 1);
    const auto second = mPlot->axisRect(1, 0);
    const auto own = second->addLegend();
    second->line(Points { 0, 1 }, Points { 0, 1 });
    own.remove();
    QVERIFY(!second->legend());
    const auto line = second->line(Points { 0, 1 }, Points { 0, 1 });
    QVERIFY(mPlot->legend->hasItemWithPlottable(line));
    second->addLegend();
    second.remove();
    mPlot->replot();
    QCOMPARE(mPlot->legend->itemCount(), 0);
}

void TestLegendPlacement::aPlotWithoutALegendDoesNotTakeTheRects()
{
    mPlot->legend.remove();
    QVERIFY(!mPlot->legend);
    const auto own = mPlot->axisRect()->addLegend();
    QVERIFY(own);
    QVERIFY(!mPlot->legend);
    QCOMPARE(own->itemCount(), 0);
    mPlot->axisRect()->line(Points { 0, 1 }, Points { 0, 1 });
    QCOMPARE(own->itemCount(), 1);
}
