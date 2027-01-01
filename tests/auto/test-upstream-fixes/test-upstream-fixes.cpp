#include "test-upstream-fixes.h"
#include <QtWidgets/qtestsupport_widgets.h>
#include <qcp.h>

namespace
{
int redPixels(const QImage& img, const QRect& where)
{
    int red = 0;
    const QRect area = where & img.rect();
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
        {
            const QColor c = img.pixelColor(x, y);
            red += c.red() > 150 && c.green() < 120 && c.blue() < 120;
        }
    return red;
}

QImage imageOf(QCustomPlot* plot)
{
    return plot->toPixmap().toImage();
}

void click(QCustomPlot* plot, const QPointF& at)
{
    const QPointF global = plot->mapToGlobal(at);
    QMouseEvent press(QEvent::MouseButtonPress, at, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(plot, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, at, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(plot, &release);
}

template <typename Item>
void place(Item* item, std::initializer_list<QCPItemPosition*> positions)
{
    double at = 1e9;
    for (QCPItemPosition* position : positions)
        position->setCoords(at *= 2, at);
    item->selectTest(QPointF(5, 5), false);
}
}

void TestUpstreamFixes::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
}

void TestUpstreamFixes::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestUpstreamFixes::removedPlottableLeavesEveryLegend()
{
    auto* second = new QCPLegend;
    mPlot->axisRect()->insetLayout()->addElement(second, Qt::AlignLeft | Qt::AlignTop);
    second->setLayer("legend");
    QCPGraph* removed = mPlot->addGraph();
    QCPGraph* kept = mPlot->addGraph();
    removed->addToLegend(second);
    kept->addToLegend(second);
    mPlot->removePlottable(removed);
    QCOMPARE(second->itemCount(), 1);
    QVERIFY(second->hasItemWithPlottable(kept));
    imageOf(mPlot);
}

void TestUpstreamFixes::itemsOfAnAxisRectWithAnItemOnNoAxis()
{
    auto* free = new QCPItemText(mPlot);
    free->setClipAxisRect(nullptr);
    free->position->setType(QCPItemPosition::ptAbsolute);
    free->position->setAxes(nullptr, nullptr);
    free->position->setAxisRect(nullptr);
    auto* onAxes = new QCPItemText(mPlot);
    QCOMPARE(mPlot->axisRect()->items(), QList<QCPAbstractItem*> { onAxes });
}

void TestUpstreamFixes::clickReachesWhatLiesBehindAnUnselectableKind()
{
    mPlot->setInteractions(QCP::iSelectItems);
    mPlot->xAxis->setRange(0, 5);
    mPlot->yAxis->setRange(0, 5);
    auto* behind = new QCPItemRect(mPlot);
    behind->setBrush(Qt::yellow);
    behind->topLeft->setCoords(0, 5);
    behind->bottomRight->setCoords(5, 0);
    QCPGraph* inFront = mPlot->addGraph();
    inFront->setData({ 0, 5 }, { 2.5, 2.5 });
    mPlot->addLayer("top");
    inFront->setLayer("top");
    mPlot->show();
    QVERIFY(QTest::qWaitForWindowExposed(mPlot));
    mPlot->replot();
    const QPointF at(mPlot->xAxis->coordToPixel(2.5), mPlot->yAxis->coordToPixel(2.5));
    click(mPlot, at);
    QVERIFY(behind->selected());
    QVERIFY(!inFront->selected());
    mPlot->setInteractions(QCP::iSelectItems | QCP::iSelectPlottables);
    click(mPlot, at);
    QVERIFY(inFront->selected());
    QVERIFY(!behind->selected());
}

void TestUpstreamFixes::clickOnASelectedLabelWithALargerFont()
{
    auto* label = new QCPItemText(mPlot);
    label->setText("Selected");
    label->position->setType(QCPItemPosition::ptAbsolute);
    label->position->setCoords(200, 150);
    QFont font;
    font.setPixelSize(10);
    label->setFont(font);
    font.setPixelSize(60);
    label->setSelectedFont(font);
    const QPointF nearTheTop(200, 130);
    QVERIFY(label->selectTest(nearTheTop, false) > mPlot->selectionTolerance());
    label->setSelected(true);
    QVERIFY(label->selectTest(nearTheTop, false) < mPlot->selectionTolerance());
}

void TestUpstreamFixes::hugeRangesOfTheTickers_data()
{
    QTest::addColumn<QSharedPointer<QCPAxisTicker>>("ticker");
    QTest::newRow("plain") << QSharedPointer<QCPAxisTicker>(new QCPAxisTicker);
    QTest::newRow("time") << QSharedPointer<QCPAxisTicker>(new QCPAxisTickerTime);
    QTest::newRow("date") << QSharedPointer<QCPAxisTicker>(new QCPAxisTickerDateTime);
    QTest::newRow("pi") << QSharedPointer<QCPAxisTicker>(new QCPAxisTickerPi);
}

void TestUpstreamFixes::hugeRangesOfTheTickers()
{
    QFETCH(QSharedPointer<QCPAxisTicker>, ticker);
    mPlot->xAxis->setTicker(ticker);
    for (const QCPRange& range : { QCPRange(0, 1e-12), QCPRange(-1e15, 1e15), QCPRange(1e15, 1.1e15),
                                   QCPRange(0, 1e200), QCPRange(1e9, 1e9 + 2) })
    {
        mPlot->xAxis->setRange(range);
        imageOf(mPlot);
    }
}

void TestUpstreamFixes::hugeTimesAreWrittenInFull()
{
    QCPAxisTickerTime ticker;
    ticker.setTimeFormat("%h");
    QVector<double> ticks;
    QVector<QString> labels;
    ticker.generate(QCPRange(3.6e15, 3.7e15), QLocale::c(), 'g', 6, ticks, nullptr, &labels);
    QVERIFY(!ticks.isEmpty());
    for (int i = 0; i < ticks.size(); ++i)
        QCOMPARE(labels.at(i).toDouble(), std::round(ticks.at(i) / 3600));
}

void TestUpstreamFixes::itemsFarOutsideTheView_data()
{
    QTest::addColumn<int>("item");
    const char* names[] = { "plus", "crosshair", "circle", "square", "bracket", "curve", "line", "rect", "ellipse", "text", "rich text" };
    for (int i = 0; i < int(std::size(names)); ++i)
        QTest::newRow(names[i]) << i;
}

void TestUpstreamFixes::itemsFarOutsideTheView()
{
    QFETCH(int, item);
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setRange(0, 1);
    if (item < 4)
    {
        auto* tracer = new QCPItemTracer(mPlot);
        tracer->setStyle(QCPItemTracer::TracerStyle(QCPItemTracer::tsPlus + item));
        place(tracer, { tracer->position });
    }
    else if (item == 4)
    {
        auto* bracket = new QCPItemBracket(mPlot);
        place(bracket, { bracket->left, bracket->right });
    }
    else if (item == 5)
    {
        auto* curve = new QCPItemCurve(mPlot);
        place(curve, { curve->start, curve->startDir, curve->endDir, curve->end });
    }
    else if (item == 6)
    {
        auto* line = new QCPItemLine(mPlot);
        place(line, { line->start, line->end });
    }
    else if (item == 7)
    {
        auto* rect = new QCPItemRect(mPlot);
        place(rect, { rect->topLeft, rect->bottomRight });
    }
    else if (item == 8)
    {
        auto* ellipse = new QCPItemEllipse(mPlot);
        place(ellipse, { ellipse->topLeft, ellipse->bottomRight });
    }
    else if (item == 9)
    {
        auto* text = new QCPItemText(mPlot);
        text->setText("far");
        text->setRotation(30);
        place(text, { text->position });
    }
    else
    {
        auto* text = new QCPItemRichText(mPlot);
        text->setHtml("far");
        place(text, { text->position });
    }
    imageOf(mPlot);
}

void TestUpstreamFixes::itemsAcrossTheWholeView_data()
{
    QTest::addColumn<int>("item");
    QTest::newRow("bracket") << 0;
    QTest::newRow("rect") << 1;
}

void TestUpstreamFixes::itemsAcrossTheWholeView()
{
    QFETCH(int, item);
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setRange(0, 1);
    if (item == 0)
    {
        auto* bracket = new QCPItemBracket(mPlot);
        bracket->setPen(QPen(Qt::red, 3));
        bracket->setStyle(QCPItemBracket::bsSquare);
        bracket->left->setCoords(-1e8, 0.5);
        bracket->right->setCoords(1e8, 0.5);
    }
    else
    {
        auto* rect = new QCPItemRect(mPlot);
        rect->setBrush(Qt::red);
        rect->topLeft->setCoords(-1e8, 1e8);
        rect->bottomRight->setCoords(1e8, -1e8);
    }
    const QImage img = imageOf(mPlot);
    QVERIFY(redPixels(img, mPlot->axisRect()->rect()) > mPlot->axisRect()->width());
}

void TestUpstreamFixes::denseScattersOfEqualOrMissingValues()
{
    QCPGraph* graph = mPlot->addGraph();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle({ QCPScatterStyle::ssDisc, Qt::red, 3 });
    QVector<double> x, y;
    for (int i = 0; i < 100000; ++i)
    {
        x << i / 1e5;
        y << (i % 3 || i > 60000 ? qQNaN() : 1.);
    }
    graph->setData(x, y, true);
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setRange(-2, 2);
    const QImage img = imageOf(mPlot);
    const auto redBetween = [&](double from, double to)
    {
        const QRect all = mPlot->axisRect()->rect();
        return redPixels(img, QRect(QPoint(int(mPlot->xAxis->coordToPixel(from)), all.top()),
                                    QPoint(int(mPlot->xAxis->coordToPixel(to)), all.bottom())));
    };
    QVERIFY(redBetween(0.05, 0.55) > 300);
    QCOMPARE(redBetween(0.65, 0.95), 0);
}

void TestUpstreamFixes::denseScattersAreThinnedOutNextToMissingValues()
{
    struct Graph : QCPGraph
    {
        using QCPGraph::QCPGraph;
        qsizetype drawn() const
        {
            QVector<QCPGraphData> scatters;
            getOptimizedScatterData(&scatters, mDataContainer->constBegin(), mDataContainer->constEnd());
            return scatters.size();
        }
    };
    auto* graph = new Graph(mPlot->xAxis, mPlot->yAxis);
    QVector<double> x, y, gappy;
    for (int i = 0; i < 200000; ++i)
    {
        x << i / 2e5;
        y << (i * 37 % 101) / 101.;
        gappy << (i % 5 ? y.last() : qQNaN());
    }
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setRange(-2, 2);
    imageOf(mPlot); // gives the plot its size
    graph->setData(x, y, true);
    const auto whole = graph->drawn();
    graph->setData(x, gappy, true);
    const auto withGaps = graph->drawn();
    QVERIFY(whole > 0 && whole < x.size() / 3);
    QVERIFY2(withGaps < whole * 1.1, qPrintable(QString("%1 scatters with gaps, %2 without").arg(withGaps).arg(whole)));
}

void TestUpstreamFixes::aMissingPointHasNoScatter()
{
    mPlot->axisRect()->setAutoMargins(QCP::msNone);
    mPlot->axisRect()->setMargins({});
    for (QCPAxis* axis : mPlot->axisRect()->axes())
        axis->setVisible(false);
    QCPGraph* graph = mPlot->addGraph();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle({ QCPScatterStyle::ssDisc, Qt::red, 10 });
    graph->setData({ 1, 2, 3 }, { 5, qQNaN(), 5 });
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 10);
    const QImage img = imageOf(mPlot);
    QVERIFY(redPixels(img, img.rect()) > 50);
    QCOMPARE(redPixels(img, QRect(0, 0, 20, 20)), 0);
}

