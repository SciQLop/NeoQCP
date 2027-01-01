#include "test-rspan.h"
#include <utility>
#include "../../../src/qcp.h"
#include "../misuse-recorder.h"

void TestRSpan::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();
}

void TestRSpan::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestRSpan::createAndRanges()
{
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(2, 8));
    span->setValueRange(QCPRange(3, 7));

    QCOMPARE(span->keyRange().lower, 2.0);
    QCOMPARE(span->keyRange().upper, 8.0);
    QCOMPARE(span->valueRange().lower, 3.0);
    QCOMPARE(span->valueRange().upper, 7.0);
}

void TestRSpan::selectTestEdges()
{
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(2, 8));
    span->setValueRange(QCPRange(2, 8));
    mPlot->replot();

    const double midY = (mPlot->yAxis->coordToPixel(2) + mPlot->yAxis->coordToPixel(8)) * 0.5;
    const double midX = (mPlot->xAxis->coordToPixel(2) + mPlot->xAxis->coordToPixel(8)) * 0.5;

    // left edge
    {
        QVariant details;
        double dist = span->selectTest(
            QPointF(mPlot->xAxis->coordToPixel(2), midY), false, &details);
        QVERIFY(dist >= 0);
        QCOMPARE(details.toInt(), std::to_underlying(QCPItemRSpan::HitPart::Left));
    }

    // right edge
    {
        QVariant details;
        double dist = span->selectTest(
            QPointF(mPlot->xAxis->coordToPixel(8), midY), false, &details);
        QVERIFY(dist >= 0);
        QCOMPARE(details.toInt(), std::to_underlying(QCPItemRSpan::HitPart::Right));
    }

    // top edge
    {
        QVariant details;
        double dist = span->selectTest(
            QPointF(midX, mPlot->yAxis->coordToPixel(8)), false, &details);
        QVERIFY(dist >= 0);
        QCOMPARE(details.toInt(), std::to_underlying(QCPItemRSpan::HitPart::Top));
    }

    // bottom edge
    {
        QVariant details;
        double dist = span->selectTest(
            QPointF(midX, mPlot->yAxis->coordToPixel(2)), false, &details);
        QVERIFY(dist >= 0);
        QCOMPARE(details.toInt(), std::to_underlying(QCPItemRSpan::HitPart::Bottom));
    }
}

void TestRSpan::selectTestFill()
{
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(2, 8));
    span->setValueRange(QCPRange(2, 8));
    mPlot->replot();

    const double midX = mPlot->xAxis->coordToPixel(5);
    const double midY = mPlot->yAxis->coordToPixel(5);

    QVariant details;
    double dist = span->selectTest(QPointF(midX, midY), false, &details);
    QVERIFY(dist >= 0);
    QCOMPARE(details.toInt(), std::to_underlying(QCPItemRSpan::HitPart::Fill));
}

void TestRSpan::drawDoesNotCrash()
{
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(1, 9));
    span->setValueRange(QCPRange(1, 9));
    mPlot->replot();
    QVERIFY(true);
}

void TestRSpan::exportFallbackRendersSpan()
{
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(3, 7));
    span->setValueRange(QCPRange(3, 7));
    span->setBrush(QBrush(QColor(0, 0, 255, 128)));
    span->setBorderPen(Qt::NoPen);
    mPlot->replot();
    QPixmap pm = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });
    QVERIFY(!pm.isNull());
    QImage img = pm.toImage();
    int centerX = static_cast<int>(mPlot->xAxis->coordToPixel(5));
    int centerY = static_cast<int>(mPlot->yAxis->coordToPixel(5));
    centerX = qBound(0, centerX, img.width() - 1);
    centerY = qBound(0, centerY, img.height() - 1);
    QColor c = img.pixelColor(centerX, centerY);
    QVERIFY2(c.blue() > 50, qPrintable(QString("Expected blue > 50, got %1").arg(c.blue())));
}

