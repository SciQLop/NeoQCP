#include "test-span.h"
#include "internals.h"
#include <utility>

#include <functional>

#include "../../../src/qcp.h"
#include "../misuse-recorder.h"
#include "reference-image.h"

using qcp::detail::Internals;

namespace
{

void addOrientationRows()
{
    QTest::addColumn<bool>("vertical");
    QTest::newRow("vertical") << true;
    QTest::newRow("horizontal") << false;
}

// The axis the span's range runs along, and the one its band covers.
QCPAxis* rangeAxis(QCustomPlot* plot, bool vertical)
{
    return vertical ? plot->xAxis : plot->yAxis;
}

Qt::Orientation orientationOf(bool vertical)
{
    return vertical ? Qt::Vertical : Qt::Horizontal;
}

// A point from a range pixel and a pixel along the covered side, in the span's own orientation.
QPointF pointOf(bool vertical, double rangePx, double acrossPx)
{
    return vertical ? QPointF(rangePx, acrossPx) : QPointF(acrossPx, rangePx);
}

QPointF dragOf(bool vertical, double delta)
{
    return vertical ? QPointF(delta, 0) : QPointF(0, delta);
}

double acrossMiddle(QCustomPlot* plot, bool vertical)
{
    const QRect rect = plot->axisRect()->rect();
    return vertical ? rect.center().y() : rect.center().x();
}

void removeOnRangeChange(QCustomPlot* plot, QCPItemSpan* span)
{
    QObject::connect(span, &QCPItemSpan::rangeChanged, plot,
                     [plot, span] { plot->removeItem(QCPHandle<QCPItem>(span)); });
}

void sendMouse(QCustomPlot* plot, QEvent::Type type, QPoint pos, Qt::MouseButtons buttons)
{
    QMouseEvent e(type, pos, plot->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(plot, &e);
}

//! The band is the default blue brush over white: more blue than red, whatever the grid does.
bool isBand(const QColor& colour)
{
    return colour.blue() > colour.red() + 15;
}

QImage renderSpan(const std::function<void(QCustomPlot&)>& setup)
{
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
    setup(plot);
    plot.replot();
    return plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
}

void checkReference(const QImage& image, const char* name)
{
    QString why;
    QVERIFY2(qcp::test::matchesReference(image, QStringLiteral("test-reference-m4e"),
                                         QLatin1String(name), &why),
             qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(name), why)));
}

//! A span that exposes its recording: a pan must not remake it.
class CountingSpan : public QCPItemSpan
{
public:
    using QCPItemSpan::QCPItemSpan;

    int recordings() const { return mCore.recordingCount(); }

    int recordedCommands() const { return Internals::recordedCommandCount(mCore); }
};

} // namespace

void TestSpan::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();
}

void TestSpan::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestSpan::createAndRange()
{
    auto vertical = mPlot->add<QCPItemSpan>(Qt::Vertical);
    vertical->setRange(QCPRange(2, 5));
    QCOMPARE(vertical->range().lower, 2.0);
    QCOMPARE(vertical->range().upper, 5.0);

    auto horizontal = mPlot->add<QCPItemSpan>(Qt::Horizontal);
    horizontal->setRange(QCPRange(6, 9));
    QCOMPARE(horizontal->range().lower, 6.0);
    QCOMPARE(horizontal->range().upper, 9.0);
}

void TestSpan::orientationIsKept()
{
    auto vertical = mPlot->add<QCPItemSpan>(Qt::Vertical);
    auto horizontal = mPlot->add<QCPItemSpan>(Qt::Horizontal);
    QCOMPARE(vertical->orientation(), Qt::Vertical);
    QCOMPARE(horizontal->orientation(), Qt::Horizontal);
}

