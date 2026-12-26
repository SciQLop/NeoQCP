#include "test-axisrect-grid.h"

#include "../retire-helper.h"

#include <vector>

#include "qcustomplot.h"

namespace
{
int gMisuses = 0;

void recordMisuse(const char*, const char*)
{
    ++gMisuses;
}
} // namespace

void TestAxisRectGrid::init()
{
    gMisuses = 0;
    qcp::setMisuseHandler(recordMisuse);
    mPlot = new QCustomPlot;
    mPlot->resize(400, 400);
    mPlot->show();
}

void TestAxisRectGrid::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    qcp::setMisuseHandler(nullptr);
}

//! One layout pass at \a size: a shown plot's viewport follows its widget.
void TestAxisRectGrid::renderOnce(QSize size)
{
    mPlot->resize(size);
    mPlot->setViewport(mPlot->rect());
    mPlot->replot();
}

//! Replots until two rounds leave every rect's inner edges where they were: alignment has settled.
void TestAxisRectGrid::settle()
{
    const auto edges = [this]
    {
        QList<int> result;
        for (const QCPHandle<QCPAxisRect>& rect : mPlot->axisRects())
            result << rect->left() << rect->top() << rect->right() << rect->bottom();
        return result;
    };
    QList<int> previous = edges();
    for (int round = 0; round < 4; ++round)
    {
        mPlot->replot();
        const QList<int> current = edges();
        if (current == previous)
            return;
        previous = current;
    }
}

void TestAxisRectGrid::aGridKeepsTheFirstRect()
{
    QCPAxisRect* const first = mPlot->axisRect().get();
    QCPGraph* const graph = mPlot->addGraph();
    graph->setData({ 0.0, 1.0 }, { 0.0, 1.0 });
    mPlot->setTheme(QCPTheme::dark(mPlot));

    mPlot->setAxisRectGrid(2, 3);

    QCOMPARE(mPlot->axisRectCount(), 6);
    QCOMPARE(mPlot->axisRect(0, 0).get(), first);
    QCOMPARE(first->graphs().size(), 1);
    QCOMPARE(first->graphs().first().get(), graph);

    const auto rects = mPlot->axisRects();
    QCOMPARE(rects.size(), 6);
    QVERIFY(rects.at(4) == mPlot->axisRect(1, 1));

    const QColor foreground = mPlot->theme()->foreground();
    for (const QCPHandle<QCPAxisRect>& rect : rects)
    {
        for (QCPAxis::AxisType type :
             { QCPAxis::atBottom, QCPAxis::atLeft, QCPAxis::atTop, QCPAxis::atRight })
        {
            QCOMPARE(rect->axisCount(type), first->axisCount(type));
            QCOMPARE(rect->axis(type)->visible(), first->axis(type)->visible());
            QCOMPARE(rect->axis(type)->layer()->name(), QStringLiteral("axes"));
            QCOMPARE(rect->axis(type)->grid()->layer()->name(), QStringLiteral("grid"));
        }
        QVERIFY(rect->xAxis());
        QVERIFY(rect->yAxis());
        QCOMPARE(rect->xAxis()->tickLabelColor(), foreground);
        QCOMPARE(rect->yAxis()->tickLabelColor(), foreground);
        QCOMPARE(rect->layer()->name(), QStringLiteral("background"));
    }

    auto* const inset = new QCPAxisRect(mPlot, true);
    QVERIFY(first->insetLayout()->addElement(std::unique_ptr<QCPAxisRect>(inset),
                                     QRectF(0.1, 0.1, 0.3, 0.3)));
    QCOMPARE(first->insetLayout()->elementCount(), 2); // the legend and the added rect
    QCOMPARE(mPlot->axisRectCount(), 7);
    QCOMPARE(mPlot->axisRects().size(), 7);
    QVERIFY(mPlot->axisRects().at(4) == mPlot->axisRect(1, 1));
    QVERIFY(mPlot->axisRects().last() == QCPHandle<QCPAxisRect>(inset));
}