void TestUpstreamFixes::scaledPixmapItemOfAHighDpiPixmap()
{
    QPixmap pixmap(200, 200);
    pixmap.fill(Qt::red);
    pixmap.setDevicePixelRatio(2);
    auto* item = new QCPItemPixmap(mPlot);
    item->setPixmap(pixmap);
    item->setScaled(true);
    for (QCPItemPosition* position : { item->topLeft, item->bottomRight })
        position->setType(QCPItemPosition::ptAbsolute);
    item->topLeft->setCoords(100, 100);
    item->bottomRight->setCoords(150, 150);
    const QImage img = imageOf(mPlot);
    const int red = redPixels(img, img.rect());
    QVERIFY2(qAbs(red - 50 * 50) < 250, qPrintable(QString("%1 pixels for a 50 x 50 item").arg(red)));
}

void TestUpstreamFixes::axisEndingHasTheBasePen()
{
    mPlot->xAxis->setBasePen(QPen(Qt::black));
    mPlot->xAxis->setTickPen(QPen(Qt::red, 3));
    mPlot->xAxis->setSubTickPen(QPen(Qt::red, 3));
    mPlot->xAxis->setRange(0.1, 0.9);
    mPlot->xAxis->setUpperEnding(QCPLineEnding(QCPLineEnding::esSquare, 14));
    const QImage img = imageOf(mPlot);
    const QPoint corner = mPlot->axisRect()->rect().bottomRight();
    QCOMPARE(redPixels(img, QRect(corner + QPoint(2, -8), QSize(14, 18))), 0);
}

void TestUpstreamFixes::shortCandlesAtTodaysDate()
{
    QVector<double> time, value;
    for (int i = 0; i < 100; ++i)
    {
        time << 1.7e9 + i * 0.01;
        value << i;
    }
    const auto candles = QCPFinancial::timeSeriesToOhlc(time, value, 0.1);
    QVERIFY(candles.size() == 10 || candles.size() == 11);
    QVERIFY(qAbs(candles.constBegin()->key - 1.7e9) < 0.11);
    QCOMPARE(candles.constBegin()->open, 0.);
    QCOMPARE((candles.constEnd() - 1)->close, 99.);
}

void TestUpstreamFixes::candlesOfUnusableTimes()
{
    const QVector<double> value { 1, 2, 3, 4 };
    const auto candles = QCPFinancial::timeSeriesToOhlc({ qQNaN(), 10, 10.5, 20 }, value, 5);
    QVERIFY(!candles.isEmpty());
    QCPFinancial::timeSeriesToOhlc({ 0, 0, 1, 2 }, value, 0); // neither may read outside the values
}