void TestSpan::setRange()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);

    QSignalSpy spy(span, &QCPItemSpan::rangeChanged);
    span->setRange(QCPRange(3, 7));

    QCOMPARE(spy.count(), 1);
    auto emittedRange = spy.at(0).at(0).value<QCPRange>();
    QCOMPARE(emittedRange.lower, 3.0);
    QCOMPARE(emittedRange.upper, 7.0);
}

void TestSpan::invertedRange()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(8, 2));
    // setRange normalizes: lower <= upper
    QCOMPARE(span->range().lower, 2.0);
    QCOMPARE(span->range().upper, 8.0);
    mPlot->replot(); // draw should not crash
}

void TestSpan::selectTestEdges_data()
{
    addOrientationRows();
}

void TestSpan::selectTestEdges()
{
    QFETCH(bool, vertical);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(2, 8));
    mPlot->replot();

    const double lowerPx = rangeAxis(mPlot, vertical)->coordToPixel(2);
    QVariant details;
    const double dist = span->selectTest(pointOf(vertical, lowerPx, acrossMiddle(mPlot, vertical)),
                                         false, &details);
    QVERIFY(dist >= 0);
    QCOMPARE(details.toInt(), std::to_underlying(QCPItemSpan::HitPart::LowerEdge));
}

void TestSpan::selectTestFill_data()
{
    addOrientationRows();
}

void TestSpan::selectTestFill()
{
    QFETCH(bool, vertical);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(2, 8));
    mPlot->replot();

    const double midPx = rangeAxis(mPlot, vertical)->coordToPixel(5);
    QVariant details;
    const double dist = span->selectTest(pointOf(vertical, midPx, acrossMiddle(mPlot, vertical)),
                                         false, &details);
    QVERIFY(dist >= 0);
    QCOMPARE(details.toInt(), std::to_underlying(QCPItemSpan::HitPart::Fill));
}

void TestSpan::selectTestMiss_data()
{
    addOrientationRows();
}

void TestSpan::selectTestMiss()
{
    QFETCH(bool, vertical);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(2, 4));
    mPlot->replot();

    const double farPx = rangeAxis(mPlot, vertical)->coordToPixel(9);
    const double dist
        = span->selectTest(pointOf(vertical, farPx, acrossMiddle(mPlot, vertical)), false);
    QCOMPARE(dist, -1.0);
}

void TestSpan::movableFlag()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    QVERIFY(span->movable());
    span->setMovable(false);
    QVERIFY(!span->movable());
}

void TestSpan::drawDoesNotCrash()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(1, 9));
    mPlot->replot();
    QVERIFY(true);
}

void TestSpan::anEdgeWithAPixelOffsetIsRefused()
{
    // A span edge is the range it spans and its band is the axis rect, which no pixel offset can
    // shift: the drawn edge would leave the range a drag reports. Refused, once, and the edge keeps
    // what it was given rather than losing the offset silently.
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(2, 8));
    const QCP::DataOffset nudged = QCP::Data { 5, 0 } + QCP::PixelOffset { 12, 0 };
    span->lowerEdge->set(nudged);

    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    mPlot->replot();
    qcp::setMisuseHandler(nullptr);

    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(std::holds_alternative<QCP::DataOffset>(span->lowerEdge->asPosition()),
             "the edge keeps the position it was given");
}

void TestSpan::drawOnLogAxis_data()
{
    addOrientationRows();
}

void TestSpan::drawOnLogAxis()
{
    QFETCH(bool, vertical);
    QCPAxis* axis = rangeAxis(mPlot, vertical);
    axis->setScale(QCPScale::log());
    axis->setRange(1, 1000);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(10, 100));
    span->setBrush(QBrush(Qt::red));
    mPlot->replot();
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const auto isRedAt = [&](double coord)
    {
        const QPointF at = pointOf(vertical, axis->coordToPixel(coord), acrossMiddle(mPlot, vertical));
        return image.pixelColor(at.toPoint()) == QColor(Qt::red);
    };
    QVERIFY(isRedAt(12));
    QVERIFY(isRedAt(85));
    QVERIFY(!isRedAt(7));
    QVERIFY(!isRedAt(130));
}