void TestAxisRectGrid::stretchFactorsApply()
{
    mPlot->setAxisRectGrid(2, 1, { .rowStretch = { 1.0, 0.35 } });
    renderOnce({ 400, 600 });

    QCPAxisRect* const top = mPlot->axisRect(0, 0).get();
    QCPAxisRect* const bottom = mPlot->axisRect(1, 0).get();
    QVERIFY(qAbs(top->outerRect().height() - bottom->outerRect().height() / 0.35) <= 2);

    // A missing entry is 1 (M9), and a kept row keeps its rect.
    mPlot->setAxisRectGrid(2, 1, { .rowStretch = { 2.0 } });
    renderOnce({ 400, 600 });
    QCOMPARE(mPlot->axisRect(0, 0).get(), top);
    QVERIFY(qAbs(top->outerRect().height() - 2.0 * bottom->outerRect().height()) <= 2);

    // A list longer than the grid is misuse, and nothing changed.
    const int before = gMisuses;
    mPlot->setAxisRectGrid(1, 1, { .rowStretch = { 1.0, 2.0 } });
    QCOMPARE(gMisuses, before + 1);
    QCOMPARE(mPlot->axisRectCount(), 2);
}

void TestAxisRectGrid::aSecondCallGrowsAndShrinks()
{
    mPlot->setInteractions(QCP::iRangeDrag);
    mPlot->setAxisRectGrid(3, 1);
    const QCPHandle<QCPAxisRect> rect = mPlot->axisRect(2, 0);
    const QCPHandle<QCPGraph> graph
        = rect->add<QCPGraph>(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 });
    const QCPHandle<QCPItemText> item = rect->add<QCPItemText>();
    const QCPHandle<QCPColorMap> map
        = rect->colorMap(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 },
                         std::vector<double> { 0.0, 1.0, 2.0, 3.0 });
    const QCPHandle<QCPColorScale> scale = rect->colorScale();
    auto* const insetRect = new QCPAxisRect(mPlot, true);
    QVERIFY(rect->insetLayout()->addElement(std::unique_ptr<QCPAxisRect>(insetRect),
                                    QRectF(0.1, 0.1, 0.4, 0.4)));
    const QCPHandle<QCPAxisRect> inset(insetRect);
    const QCPHandle<QCPGraph> insetGraph
        = inset->add<QCPGraph>(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 });
    QVERIFY(rect);
    QVERIFY(graph);
    QVERIFY(item);
    QVERIFY(map);
    QVERIFY(scale);
    QVERIFY(inset);
    QVERIFY(insetGraph);
    QCOMPARE(mPlot->legend->itemCount(), 3); // the graph, the colour map and the inset's graph

    // The legend ends up in the rect the next call removes.
    QVERIFY(rect->insetLayout()->addElement(mPlot->legend, Qt::AlignRight | Qt::AlignTop));

    // A drag in progress on that rect when it goes away.
    renderOnce({ 400, 600 });
    const QPoint pressed((rect->left() + rect->right()) / 2, (rect->top() + rect->bottom()) / 2);
    QTest::mousePress(mPlot, Qt::LeftButton, Qt::NoModifier, pressed);
    QTest::mouseMove(mPlot, pressed + QPoint(12, 8));

    mPlot->setAxisRectGrid(2, 1);
    QTest::mouseMove(mPlot, pressed + QPoint(24, 16));
    QTest::mouseRelease(mPlot, Qt::LeftButton, Qt::NoModifier, pressed + QPoint(24, 16));
    runDeferredDeletes(); // what the dropped rect held left at once and is freed after the call

    QVERIFY(!rect);
    QVERIFY(!graph);
    QVERIFY(!item);
    QVERIFY(!map);
    QVERIFY(!scale);
    QVERIFY(!inset);
    QVERIFY(!insetGraph);
    QCOMPARE(mPlot->axisRectCount(), 2);
    QVERIFY(mPlot->legend);
    QCOMPARE(mPlot->legend->layout().get(), mPlot->axisRect(0, 0)->insetLayout().get());
    QCOMPARE(mPlot->legend->itemCount(), 0);

    renderOnce({ 400, 400 });
    const QPixmap exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 150) });
    QVERIFY(!exported.isNull());
    QVERIFY(!exported.toImage().isNull());

    mPlot->setAxisRectGrid(2, 2);
    QCOMPARE(mPlot->axisRectCount(), 4);
}