void TestRSpan::everyEditAsksForARepaint()
{
    auto span = mPlot->add<QCPItemRSpan>();
    const std::vector<std::function<void()>> edits {
        [&] { span->setBrush(QBrush(Qt::blue)); },
        [&] { span->setBorderPen(QPen(Qt::red, 3)); },
        [&] { span->setKeyRange(QCPRange(1, 9)); },
        [&] { span->setValueRange(QCPRange(1, 9)); },
        [&] { span->setSelectedBrush(QBrush(Qt::yellow)); },
        [&] { span->setSelectedBorderPen(QPen(Qt::magenta, 2)); },
    };
    for (std::size_t i = 0; i < edits.size(); ++i)
    {
        for (int turn = 0; turn < 10 && mPlot->isReplotQueued(); ++turn)
            QCoreApplication::processEvents();
        QVERIFY(!mPlot->isReplotQueued());
        edits[i]();
        QVERIFY2(mPlot->isReplotQueued(), qPrintable(QStringLiteral("edit %1").arg(i)));
    }
}

void TestRSpan::drawOnLogAxis()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1, 1000);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(1, 1000);
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(10, 100));
    span->setValueRange(QCPRange(10, 100));
    span->setBrush(QBrush(Qt::red));
    mPlot->replot();
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const auto isRedAt = [&](double key, double value)
    {
        const QPointF at(mPlot->xAxis->coordToPixel(key), mPlot->yAxis->coordToPixel(value));
        return image.pixelColor(at.toPoint()) == QColor(Qt::red);
    };
    QVERIFY(isRedAt(12, 85));
    QVERIFY(isRedAt(85, 12));
    QVERIFY(!isRedAt(7, 30));
    QVERIFY(!isRedAt(30, 130));
}

void TestRSpan::edgesHonourTheirPositionType()
{
    // The edges are QCPItemPositions, so a non-plot-coords type must be honoured
    // rather than the coords being force-fed to QCPAxis::coordToPixel().
    mPlot->replot();
    QCPItemRSpan* span = mPlot->add<QCPItemRSpan>();
    span->leftEdge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
    span->rightEdge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
    span->topEdge->setTypeY(QCPItemPosition::ptAxisRectAbsolute);
    span->bottomEdge->setTypeY(QCPItemPosition::ptAxisRectAbsolute);
    span->setKeyRange(QCPRange(100, 200));
    span->setValueRange(QCPRange(50, 150));

    const QRect axRect = mPlot->axisRect()->rect();

    QCOMPARE(span->center->pixelPosition().x(), axRect.left() + 150.0);
    QCOMPARE(span->center->pixelPosition().y(), axRect.top() + 100.0);
    QVERIFY(span->selectTest(QPointF(axRect.left() + 150.0, axRect.top() + 100.0), false) >= 0);
    QVERIFY(span->selectTest(QPointF(axRect.left() + 400.0, axRect.top() + 100.0), false) < 0);
}

namespace {
void sendMouse(QCustomPlot* plot, QEvent::Type type, QPoint pos, Qt::MouseButtons buttons)
{
    QMouseEvent e(type, pos, plot->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(plot, &e);
}
} // namespace

// A fill drag emits keyRangeChanged then valueRangeChanged: a slot deleting the span on the first
// must stop the second.
void TestRSpan::fillDragSlotDeletingTheSpanIsSafe()
{
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(3, 7));
    span->setValueRange(QCPRange(3, 7));
    mPlot->replot();
    QSignalSpy valueChanges(span, &QCPItemRSpan::valueRangeChanged);
    connect(span, &QCPItemRSpan::keyRangeChanged, mPlot,
            [this, span] { mPlot->removeItem(QCPHandle<QCPItem>(span)); });
    const QPoint from(qRound(mPlot->xAxis->coordToPixel(5)), qRound(mPlot->yAxis->coordToPixel(5)));
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, from + QPoint(20, 20), Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, from + QPoint(20, 20), Qt::NoButton);
    QCOMPARE(mPlot->itemCount(), 0);
    QCOMPARE(valueChanges.count(), 0);
}