void TestSpan::exportFallbackRendersSpan_data()
{
    addOrientationRows();
}

void TestSpan::exportFallbackRendersSpan()
{
    QFETCH(bool, vertical);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(3, 7));
    span->setBrush(QBrush(QColor(255, 0, 0, 128)));
    span->setBorderPen(Qt::NoPen);
    mPlot->replot();
    QPixmap pm = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });
    QVERIFY(!pm.isNull());
    QImage img = pm.toImage();
    const QPoint at = pointOf(vertical, rangeAxis(mPlot, vertical)->coordToPixel(5),
                              acrossMiddle(mPlot, vertical))
                          .toPoint();
    QColor c
        = img.pixelColor(qBound(0, at.x(), img.width() - 1), qBound(0, at.y(), img.height() - 1));
    QVERIFY2(c.red() > 50, qPrintable(QString("Expected red > 50, got %1").arg(c.red())));
}

void TestSpan::everyEditAsksForARepaint()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    const std::vector<std::function<void()>> edits {
        [&] { span->setBrush(QBrush(Qt::blue)); },
        [&] { span->setBorderPen(QPen(Qt::red, 3)); },
        [&] { span->setRange(QCPRange(1, 9)); },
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

void TestSpan::multiAxisRectSpans()
{
    auto* ar2 = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::unique_ptr<QCPAxisRect>(ar2)));

    auto span1 = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span1->setRange(QCPRange(2, 8));
    span1->setBrush(QBrush(QColor(255, 0, 0, 80)));

    auto span2 = mPlot->add<QCPItemSpan>(Qt::Horizontal);
    span2->lowerEdge->setAxes(ar2->axis(QCPAxis::atBottom), ar2->axis(QCPAxis::atLeft));
    span2->upperEdge->setAxes(ar2->axis(QCPAxis::atBottom), ar2->axis(QCPAxis::atLeft));
    span2->setRange(QCPRange(3, 7));
    span2->setBrush(QBrush(QColor(0, 0, 255, 80)));

    mPlot->replot();
    QPixmap pm = mPlot->toPixmap(QCPExportOptions { .size = QSize(600, 300) });
    QVERIFY(!pm.isNull());
}

void TestSpan::edgesHonourTheirPositionType_data()
{
    addOrientationRows();
}

void TestSpan::edgesHonourTheirPositionType()
{
    // The edges are QCPItemPositions, so a non-plot-coords type must be honoured
    // rather than the coords being force-fed to QCPAxis::coordToPixel().
    QFETCH(bool, vertical);
    mPlot->replot();
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    if (vertical)
    {
        span->lowerEdge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
        span->upperEdge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
    }
    else
    {
        span->lowerEdge->setTypeY(QCPItemPosition::ptAxisRectAbsolute);
        span->upperEdge->setTypeY(QCPItemPosition::ptAxisRectAbsolute);
    }
    span->setRange(QCPRange(100, 200));

    const QRect axRect = mPlot->axisRect()->rect();
    const QPointF centre = span->center->pixelPosition();
    const double centreAlong = vertical ? centre.x() : centre.y();
    const double expected = (vertical ? axRect.left() : axRect.top()) + 150.0;
    QCOMPARE(centreAlong, expected);
    // Inside the span (filled by the default brush).
    QVERIFY(span->selectTest(pointOf(vertical, expected, acrossMiddle(mPlot, vertical)), false)
            >= 0);
    // Outside it -- and where a coordToPixel() misreading would have put it.
    const double outside = (vertical ? axRect.left() : axRect.top()) + 300.0;
    QVERIFY(span->selectTest(pointOf(vertical, outside, acrossMiddle(mPlot, vertical)), false) < 0);
}