void TestAxisRectGrid::aSlotDeletingDroppedContentsIsSafe()
{
    mPlot->setAxisRectGrid(2, 1);
    const QCPHandle<QCPAxisRect> dropped = mPlot->axisRect(1, 0);
    const QCPHandle<QCPAxisRect> kept = mPlot->axisRect(0, 0);
    const QCPHandle<QCPGraph> first = dropped->add<QCPGraph>(std::vector<double> { 0.0, 1.0 },
                                                             std::vector<double> { 0.0, 1.0 });
    const QCPHandle<QCPGraph> second = dropped->add<QCPGraph>(std::vector<double> { 0.0, 1.0 },
                                                              std::vector<double> { 0.0, 1.0 });
    const QCPHandle<QCPGraph> survivor
        = kept->add<QCPGraph>(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 });
    QVERIFY(first);
    QVERIFY(second);
    QVERIFY(survivor);

    // The dropped contents leave the plot at once and are freed after the call: the slot on the
    // first one's destroyed() runs with that free, when the rect it was drawn in is already gone.
    connect(first.get(), &QObject::destroyed, mPlot,
            [this, &second, &survivor]
            {
                if (second)
                    mPlot->removePlottable(second);
                if (survivor)
                    mPlot->removePlottable(survivor);
            });

    mPlot->setAxisRectGrid(1, 1);
    runDeferredDeletes(); // what the dropped rect held leaves at once and is freed after the call
    // The plottable the slot removed in turn waits for the next turn of the event loop.
    runDeferredDeletes();

    QVERIFY(!first);
    QVERIFY(!second);
    QVERIFY(!survivor);
    QCOMPARE(mPlot->axisRectCount(), 1);
    QVERIFY(mPlot->axisRect(0, 0));
}

void TestAxisRectGrid::aDeferredSlotThatDeletesThePlotIsSafe()
{
    mPlot->setAxisRectGrid(2, 1);
    int delivered = 0;
    connect(mPlot->plotLayout().get(), &QCPLayoutGrid::rowStretchFactorsChanged, mPlot,
            [this, &delivered](const QList<double>&)
            {
                ++delivered;
                QCustomPlot* const doomed = mPlot;
                mPlot = nullptr;
                delete doomed;
            });

    mPlot->setAxisRectGrid(2, 2, { .rowStretch = { 1.0, 2.0 } });

    QCOMPARE(delivered, 1);
    QVERIFY(!mPlot);
}

void TestAxisRectGrid::aDeferredSlotReenteringIsDeferred()
{
    mPlot->setAxisRectGrid(2, 1);
    int calls = 0;
    connect(mPlot->plotLayout().get(), &QCPLayoutGrid::rowStretchFactorsChanged, mPlot,
            [this, &calls](const QList<double>&)
            {
                ++calls;
                mPlot->setAxisRectGrid(1, 1);
            });

    mPlot->setAxisRectGrid(2, 2, { .rowStretch = { 1.0, 2.0 } });

    // The signal came after the walk: the grid it built is the one the slot then shrinks. A
    // delivery in the middle of the walk would be refilled by the walk's own remaining steps.
    QVERIFY(calls >= 1);
    QCOMPARE(mPlot->axisRectCount(), 1);
    QVERIFY(mPlot->axisRect(0, 0));
}

void TestAxisRectGrid::aHoleDoesNotMoveKeptRects()
{
    mPlot->setAxisRectGrid(2, 2);
    const QCPHandle<QCPAxisRect> topRight = mPlot->axisRect(0, 1);
    const QCPHandle<QCPAxisRect> bottomRight = mPlot->axisRect(1, 1);
    mPlot->axisRect(0, 0).remove();
    mPlot->axisRect(1, 0).remove();
    QCOMPARE(mPlot->axisRectCount(), 2);

    mPlot->setAxisRectGrid(2, 2, { .columnStretch = { 2.0, 1.0 } });

    QCOMPARE(mPlot->axisRectCount(), 4);
    QCOMPARE(mPlot->axisRect(0, 1).get(), topRight.get());
    QCOMPARE(mPlot->axisRect(1, 1).get(), bottomRight.get());
    QCOMPARE(mPlot->plotLayout()->columnStretchFactors(), (QList<double> { 2.0, 1.0 }));
}