void TestRSpan::pixelModeDragMovesByPixels()
{
    mPlot->xAxis->setRange(0, 1000);
    mPlot->yAxis->setRange(0, 1000);
    mPlot->replot();
    auto span = mPlot->add<QCPItemRSpan>();
    for (const auto& edge : { span->leftEdge, span->rightEdge, span->topEdge, span->bottomEdge})
    {
        edge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
        edge->setTypeY(QCPItemPosition::ptAxisRectAbsolute);
    }
    span->setKeyRange(QCPRange(100, 200));
    span->setValueRange(QCPRange(50, 100));
    const QRect axRect = mPlot->axisRect()->rect();
    const QPoint from(axRect.left() + 150, axRect.top() + 75);
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, from + QPoint(40, 30), Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, from + QPoint(40, 30), Qt::NoButton);
    QCOMPARE(span->keyRange().lower, 140.0);
    QCOMPARE(span->keyRange().upper, 240.0);
    QCOMPARE(span->valueRange().lower, 80.0);
    QCOMPARE(span->valueRange().upper, 130.0);
}

void TestRSpan::dataDragMovesByMouseDelta()
{
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(3, 7));
    span->setValueRange(QCPRange(2, 6));
    mPlot->replot();
    const QCPAxis* x = mPlot->xAxis;
    const QCPAxis* y = mPlot->yAxis;
    const QPoint from(qRound(x->coordToPixel(5)), qRound(y->coordToPixel(4)));
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, from + QPoint(40, 30), Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, from + QPoint(40, 30), Qt::NoButton);
    QCOMPARE(span->keyRange().lower, x->pixelToCoord(x->coordToPixel(3) + 40));
    QCOMPARE(span->keyRange().upper, x->pixelToCoord(x->coordToPixel(7) + 40));
    QCOMPARE(span->valueRange().lower, y->pixelToCoord(y->coordToPixel(2) + 30));
    QCOMPARE(span->valueRange().upper, y->pixelToCoord(y->coordToPixel(6) + 30));
}

// A drag is measured from the press, not from the previous move, for every edge and the body.
void TestRSpan::severalMovesKeepTheWholeDrag_data()
{
    QTest::addColumn<QPoint>("from");
    QTest::addColumn<bool>("movesLeft");
    QTest::addColumn<bool>("movesRight");
    QTest::addColumn<bool>("movesTop");
    QTest::addColumn<bool>("movesBottom");

    QTest::newRow("left edge") << QPoint(100, 75) << true << false << false << false;
    QTest::newRow("right edge") << QPoint(200, 75) << false << true << false << false;
    QTest::newRow("top edge") << QPoint(150, 50) << false << false << true << false;
    QTest::newRow("bottom edge") << QPoint(150, 100) << false << false << false << true;
    QTest::newRow("body") << QPoint(150, 75) << true << true << true << true;
}

void TestRSpan::severalMovesKeepTheWholeDrag()
{
    QFETCH(QPoint, from);
    QFETCH(bool, movesLeft);
    QFETCH(bool, movesRight);
    QFETCH(bool, movesTop);
    QFETCH(bool, movesBottom);

    mPlot->xAxis->setRange(0, 1000);
    mPlot->yAxis->setRange(0, 1000);
    mPlot->replot();
    const QRect axRect = mPlot->axisRect()->rect();
    auto span = mPlot->add<QCPItemRSpan>();
    for (const auto& edge : { span->leftEdge, span->rightEdge, span->topEdge, span->bottomEdge })
    {
        edge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
        edge->setTypeY(QCPItemPosition::ptAxisRectAbsolute);
    }
    span->setKeyRange(QCPRange(100, 200));
    span->setValueRange(QCPRange(50, 100));

    const QPoint press = axRect.topLeft() + from;
    sendMouse(mPlot, QEvent::MouseButtonPress, press, Qt::LeftButton);
    for (const QPoint step : { QPoint(10, 5), QPoint(25, 12), QPoint(55, 30) })
        sendMouse(mPlot, QEvent::MouseMove, press + step, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, press + QPoint(55, 30), Qt::NoButton);

    QCOMPARE(span->keyRange().lower, movesLeft ? 155.0 : 100.0);
    QCOMPARE(span->keyRange().upper, movesRight ? 255.0 : 200.0);
    QCOMPARE(span->valueRange().lower, movesTop ? 80.0 : 50.0);
    QCOMPARE(span->valueRange().upper, movesBottom ? 130.0 : 100.0);
}