// A slot deleting the span from its own signal: the span must not touch itself afterwards.
void TestSpan::setRangeSlotDeletingTheSpanIsSafe()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    removeOnRangeChange(mPlot, span);
    span->setRange(QCPRange(3, 7));
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestSpan::dragSlotDeletingTheSpanIsSafe()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    removeOnRangeChange(mPlot, span);
    const QPoint from
        = pointOf(true, mPlot->xAxis->coordToPixel(5), acrossMiddle(mPlot, true)).toPoint();
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, from + QPoint(20, 0), Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, from + QPoint(20, 0), Qt::NoButton);
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestSpan::pixelModeDragMovesByPixels_data()
{
    addOrientationRows();
}

// Pixels-mode edges are axis-rect pixels: a 40 px drag moves them 40 px, not 40 px of data units.
void TestSpan::pixelModeDragMovesByPixels()
{
    QFETCH(bool, vertical);
    rangeAxis(mPlot, vertical)->setRange(0, 1000);
    mPlot->replot();
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    if (vertical)
    {
        span->lowerEdge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
        span->upperEdge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
    }
    else
    {
        span->lowerEdge->setTypeY(QCPItemPosition::ptAxisRectAbsolute);
        span->upperEdge->setTypeY(QCPItemPosition::ptAxisRectAbsolute);
    }
    span->setRange(QCPRange(100, 200));
    const QRect axRect = mPlot->axisRect()->rect();
    const QPoint from = pointOf(vertical, (vertical ? axRect.left() : axRect.top()) + 150,
                                acrossMiddle(mPlot, vertical))
                            .toPoint();
    const QPoint to = (from + dragOf(vertical, 40)).toPoint();
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, to, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, to, Qt::NoButton);
    QCOMPARE(span->range().lower, 140.0);
    QCOMPARE(span->range().upper, 240.0);
}

void TestSpan::dataDragMovesByMouseDelta_data()
{
    addOrientationRows();
}

void TestSpan::dataDragMovesByMouseDelta()
{
    QFETCH(bool, vertical);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    const auto* axis = rangeAxis(mPlot, vertical);
    const double lower = axis->pixelToCoord(axis->coordToPixel(3) + 40);
    const double upper = axis->pixelToCoord(axis->coordToPixel(7) + 40);
    const QPoint from
        = pointOf(vertical, axis->coordToPixel(5), acrossMiddle(mPlot, vertical)).toPoint();
    const QPoint to = (from + dragOf(vertical, 40)).toPoint();
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, to, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, to, Qt::NoButton);
    QCOMPARE(span->range().lower, lower);
    QCOMPARE(span->range().upper, upper);
}

void TestSpan::severalMovesKeepTheWholeDrag_data()
{
    QTest::addColumn<bool>("vertical");
    QTest::addColumn<int>("part");
    const struct
    {
        const char* name;
        int part;
    } parts[] { { "lower edge", 0 }, { "upper edge", 1 }, { "body", -1 } };
    for (const auto& row : parts)
    {
        QTest::newRow(qPrintable(QStringLiteral("vertical, %1").arg(QLatin1String(row.name))))
            << true << row.part;
        QTest::newRow(qPrintable(QStringLiteral("horizontal, %1").arg(QLatin1String(row.name))))
            << false << row.part;
    }
}