void TestAxisRectGrid::aLegendTheUserTookOutStaysOut()
{
    std::unique_ptr<QCPLayoutElement> taken
        = mPlot->axisRect()->insetLayout()->take(QCPHandle<QCPLayoutElement>(mPlot->legend.get()));
    QVERIFY(taken);
    QVERIFY(!taken->layout());

    mPlot->setAxisRectGrid(2, 1);

    // Only a legend rescued from a dropped rect goes back in.
    QVERIFY(!mPlot->legend);
    QVERIFY(!taken->layout());
}

void TestAxisRectGrid::aDeletedPlotLayoutIsBuiltAgain()
{
    mPlot->plotLayout().remove();
    QCOMPARE(mPlot->axisRectCount(), 0);

    const int before = gMisuses;
    mPlot->setAxisRectGrid(2, 1);

    QCOMPARE(gMisuses, before);
    QCOMPARE(mPlot->axisRectCount(), 2);
    QVERIFY(mPlot->axisRect(1, 0));
}

void TestAxisRectGrid::aDestroyedSlotFindsTheDroppedRectAlreadyOutOfThePlot()
{
    mPlot->setAxisRectGrid(2, 1);
    QCPHandle<QCPAxisRect> dropped = mPlot->axisRect(1, 0);
    const QCPHandle<QCPGraph> graph = dropped->add<QCPGraph>(std::vector<double> { 0.0, 1.0 },
                                                             std::vector<double> { 0.0, 1.0 });
    QVERIFY(graph);
    // The rect leaves the plot at once and is freed after the call, so its destroyed() slot runs
    // once the walk is over and the plot holds the new grid: the rect is out of the plot, and the
    // handle already dead.
    int reached = 0;
    int rectsInSlot = 0;
    bool heldInSlot = true;
    connect(dropped.get(), &QObject::destroyed, mPlot,
            [this, &dropped, &reached, &rectsInSlot, &heldInSlot]
            {
                ++reached;
                rectsInSlot = mPlot->axisRectCount();
                heldInSlot = bool(dropped);
            });

    const int before = gMisuses;
    mPlot->setAxisRectGrid(1, 1);

    QCOMPARE(reached, 0); // the rect only left, its free has not come yet
    QCOMPARE(mPlot->axisRectCount(), 1);
    runDeferredDeletes(); // the rect goes, and its contents leave with it
    runDeferredDeletes(); // ... and those are freed on the next turn

    QCOMPARE(reached, 1);
    QCOMPARE(rectsInSlot, 1);
    QVERIFY(!heldInSlot);
    QVERIFY(!dropped);
    QVERIFY(!graph);
    QCOMPARE(gMisuses, before);
    QVERIFY(mPlot->axisRect(0, 0));
}

void TestAxisRectGrid::aDestroyedSlotRunsAfterTheCall()
{
    mPlot->setAxisRectGrid(2, 1);
    const QCPHandle<QCPAxisRect> dropped = mPlot->axisRect(1, 0);
    QVERIFY(dropped);
    int reentered = 0;
    connect(dropped.get(), &QObject::destroyed, mPlot,
            [this, &reentered]
            {
                ++reentered;
                mPlot->setAxisRectGrid(1, 1);
            });

    const int before = gMisuses;
    mPlot->setAxisRectGrid(1, 1);
    QCOMPARE(reentered, 0);

    // The rect is freed after the call, so its slot re-enters a plot that is not changing its grid
    // any more: a fresh call, not a re-entry the guard has to refuse.
    runDeferredDeletes();

    QCOMPARE(reentered, 1);
    QCOMPARE(gMisuses, before);
    QCOMPARE(mPlot->axisRectCount(), 1);
    QVERIFY(mPlot->axisRect(0, 0));
}

void TestAxisRectGrid::aDestroyedSlotMayDeleteThePlot()
{
    mPlot->setAxisRectGrid(2, 1);
    const QCPHandle<QCPAxisRect> dropped = mPlot->axisRect(1, 0);
    QVERIFY(dropped);
    connect(dropped.get(), &QObject::destroyed, mPlot,
            [this]
            {
                QCustomPlot* const plot = mPlot;
                mPlot = nullptr;
                delete plot;
            });

    // The rect is freed after the call, so the walk is over when the slot runs; the plot the slot
    // deletes must still come down cleanly with the rect already out of it.
    mPlot->setAxisRectGrid(1, 1);
    QVERIFY(mPlot);
    runDeferredDeletes();

    QVERIFY(!mPlot);
}