void TestRSpan::logAxisDragFollowsTheMouseInPixels()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1, 1000);
    mPlot->replot();
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(10, 100));
    span->setValueRange(QCPRange(2, 6));
    mPlot->replot();
    const QCPAxis* x = mPlot->xAxis;
    const QCPAxis* y = mPlot->yAxis;
    const QPoint from(qRound(x->coordToPixel(30)), qRound(y->coordToPixel(4)));
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, from + QPoint(40, 0), Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, from + QPoint(40, 0), Qt::NoButton);
    QCOMPARE(span->keyRange().lower, x->pixelToCoord(x->coordToPixel(10) + 40));
    QCOMPARE(span->keyRange().upper, x->pixelToCoord(x->coordToPixel(100) + 40));
}

void TestRSpan::mixedEdgesEachMoveInTheirOwnUnit()
{
    auto span = mPlot->add<QCPItemRSpan>();
    span->leftEdge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
    span->leftEdge->setCoords(100, span->leftEdge->coords().y());
    span->rightEdge->setCoords(7, span->rightEdge->coords().y());
    span->setValueRange(QCPRange(2, 6));
    mPlot->replot();
    const QCPAxis* x = mPlot->xAxis;
    const QCPAxis* y = mPlot->yAxis;
    const QRect axRect = mPlot->axisRect()->rect();
    const QPoint from(axRect.left() + 150, qRound(y->coordToPixel(4)));
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, from + QPoint(40, 0), Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, from + QPoint(40, 0), Qt::NoButton);
    QCOMPARE(span->leftEdge->coords().x(), 140.0);
    QCOMPARE(span->rightEdge->coords().x(), x->pixelToCoord(x->coordToPixel(7) + 40));
}

void TestRSpan::anEdgeWithAPixelOffsetIsRefused()
{
    // One rule for both spans: an edge is a range on one axis and the whole axis rect on the other,
    // which no pixel nudge can shift. Refused, once, and the edge keeps what it was given.
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(2, 8));
    span->setValueRange(QCPRange(2, 8));
    span->leftEdge->set(QCP::Data { 3, 3 } + QCP::PixelOffset { 12, 0 });

    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    mPlot->replot();
    qcp::setMisuseHandler(nullptr);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(std::holds_alternative<QCP::DataOffset>(span->leftEdge->asPosition()),
             "the edge keeps the position it was given");
}

void TestRSpan::hoverCursorFollowsTheParts()
{
    auto span = mPlot->add<QCPItemRSpan>();
    span->setKeyRange(QCPRange(2, 8));
    span->setValueRange(QCPRange(3, 7));
    mPlot->replot();
    const auto at = [this](double key, double value)
    { return QPointF(mPlot->xAxis->coordToPixel(key), mPlot->yAxis->coordToPixel(value)); };

    QCOMPARE(span->hoverCursor(at(2, 5), Qt::NoModifier), Qt::SizeHorCursor);
    QCOMPARE(span->hoverCursor(at(8, 5), Qt::NoModifier), Qt::SizeHorCursor);
    QCOMPARE(span->hoverCursor(at(5, 3), Qt::NoModifier), Qt::SizeVerCursor);
    QCOMPARE(span->hoverCursor(at(5, 7), Qt::NoModifier), Qt::SizeVerCursor);
    QCOMPARE(span->hoverCursor(at(5, 5), Qt::NoModifier), Qt::SizeAllCursor);
    QVERIFY(!span->hoverCursor(at(9.5, 9.5), Qt::NoModifier));

    span->setMovable(false);
    QVERIFY(!span->hoverCursor(at(2, 5), Qt::NoModifier));
}