// A drag is measured from the press, not from the previous move: three moves land on press + the
// whole offset, whichever part was grabbed. A step added to the press positions loses all but the
// last step.
void TestSpan::severalMovesKeepTheWholeDrag()
{
    QFETCH(bool, vertical);
    QFETCH(int, part);
    QCPAxis* axis = rangeAxis(mPlot, vertical);
    axis->setRange(0, 1000);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(100, 600));
    mPlot->replot();
    const double grabbed = part == 0 ? 100.0 : part == 1 ? 600.0 : 350.0;
    // Downwards on a horizontal span is a decrease in data, so the drag goes up to keep the band
    // inside the axis range and its edges from crossing.
    const int sign = vertical ? 1 : -1;
    const QPoint from
        = pointOf(vertical, axis->coordToPixel(grabbed), acrossMiddle(mPlot, vertical)).toPoint();
    const auto moved = [&](int step) { return (from + dragOf(vertical, sign * step)).toPoint(); };
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (const int step : { 10, 25, 55 })
        sendMouse(mPlot, QEvent::MouseMove, moved(step), Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, moved(55), Qt::NoButton);

    const double lower = axis->pixelToCoord(axis->coordToPixel(100) + sign * 55);
    const double upper = axis->pixelToCoord(axis->coordToPixel(600) + sign * 55);
    if (part == 0)
    {
        QCOMPARE(span->range().lower, lower);
        QCOMPARE(span->range().upper, 600.0);
    }
    else if (part == 1)
    {
        QCOMPARE(span->range().lower, 100.0);
        QCOMPARE(span->range().upper, upper);
    }
    else
    {
        QCOMPARE(span->range().lower, lower);
        QCOMPARE(span->range().upper, upper);
    }
}

void TestSpan::logAxisDragFollowsTheMouseInPixels_data()
{
    addOrientationRows();
}

// On a log axis the drag follows the mouse in pixels: the edges move by different data amounts.
void TestSpan::logAxisDragFollowsTheMouseInPixels()
{
    QFETCH(bool, vertical);
    QCPAxis* axis = rangeAxis(mPlot, vertical);
    axis->setScale(QCPScale::log());
    axis->setRange(1, 1000);
    mPlot->replot();
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(10, 100));
    mPlot->replot();
    const double lower = axis->pixelToCoord(axis->coordToPixel(10) + 40);
    const double upper = axis->pixelToCoord(axis->coordToPixel(100) + 40);
    const QPoint from
        = pointOf(vertical, axis->coordToPixel(30), acrossMiddle(mPlot, vertical)).toPoint();
    const QPoint to = (from + dragOf(vertical, 40)).toPoint();
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, to, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, to, Qt::NoButton);
    QCOMPARE(span->range().lower, lower);
    QCOMPARE(span->range().upper, upper);
}

void TestSpan::mixedEdgesEachMoveInTheirOwnUnit_data()
{
    addOrientationRows();
}

void TestSpan::mixedEdgesEachMoveInTheirOwnUnit()
{
    QFETCH(bool, vertical);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    if (vertical)
    {
        span->lowerEdge->setTypeX(QCPItemPosition::ptAxisRectAbsolute);
        span->lowerEdge->setCoords(100, 0);
        span->upperEdge->setCoords(7, 1);
    }
    else
    {
        span->lowerEdge->setTypeY(QCPItemPosition::ptAxisRectAbsolute);
        span->lowerEdge->setCoords(0, 200);
        span->upperEdge->setCoords(1, 7);
    }
    mPlot->replot();
    const auto* axis = rangeAxis(mPlot, vertical);
    const QRect axRect = mPlot->axisRect()->rect();
    const double upper = axis->pixelToCoord(axis->coordToPixel(7) + 40);
    const QPoint from = pointOf(vertical, (vertical ? axRect.left() : axRect.top()) + 150,
                                acrossMiddle(mPlot, vertical))
                            .toPoint();
    const QPoint to = (from + dragOf(vertical, 40)).toPoint();
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, to, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, to, Qt::NoButton);
    const QPointF lower = span->lowerEdge->coords();
    // The pixel-mode edge starts at 100 (vertical) or 200 (horizontal), then follows the mouse.
    QCOMPARE(vertical ? lower.x() : lower.y(), vertical ? 140.0 : 240.0);
    const QPointF upperEdge = span->upperEdge->coords();
    QCOMPARE(vertical ? upperEdge.x() : upperEdge.y(), upper);
}

void TestSpan::dragMovesAnEdge_data()
{
    addOrientationRows();
}