void TestAxisRectGrid::columnsAndRowsAlign()
{
    mPlot->setAxisRectGrid(2, 2);
    // Wide tick labels on one rect of the column widen only its own left margin.
    mPlot->axisRect(0, 0)->yAxis()->setRange(0, 1e9);
    // A visible top axis on one rect of the row asks for a top margin only there.
    QCPAxis* const topAxis = mPlot->axisRect(0, 0)->axis(QCPAxis::atTop);
    topAxis->setVisible(true);
    topAxis->setTickLabels(true);
    topAxis->setLabel(QStringLiteral("top axis label"));
    renderOnce({ 400, 400 });
    settle();

    QCPAxisRect* const topLeft = mPlot->axisRect(0, 0).get();
    QCPAxisRect* const bottomLeft = mPlot->axisRect(1, 0).get();
    QCPAxisRect* const topRight = mPlot->axisRect(0, 1).get();

    QCOMPARE(topLeft->left(), bottomLeft->left());
    QCOMPARE(topLeft->top(), topRight->top());

    // Without the row group each rect keeps its own top margin: a lone rect, with no label, has
    // its data area higher up.
    QCustomPlot baseline;
    baseline.resize(400, 400);
    baseline.setViewport(baseline.rect());
    baseline.replot();
    QVERIFY(baseline.axisRect()->top() < topLeft->top());
}

void TestAxisRectGrid::misuseIsRefused()
{
    const int before = gMisuses;

    mPlot->setAxisRectGrid(0, 1);
    QCOMPARE(gMisuses, before + 1);
    QCOMPARE(mPlot->axisRectCount(), 1);

    mPlot->setAxisRectGrid(1, -1);
    QCOMPARE(gMisuses, before + 2);
    QCOMPARE(mPlot->axisRectCount(), 1);

    mPlot->setAxisRectGrid(2, 1, { .rowStretch = { 1.0, 2.0 } });
    QCOMPARE(mPlot->axisRectCount(), 2);
    const QList<double> rows = mPlot->plotLayout()->rowStretchFactors();
    const QList<double> columns = mPlot->plotLayout()->columnStretchFactors();
    int reported = gMisuses;
    for (const double bad : { 0.0, -1.0, qQNaN() })
    {
        QCPAxisRectGridOptions options;
        options.rowStretch = { bad, 1.0 };
        mPlot->setAxisRectGrid(2, 1, options);
        QCOMPARE(gMisuses, reported + 1);
        QCOMPARE(mPlot->axisRectCount(), 2);
        QCOMPARE(mPlot->plotLayout()->rowStretchFactors(), rows);
        ++reported;

        options = { };
        options.columnStretch = { bad };
        mPlot->setAxisRectGrid(2, 1, options);
        QCOMPARE(gMisuses, reported + 1);
        QCOMPARE(mPlot->axisRectCount(), 2);
        QCOMPARE(mPlot->plotLayout()->columnStretchFactors(), columns);
        ++reported;
    }

    const QCPHandle<QCPTextElement> text = mPlot->add<QCPTextElement>(0, 1);
    QVERIFY(text);
    mPlot->setAxisRectGrid(2, 1);
    QCOMPARE(gMisuses, reported + 1);
    QCOMPARE(mPlot->axisRectCount(), 2);

    QVERIFY(!mPlot->axisRect(5, 0));
    QCOMPARE(gMisuses, reported + 2);
    QCOMPARE(mPlot->axisRectCount(), 2);
}

void TestAxisRectGrid::shareXLinksEachColumn()
{
    // P-2: each column's bottom axes follow the bottom rect's, which keeps the column's labels.
    mPlot->setAxisRectGrid(2, 2, { .shareX = true });
    for (int column = 0; column < 2; ++column)
    {
        QCPAxis* source = mPlot->axisRect(1, column)->xAxis().get();
        QCPAxis* follower = mPlot->axisRect(0, column)->xAxis().get();
        QCOMPARE(follower->linkSource(), source);
        QVERIFY(follower->isIdentityFollower());
        QVERIFY(!follower->tickLabels());
        QVERIFY(source->tickLabels());
    }
    mPlot->axisRect(0, 0)->xAxis()->setRange(3, 7);
    QCOMPARE(mPlot->axisRect(1, 0)->xAxis()->range(), QCPRange(3, 7));
    QVERIFY(mPlot->axisRect(1, 1)->xAxis()->range() != QCPRange(3, 7)); // columns are independent
    QVERIFY(mPlot->axisRect(0, 0)->yAxis()->linkSource() == nullptr); // y is not shared
    QCOMPARE(gMisuses, 0);
}