// A drag on one edge moves that edge only.
void TestSpan::dragMovesAnEdge()
{
    QFETCH(bool, vertical);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    const auto* axis = rangeAxis(mPlot, vertical);
    const double lower = axis->pixelToCoord(axis->coordToPixel(3) - 20);
    const QPoint from
        = pointOf(vertical, axis->coordToPixel(3), acrossMiddle(mPlot, vertical)).toPoint();
    const QPoint to = (from + dragOf(vertical, -20)).toPoint();
    sendMouse(mPlot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, to, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseButtonRelease, to, Qt::NoButton);
    QCOMPARE(span->range().lower, lower);
    QCOMPARE(span->range().upper, 7.0);
}

void TestSpan::aSpanIsRecorded()
{
    auto span = mPlot->add<CountingSpan>(Qt::Vertical);
    span->setRange(QCPRange(2, 8));
    QCOMPARE(span->recordedCommands(), 0);
    mPlot->replot();
    QCOMPARE(span->recordings(), 1);
    QVERIFY2(span->recordedCommands() > 0, "the span does not record");
}

void TestSpan::spanFollowsADataPanAndKeepsItsRatioSide_data()
{
    addOrientationRows();
}

// The band's data side follows the keys; its ratio side keeps covering the whole axis rect.
void TestSpan::spanFollowsADataPanAndKeepsItsRatioSide()
{
    QFETCH(bool, vertical);
    auto span = mPlot->add<CountingSpan>(orientationOf(vertical));
    span->setRange(QCPRange(4, 6));
    mPlot->replot();
    QCOMPARE(span->recordings(), 1);

    QCPAxis* along = rangeAxis(mPlot, vertical);
    QCPAxis* across = vertical ? mPlot->yAxis : mPlot->xAxis;
    along->setRange(2, 12);
    mPlot->replot();
    QCOMPARE(span->recordings(), 1);

    QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const QRect rect = mPlot->axisRect()->rect();
    const int middle = qRound(acrossMiddle(mPlot, vertical));
    const QPoint inside = pointOf(vertical, along->coordToPixel(5), middle).toPoint();
    const QPoint outside = pointOf(vertical, along->coordToPixel(3), middle).toPoint();
    QVERIFY2(isBand(image.pixelColor(inside)), "the band did not follow the key pan");
    QVERIFY2(!isBand(image.pixelColor(outside)), "the band stayed where it was");

    across->setRange(across->range().lower + 5, across->range().upper + 5);
    mPlot->replot();
    QCOMPARE(span->recordings(), 1);
    image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const QPoint nearStart
        = pointOf(vertical, along->coordToPixel(5), vertical ? rect.top() + 3 : rect.left() + 3)
              .toPoint();
    const QPoint nearEnd
        = pointOf(vertical, along->coordToPixel(5), vertical ? rect.bottom() - 3 : rect.right() - 3)
              .toPoint();
    QVERIFY2(isBand(image.pixelColor(nearStart)), "the ratio side did not keep the whole height");
    QVERIFY2(isBand(image.pixelColor(nearEnd)), "the ratio side did not keep the whole height");
}

void TestSpan::bothOrientationsMatchTheirReferences()
{
    const QImage horizontal = renderSpan(
        [](QCustomPlot& plot)
        {
            plot.xAxis->setRange(0, 6);
            plot.yAxis->setRange(0, 1);
            auto span = plot.add<QCPItemSpan>(Qt::Horizontal);
            span->setRange(QCPRange(0.3, 0.6));
            span->setBrush(QBrush(QColor(40, 90, 200, 50)));
            span->setBorderPen(QPen(QColor(40, 90, 200), 2));
        });
    checkReference(horizontal, "span-h.png");

    const QImage vertical = renderSpan(
        [](QCustomPlot& plot)
        {
            plot.xAxis->setRange(0, 6);
            plot.yAxis->setRange(0, 1);
            auto span = plot.add<QCPItemSpan>(Qt::Vertical);
            span->setRange(QCPRange(2.0, 4.0));
            span->setBrush(QBrush(QColor(200, 60, 40, 50)));
            span->setBorderPen(QPen(QColor(200, 60, 40), 2));
        });
    checkReference(vertical, "span-v.png");

    const QImage selected = renderSpan(
        [](QCustomPlot& plot)
        {
            plot.xAxis->setRange(0, 6);
            plot.yAxis->setRange(0, 1);
            auto span = plot.add<QCPItemSpan>(Qt::Vertical);
            span->setRange(QCPRange(1.5, 3.5));
            span->setBrush(QBrush(QColor(200, 60, 40, 50)));
            span->setBorderPen(QPen(QColor(200, 60, 40), 2));
            span->setSelected(true);
        });
    checkReference(selected, "span-selected.png");

    const QImage rectangle = renderSpan(
        [](QCustomPlot& plot)
        {
            plot.xAxis->setRange(0, 6);
            plot.yAxis->setRange(0, 1);
            auto span = plot.add<QCPItemRSpan>();
            span->leftEdge->set(QCP::Data { 1.5, 0 });
            span->rightEdge->set(QCP::Data { 4.5, 1 });
            span->topEdge->set(QCP::Data { 0, 0.8 });
            span->bottomEdge->set(QCP::Data { 6, 0.3 });
            span->setBrush(QBrush(QColor(30, 150, 90, 50)));
            span->setBorderPen(QPen(QColor(30, 150, 90), 2));
        });
    checkReference(rectangle, "span-r.png");
}

void TestSpan::hoverCursorFollowsTheParts_data()
{
    addOrientationRows();
}

void TestSpan::hoverCursorFollowsTheParts()
{
    QFETCH(bool, vertical);
    auto span = mPlot->add<QCPItemSpan>(orientationOf(vertical));
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    QCPAxis* axis = rangeAxis(mPlot, vertical);
    const double across = acrossMiddle(mPlot, vertical);
    const Qt::CursorShape resize = vertical ? Qt::SizeHorCursor : Qt::SizeVerCursor;

    QCOMPARE(span->hoverCursor(pointOf(vertical, axis->coordToPixel(3), across), Qt::NoModifier), resize);
    QCOMPARE(span->hoverCursor(pointOf(vertical, axis->coordToPixel(7), across), Qt::NoModifier), resize);
    QCOMPARE(span->hoverCursor(pointOf(vertical, axis->coordToPixel(5), across), Qt::NoModifier),
             Qt::SizeAllCursor);
    QVERIFY(!span->hoverCursor(pointOf(vertical, axis->coordToPixel(9), across), Qt::NoModifier));

    span->setMovable(false); // a press there drags nothing: the cursor says nothing either
    QVERIFY(!span->hoverCursor(pointOf(vertical, axis->coordToPixel(3), across), Qt::NoModifier));
}

void TestSpan::thePlotShowsTheHoverCursorAndGivesTheUsersOneBack()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    const int across = int(acrossMiddle(mPlot, true));
    const QPoint edge(int(mPlot->xAxis->coordToPixel(3)), across);
    const QPoint away(int(mPlot->xAxis->coordToPixel(9)), across);

    mPlot->setCursor(Qt::CrossCursor);
    sendMouse(mPlot, QEvent::MouseMove, edge, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeHorCursor);
    sendMouse(mPlot, QEvent::MouseMove, away, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor);

    // Without a cursor of the user's, the default comes back, here when the mouse leaves.
    mPlot->unsetCursor();
    sendMouse(mPlot, QEvent::MouseMove, edge, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeHorCursor);
    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(mPlot, &leave);
    QCOMPARE(mPlot->cursor().shape(), Qt::ArrowCursor);
}