void TestAxisRectGrid::shareYLinksEachRow()
{
    mPlot->setAxisRectGrid(2, 2, { .shareY = true });
    for (int row = 0; row < 2; ++row)
    {
        QCPAxis* source = mPlot->axisRect(row, 0)->yAxis().get();
        QCPAxis* follower = mPlot->axisRect(row, 1)->yAxis().get();
        QCOMPARE(follower->linkSource(), source);
        QVERIFY(!follower->tickLabels());
        QVERIFY(source->tickLabels());
    }
    mPlot->axisRect(0, 1)->yAxis()->setScale(QCPScale::log()); // a shared axis shares its scale
    QCOMPARE(mPlot->axisRect(0, 0)->yAxis()->scale(), QCPScale::log());
    QCOMPARE(mPlot->axisRect(1, 0)->yAxis()->scale(), QCPScale::linear());
    QCOMPARE(gMisuses, 0);
}

void TestAxisRectGrid::dragAndZoomMoveTheColumn_data()
{
    QTest::addColumn<QCPScale>("scale");
    QTest::newRow("linear") << QCPScale::linear();
    QTest::newRow("log") << QCPScale::log();
    QTest::newRow("symlog") << QCPScale::symlog(2);
}

void TestAxisRectGrid::dragAndZoomMoveTheColumn()
{
    // Review Focus 4, a guard (a follower's drags go through its source once linked: M3).
    QFETCH(QCPScale, scale);
    mPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
    mPlot->setAxisRectGrid(2, 1, { .shareX = true });
    QCPAxisRect* top = mPlot->axisRect(0, 0).get();
    QCPAxisRect* bottom = mPlot->axisRect(1, 0).get();
    bottom->xAxis()->setScale(scale);
    bottom->xAxis()->setRange(1, 100);
    renderOnce(QSize(400, 400));
    settle();
    QCOMPARE(top->xAxis()->scale(), scale);

    const QPoint start = top->rect().center();
    QTest::mousePress(mPlot, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(mPlot, start + QPoint(40, 0));
    QTest::mouseRelease(mPlot, Qt::LeftButton, Qt::NoModifier, start + QPoint(40, 0));
    QVERIFY(bottom->xAxis()->range() != QCPRange(1, 100));
    QCOMPARE(top->xAxis()->range(), bottom->xAxis()->range());

    const QCPRange beforeZoom = bottom->xAxis()->range();
    QWheelEvent wheel(QPointF(top->rect().center()), mPlot->mapToGlobal(top->rect().center()),
                      QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                      false);
    QCoreApplication::sendEvent(mPlot, &wheel);
    QVERIFY(bottom->xAxis()->range() != beforeZoom);
    QCOMPARE(top->xAxis()->range(), bottom->xAxis()->range());
    QVERIFY(std::isfinite(top->xAxis()->range().lower)
            && std::isfinite(top->xAxis()->range().upper));
}

void TestAxisRectGrid::aSecondCallReshares()
{
    // P-5, M2: unsharing removes the grid's links and shows the labels the grid hid, never a
    // label the user hid.
    mPlot->setAxisRectGrid(2, 2);
    QCPAxis* userHidden = mPlot->axisRect(0, 1)->xAxis().get(); // a follower-to-be the user hid
    userHidden->setTickLabels(false);
    mPlot->setAxisRectGrid(2, 2, { .shareX = true });
    QCOMPARE(userHidden->linkSource(), mPlot->axisRect(1, 1)->xAxis().get());
    QVERIFY(!mPlot->axisRect(0, 0)->xAxis()->tickLabels());
    mPlot->setAxisRectGrid(2, 2);
    QVERIFY(mPlot->axisRect(0, 0)->xAxis()->tickLabels()); // the grid hid it: shown again
    for (int column = 0; column < 2; ++column)
        QCOMPARE(mPlot->axisRect(0, column)->xAxis()->linkSource(), nullptr);
    QVERIFY(!userHidden->tickLabels()); // the user hid it before the share: it stays hidden
    mPlot->axisRect(0, 0)->xAxis()->setRange(3, 7);
    QVERIFY(mPlot->axisRect(1, 0)->xAxis()->range() != QCPRange(3, 7));
    QCOMPARE(gMisuses, 0);
}

void TestAxisRectGrid::sharingAndAFrame()
{
    // C4: sharing composes with setFrame() in both orders, and unsharing restores the
    // frame's own link.
    mPlot->setAxisRectGrid(2, 1, { .shareX = true });
    QCPAxisRect* top = mPlot->axisRect(0, 0).get();
    QCPAxisRect* bottom = mPlot->axisRect(1, 0).get();
    top->setFrame();
    QCOMPARE(top->axis(QCPAxis::atTop)->linkSource(), bottom->xAxis().get());
    QCOMPARE(gMisuses, 0);
    mPlot->setAxisRectGrid(2, 1);
    QCOMPARE(top->xAxis()->linkSource(), nullptr);
    QCOMPARE(gMisuses, 0);

    // An axis handed over while another is shared returns to its own source, not the grid's.
    QCustomPlot three;
    three.setAxisRectGrid(3, 1);
    QCPAxis* r0 = three.axisRect(0, 0)->xAxis().get();
    QCPAxis* r1 = three.axisRect(1, 0)->xAxis().get();
    r1->linkTo(QCPHandle<QCPAxis>(r0));
    three.setAxisRectGrid(3, 1, { .shareX = true });
    QCOMPARE(r1->linkSource(), three.axisRect(2, 0)->xAxis().get());
    three.setAxisRectGrid(3, 1);
    QCOMPARE(r1->linkSource(), r0);
    QCOMPARE(r0->linkSource(), nullptr);
    QCOMPARE(gMisuses, 0);

    QCustomPlot other;
    other.axisRect()->setFrame();
    other.setAxisRectGrid(2, 1, { .shareX = true });
    QCPAxisRect* first = other.axisRect(0, 0).get();
    QCPAxisRect* second = other.axisRect(1, 0).get();
    QCOMPARE(first->xAxis()->linkSource(), second->xAxis().get());
    QCOMPARE(first->axis(QCPAxis::atTop)->linkSource(), second->xAxis().get());
    other.setAxisRectGrid(2, 1);
    QCOMPARE(first->xAxis()->linkSource(), nullptr);
    QCOMPARE(first->axis(QCPAxis::atTop)->linkSource(), first->xAxis().get());
    QCOMPARE(gMisuses, 0);
}

void TestAxisRectGrid::aShareThatWouldBreakAMappedLinkIsRefused()
{
    // A top axis in other units follows the bottom axis through functions: sharing that bottom axis
    // would replace the link. The call is refused whole: one report, nothing changed.
    mPlot->setAxisRectGrid(2, 1);
    QCPAxisRect* top = mPlot->axisRect(0, 0).get();
    QCPAxis* units = top->axis(QCPAxis::atTop).get();
    units->linkTo(top->xAxis(), [](double v) { return 2 * v; }, [](double v) { return v / 2; });
    gMisuses = 0;
    mPlot->setAxisRectGrid(2, 1, { .shareX = true });
    QCOMPARE(gMisuses, 1);
    QCOMPARE(top->xAxis()->linkSource(), nullptr);
    QVERIFY(top->xAxis()->tickLabels());
    QCOMPARE(units->linkSource(), top->xAxis().get());
    QCOMPARE(mPlot->axisRectCount(), 2);

    // A bottom axis the user linked to the top one: sharing would turn the link round.
    QCustomPlot reversed;
    reversed.setAxisRectGrid(2, 1);
    QCPAxis* upper = reversed.axisRect(0, 0)->xAxis().get();
    QCPAxis* lower = reversed.axisRect(1, 0)->xAxis().get();
    lower->linkTo(QCPHandle<QCPAxis>(upper));
    gMisuses = 0;
    reversed.setAxisRectGrid(2, 1, { .shareX = true });
    QCOMPARE(gMisuses, 1);
    QVERIFY(upper->tickLabels());
    QCOMPARE(upper->linkSource(), nullptr);
    QCOMPARE(lower->linkSource(), upper);
}

void TestAxisRectGrid::aGrowingShareIsCheckedToo()
{
    // Growing from the default rect: the new cells do not exist yet when the call checks its
    // shares, and the kept rect's axes must be checked all the same.
    const auto twice = [](double v) { return 2 * v; };
    const auto half = [](double v) { return v / 2; };

    QCPAxisRect* kept = mPlot->axisRect().get();
    QCPAxis* units = kept->axis(QCPAxis::atTop).get();
    units->linkTo(kept->xAxis(), twice, half);
    gMisuses = 0;
    mPlot->setAxisRectGrid(2, 1, { .shareX = true });
    QCOMPARE(gMisuses, 1);
    QCOMPARE(mPlot->axisRectCount(), 1);
    QCOMPARE(units->linkSource(), kept->xAxis().get());

    QCustomPlot follower;
    QCPAxis* x = follower.axisRect()->xAxis().get();
    x->linkTo(follower.axisRect()->axis(QCPAxis::atTop), twice, half);
    gMisuses = 0;
    follower.setAxisRectGrid(2, 1, { .shareX = true });
    QCOMPARE(gMisuses, 1);
    QCOMPARE(follower.axisRectCount(), 1);
    QVERIFY(!x->isIdentityFollower());

    QCustomPlot source;
    QCPAxis* y = source.axisRect()->yAxis().get();
    y->linkTo(source.axisRect()->axis(QCPAxis::atRight), twice, half);
    gMisuses = 0;
    source.setAxisRectGrid(1, 2, { .shareY = true });
    QCOMPARE(gMisuses, 1);
    QCOMPARE(source.axisRectCount(), 1);
}

void TestAxisRectGrid::unsharingKeepsALinkTheUserMade()
{
    // The user relinked a shared axis: it is theirs now, and the next call leaves it alone.
    mPlot->setAxisRectGrid(2, 1, { .shareX = true });
    QCPAxisRect* top = mPlot->axisRect(0, 0).get();
    QCPAxis* x = top->xAxis().get();
    QCPAxis* units = top->axis(QCPAxis::atTop).get();
    x->linkTo(
        QCPHandle<QCPAxis>(units), [](double v) { return 2 * v; }, [](double v) { return v / 2; });
    mPlot->setAxisRectGrid(2, 1);
    QCOMPARE(x->linkSource(), units);
}

void TestAxisRectGrid::aGroupSignalWaitsForTheGrid()
{
    // The grid's own group takes the rect's left side from the user's group: the user's group
    // reports it after the grid is built, not in the middle of it.
    const QPointer<QCPAlignmentGroup> user
        = QCPAlignmentGroup::create({ mPlot->axisRect() }, QCP::msLeft);
    QVERIFY(user);
    bool fired = false;
    connect(user.data(), &QCPAlignmentGroup::membersChanged, this,
            [&]
            {
                if (fired)
                    return;
                fired = true;
                mPlot->setAxisRectGrid(2, 1);
            });
    gMisuses = 0;
    mPlot->setAxisRectGrid(2, 1);
    QVERIFY(fired);
    QCOMPARE(gMisuses, 0);
}

// The legend sits in a rect the new grid drops, and no kept cell is left to rescue it into: it goes
// down with its rect, and nothing of the plot keeps pointing at it.
void TestAxisRectGrid::aLegendWithNoKeptCellGoesWithItsDroppedRect()
{
    const QPointer<QCPLegend> legend = mPlot->legend.get();
    QVERIFY(legend);

    mPlot->setAxisRectGrid(1, 2);
    QCPAxisRect* dropped = mPlot->axisRect(0, 1).get();
    QVERIFY(dropped);
    QVERIFY(dropped->insetLayout()->addElement(QCPHandle<QCPLayoutElement>(legend.data()),
                                               Qt::AlignRight | Qt::AlignTop));
    QCOMPARE(legend->layout(), dropped->insetLayout().get());

    mPlot->plotLayout()->removeAt(0); // the kept cell goes: there is no home to rescue into
    const int before = gMisuses;
    mPlot->setAxisRectGrid(1, 1);

    runDeferredDeletes(); // the rect and its legend leave at once and are freed after the call
    QVERIFY2(!legend, "the legend outlived the only rect that held it");
    QVERIFY(!mPlot->legend);
    QCOMPARE(gMisuses, before);
    mPlot->replot();
    QCOMPARE(mPlot->axisRectCount(), 1);
}