void TestSpan::aDragKeepsThePressCursor()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    const int across = int(acrossMiddle(mPlot, true));
    const QPoint edge(int(mPlot->xAxis->coordToPixel(3)), across);
    const QPoint far(int(mPlot->xAxis->coordToPixel(1)), across);

    sendMouse(mPlot, QEvent::MouseMove, edge, Qt::NoButton);
    sendMouse(mPlot, QEvent::MouseButtonPress, edge, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, far, Qt::LeftButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeHorCursor); // the edge follows, so does the cursor
    QVERIFY(span->range().lower < 2);

    // Released over the edge it dragged: still a resize there.
    sendMouse(mPlot, QEvent::MouseButtonRelease, far, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeHorCursor);
    // The span gone, the next move finds nothing to drag there: the cursor goes.
    mPlot->removeItem(QCPHandle<QCPItem>(span.get()));
    sendMouse(mPlot, QEvent::MouseMove, far, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::ArrowCursor);
}

void TestSpan::aSelectionRectModeShowsNoDragCursor()
{
    // The press starts a selection rect then, and drags no span.
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    const QPoint edge(int(mPlot->xAxis->coordToPixel(3)), int(acrossMiddle(mPlot, true)));

    mPlot->setSelectionRectMode(QCP::srmZoom);
    sendMouse(mPlot, QEvent::MouseMove, edge, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::ArrowCursor);
    mPlot->setSelectionRectMode(QCP::srmNone);
    sendMouse(mPlot, QEvent::MouseMove, edge, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeHorCursor);
}

void TestSpan::aCursorSetDuringTheHoverIsTheOneGivenBack()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    const int across = int(acrossMiddle(mPlot, true));
    const QPoint edge(int(mPlot->xAxis->coordToPixel(3)), across);
    const QPoint away(int(mPlot->xAxis->coordToPixel(9)), across);

    sendMouse(mPlot, QEvent::MouseMove, edge, Qt::NoButton);
    mPlot->setCursor(Qt::WaitCursor);
    sendMouse(mPlot, QEvent::MouseMove, away, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::WaitCursor);

    // Hovering on does not lose it either.
    sendMouse(mPlot, QEvent::MouseMove, edge, Qt::NoButton);
    mPlot->setCursor(Qt::CrossCursor);
    sendMouse(mPlot, QEvent::MouseMove, edge, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeHorCursor);
    sendMouse(mPlot, QEvent::MouseMove, away, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor);
}

void TestSpan::aCursorOfTheHoversShapeIsStillTheUsers()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    const int across = int(acrossMiddle(mPlot, true));

    sendMouse(mPlot, QEvent::MouseMove, QPoint(int(mPlot->xAxis->coordToPixel(3)), across), Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeHorCursor);
    mPlot->setCursor(Qt::SizeHorCursor);
    sendMouse(mPlot, QEvent::MouseMove, QPoint(int(mPlot->xAxis->coordToPixel(9)), across), Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeHorCursor);
}

void TestSpan::leavingMidDragKeepsThePressCursor()
{
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(3, 7));
    mPlot->replot();
    const int across = int(acrossMiddle(mPlot, true));
    const QPoint edge(int(mPlot->xAxis->coordToPixel(3)), across);
    const QPoint outside(-20, across);

    sendMouse(mPlot, QEvent::MouseMove, edge, Qt::NoButton);
    sendMouse(mPlot, QEvent::MouseButtonPress, edge, Qt::LeftButton);
    sendMouse(mPlot, QEvent::MouseMove, outside, Qt::LeftButton);
    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(mPlot, &leave);
    QCOMPARE(mPlot->cursor().shape(), Qt::SizeHorCursor);

    // No second leave comes for a release out there: the release takes the cursor back.
    sendMouse(mPlot, QEvent::MouseButtonRelease, outside, Qt::NoButton);
    QCOMPARE(mPlot->cursor().shape(), Qt::ArrowCursor);
}
