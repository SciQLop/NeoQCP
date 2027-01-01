#include "test-extras.h"

#include "../misuse-recorder.h"
#include "../../../src/datasource/resample.h"
#include "../../../src/datasource/soa-datasource-2d.h"
#include "qcustomplot.h"
#include <QClipboard>
#include <QSvgRenderer>
#include <cmath>
#include <vector>

namespace
{
using Points = std::vector<double>;

void wheel(QWidget& widget, const QPoint& at, int delta)
{
    QWheelEvent event(at, widget.mapToGlobal(at), { }, { 0, delta }, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                      false);
    QCoreApplication::sendEvent(&widget, &event);
}

void hover(QWidget& widget, const QPointF& at)
{
    QMouseEvent event(QEvent::MouseMove, at, widget.mapToGlobal(at), Qt::NoButton, Qt::NoButton, { });
    QCoreApplication::sendEvent(&widget, &event);
}

//! The columns and rows of \a image that hold something else than \a empty.
QRect contentOf(const QImage& image, QRgb empty)
{
    QRect content;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixel(x, y) != empty)
                content |= QRect(x, y, 1, 1);
    return content;
}

//! The values of a source of one row repeated, resampled to \a width columns with \a interpolation.
Points acrossColumns(const Points& x, const std::function<double(double)>& z, int width,
                     QCP::Interpolation interpolation, double gapThreshold = 0)
{
    Points rows { 0, 1, 2 }, values;
    for (double at : x)
        for (std::size_t j = 0; j < rows.size(); ++j)
            values.push_back(z(at));
    const QCPSoADataSource2D<Points, Points, Points> source(x, rows, values);
    const QCPRange keys(x.front(), x.back());
    const std::unique_ptr<QCPColorMapData> picture(
        qcp::algo2d::resample(source, 0, qsizetype(x.size()), keys, QCPRange(0, 2), width, 3,
                              { .gapThreshold = gapThreshold, .interpolation = interpolation }, nullptr));
    Points found;
    for (int i = 0; i < picture->keySize(); ++i)
        found.push_back(picture->cell(QCP::CellIndex { i, 1 }));
    return found;
}

// Whether the last call was refused for \a reason, and only it.
bool misused(const char* reason)
{
    const auto reports = std::exchange(test_misuse::calls, { });
    return reports.size() == 1 && reports[0].what.find(reason) != std::string::npos;
}
} // namespace

void TestExtras::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(600, 400);
    mPlot->show();
}

void TestExtras::cleanup()
{
    delete mPlot;
}

void TestExtras::aBarbHasTheShapeOfMatplotlibs_data()
{
    // matplotlib 3.10, ax.barbs(..., length=100), in lengths: the far end of each line, the corner beside each flag.
    QTest::addColumn<double>("speed");
    QTest::addColumn<QList<QPointF>>("lineEnds");
    QTest::addColumn<QList<QPointF>>("flagTips");
    QTest::newRow("5") << 5.0 << QList<QPointF> { { 0.875, 0.2 } } << QList<QPointF> { };
    QTest::newRow("10") << 10.0 << QList<QPointF> { { 1.125, 0.4 } } << QList<QPointF> { };
    QTest::newRow("15") << 15.0 << QList<QPointF> { { 1.125, 0.4 }, { 0.9375, 0.2 } } << QList<QPointF> { };
    QTest::newRow("50") << 50.0 << QList<QPointF> { } << QList<QPointF> { { 0.875, 0.4 } };
    QTest::newRow("65") << 65.0 << QList<QPointF> { { 0.75, 0.4 }, { 0.5625, 0.2 } }
                        << QList<QPointF> { { 0.875, 0.4 } };
    QTest::newRow("120") << 120.0 << QList<QPointF> { { 0.4375, 0.4 }, { 0.3125, 0.4 } }
                         << QList<QPointF> { { 0.875, 0.4 }, { 0.5625, 0.4 } };
    QTest::newRow("rounded") << 12.4 << QList<QPointF> { { 1.125, 0.4 } } << QList<QPointF> { };
}

void TestExtras::aBarbHasTheShapeOfMatplotlibs()
{
    QFETCH(double, speed);
    QFETCH(QList<QPointF>, lineEnds);
    QFETCH(QList<QPointF>, flagTips);
    const qcp::detail::Barb barb = qcp::detail::barbOf(speed);
    QList<QPointF> ends, tips;
    for (const auto& [from, to] : barb.lines)
        ends << to;
    for (const auto& [a, tip, b] : barb.flags)
        tips << tip;
    QCOMPARE(ends.takeFirst(), QPointF(1, 0)); // the staff
    QCOMPARE(ends, lineEnds);
    QCOMPARE(tips, flagTips);
}

void TestExtras::barbsPointWhereTheWindComesFrom()
{
    auto rect = mPlot->axisRect();
    const auto field = rect->barbs(Points { 0 }, Points { 0 }, Points { 50 }, Points { 0 },
                                   { .length = QCP::PixelLength { 60 }, .pen = QPen(Qt::red, 3) });
    QVERIFY(field->shape() == QCPVectorField::Shape::Barb);
    QCOMPARE(field->barbLength().px, 60.0);
    mPlot->xAxis->setRange(-1, 1);
    mPlot->yAxis->setRange(-1, 1);
    mPlot->xAxis->grid()->setVisible(false);
    mPlot->yAxis->grid()->setVisible(false);
    mPlot->replot();
    const QImage image = mPlot->toPixmap().toImage();
    const auto red = [&](double along, double aside)
    {
        const QPoint at = field->coordsToPixels(0, 0).toPoint() + QPoint(qRound(-60 * along), qRound(-60 * aside));
        const QColor color = image.pixelColor(at);
        return color.red() > 150 && color.green() < 120;
    };
    QVERIFY(red(0.5, 0)); // the staff: from the point to the west
    QVERIFY(red(0.875, 0.15)); // the flag, on its upper side
    QVERIFY(!red(0.875, -0.15));
    QVERIFY(!red(-0.5, 0));
}

void TestExtras::calmIsACircle()
{
    auto rect = mPlot->axisRect();
    const auto field = rect->barbs(Points { 0 }, Points { 0 }, Points { 1 }, Points { 1 },
                                   { .length = QCP::PixelLength { 100 }, .pen = QPen(Qt::red) });
    mPlot->xAxis->setRange(-1, 1);
    mPlot->yAxis->setRange(-1, 1);
    mPlot->replot();
    const QImage image = mPlot->toPixmap().toImage();
    const QPoint centre = field->coordsToPixels(0, 0).toPoint();
    int reds = 0;
    for (int dx = 12; dx <= 18; ++dx)
        reds += image.pixelColor(centre + QPoint(dx, 0)).green() < 150;
    QVERIFY(reds >= 1 && reds <= 3); // the ring at 15
    QVERIFY(image.pixelColor(centre + QPoint(60, 0)).green() > 150); // and no staff
}

void TestExtras::aBarbLengthIsRefused()
{
    const test_misuse::Scoped misuse;
    const auto field = mPlot->axisRect()->barbs(Points { 0 }, Points { 0 }, Points { 1 }, Points { 1 });
    field->setBarbLength(QCP::PixelLength { 0 });
    QVERIFY(misused("finite length above 0"));
    QCOMPARE(field->barbLength().px, 30.0);
}

void TestExtras::aPieHasTheSharesOfItsValues()
{
    auto area = mPlot->polarArea();
    mPlot->plotLayout()->addElement(0, 1, std::make_unique<QCPLegend>()); // the first one left with the axis rect
    const auto wedges = area->pie(Points { 1, 2, 1 }, { .names = { "a", "b", "c" }, .shares = true });
    QCOMPARE(wedges.size(), 3);
    const QCPRange turn = area->angularAxis()->range();
    QCOMPARE(wedges[0]->at(0).width, turn.size() / 4);
    QCOMPARE(wedges[1]->at(0).width, turn.size() / 2);
    QCOMPARE(wedges[1]->at(0).angle, turn.lower + turn.size() / 2);
    QCOMPARE(wedges[1]->name(), QString("b"));
    QVERIFY(wedges[0]->brush().color() != wedges[1]->brush().color());
    QCOMPARE(mPlot->legend->itemCount(), 3);
    QVERIFY(!area->angularAxis()->visible());
    QStringList texts;
    for (int i = 0; i < mPlot->itemCount(); ++i)
        if (const auto* text = qobject_cast<QCPItemText*>(mPlot->item(i).get()))
            texts << text->text();
    QCOMPARE(texts, QStringList({ "a", "25.0 %", "b", "50.0 %", "c", "25.0 %" }));
}

void TestExtras::aLabelGoesWithItsWedge()
{
    const auto wedges = mPlot->polarArea()->pie(Points { 1, 1, 0 }, { .names = { "a", "b", "none" }, .shares = true });
    QCOMPARE(wedges[2]->name(), QString("none")); // its row in a legend
    QCOMPARE(mPlot->itemCount(), 4);
    wedges[0]->setVisible(false);
    QVERIFY(!mPlot->item(0)->visible() && !mPlot->item(1)->visible() && mPlot->item(2)->visible());
    wedges[0].remove();
    QCOMPARE(mPlot->itemCount(), 2);
    delete wedges[1].get();
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestExtras::aWedgeMovesOutward()
{
    auto area = mPlot->polarArea();
    const auto wedges = area->pie(Points { 1, 1 }, { .explode = { 0.0, 0.2 } });
    mPlot->replot();
    QCOMPARE(wedges[1]->explode(), 0.2);
    bool found = false;
    QCOMPARE(wedges[1]->getValueRange(found).upper, 1.2);
    // Its point is at a fifth of the radius along its middle: just inside is free, just outside is filled.
    const QImage image = mPlot->toPixmap().toImage();
    const double middle = wedges[1]->at(0).angle;
    const auto filled = [&](double radius)
    { return image.pixelColor(wedges[1]->coordsToPixels(middle, radius).toPoint()) == wedges[1]->brush().color(); };
    QVERIFY(!filled(0.1));
    QVERIFY(filled(0.3));
    QVERIFY(filled(1.1));
}

void TestExtras::aFullRingDoesNotMove()
{
    auto area = mPlot->polarArea();
    const auto wedges = area->pie(Points { 1 }, { .explode = { 0.5 } });
    bool found = false;
    mPlot->replot();
    QCOMPARE(wedges[0]->getValueRange(found).upper, 1.0);
    const QImage image = mPlot->toPixmap().toImage();
    QCOMPARE(image.pixelColor(area->center().toPoint() + QPoint(3, 3)), wedges[0]->brush().color());
}

void TestExtras::badPiesAreRefused()
{
    const test_misuse::Scoped misuse;
    auto area = mPlot->polarArea();
    QVERIFY(area->pie(Points { 1, -1 }).isEmpty());
    QVERIFY(misused("finite and not negative"));
    QVERIFY(area->pie(Points { 0, 0 }).isEmpty());
    QVERIFY(misused("needs a value above 0"));
    QVERIFY(area->pie(Points { 1, 1 }, { .names = { "one" } }).isEmpty());
    QVERIFY(misused("one entry for each value"));
    QVERIFY(area->angularAxis()->visible()); // a refused call changes nothing
}

void TestExtras::theViewGoesBackToBeforeTheMouse()
{
    mPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(-3, 3);
    mPlot->replot();
    const QPoint middle = mPlot->axisRect()->rect().center();
    wheel(*mPlot, middle, 120);
    wheel(*mPlot, middle + QPoint(50, 20), 240);
    QVERIFY(mPlot->xAxis->range().size() < 9);
    mPlot->resetView();
    QCOMPARE(mPlot->xAxis->range(), QCPRange(0, 10));
    QCOMPARE(mPlot->yAxis->range(), QCPRange(-3, 3));
    mPlot->resetView(); // nothing left to undo
    QCOMPARE(mPlot->xAxis->range(), QCPRange(0, 10));
}

void TestExtras::aRangeTheProgramSetsIsTheNewHome()
{
    mPlot->setInteractions(QCP::iRangeZoom);
    mPlot->xAxis->setRange(0, 10);
    mPlot->replot();
    const QPoint middle = mPlot->axisRect()->rect().center();
    wheel(*mPlot, middle, 120);
    mPlot->xAxis->setRange(20, 30);
    mPlot->resetView();
    QCOMPARE(mPlot->xAxis->range(), QCPRange(20, 30));
    wheel(*mPlot, middle, 120);
    mPlot->resetView();
    QCOMPARE(mPlot->xAxis->range(), QCPRange(20, 30));
}

void TestExtras::theViewFollowsTheDataAgain()
{
    mPlot->setInteractions(QCP::iRangeZoom);
    const auto line = mPlot->axisRect()->line(Points { 0, 1 }, Points { 0, 1 });
    mPlot->replot();
    QVERIFY(mPlot->xAxis->autoscale());
    wheel(*mPlot, mPlot->axisRect()->rect().center(), 120);
    QVERIFY(!mPlot->xAxis->autoscale());
    line->setData(Points { 0, 50 }, Points { 0, 1 });
    mPlot->resetView();
    mPlot->replot();
    QVERIFY(mPlot->xAxis->autoscale());
    QVERIFY(mPlot->xAxis->range().upper >= 50);
}

void TestExtras::aFollowerGoesHomeWithItsSource()
{
    mPlot->setInteractions(QCP::iRangeZoom);
    mPlot->setAxisRectGrid(2, 1, { .shareX = true });
    mPlot->axisRect(1, 0)->xAxis()->setRange(0, 10);
    mPlot->replot();
    wheel(*mPlot, mPlot->axisRect(0, 0)->rect().center(), 240);
    QVERIFY(mPlot->axisRect(1, 0)->xAxis()->range().size() < 9);
    mPlot->resetView();
    QCOMPARE(mPlot->axisRect(1, 0)->xAxis()->range(), QCPRange(0, 10));
    QCOMPARE(mPlot->axisRect(0, 0)->xAxis()->range(), QCPRange(0, 10));
}

void TestExtras::aLinkedAxisForgetsItsHome()
{
    mPlot->setAxisRectGrid(2, 1);
    const auto first = mPlot->axisRect(0, 0)->xAxis(), second = mPlot->axisRect(1, 0)->xAxis();
    first->setRange(0, 10);
    second->setRange(0, 100);
    mPlot->replot();
    wheel(*mPlot, mPlot->axisRect(0, 0)->rect().center(), 120);
    QVERIFY(first->range() != QCPRange(0, 10));
    first->linkTo(second);
    mPlot->resetView();
    QCOMPARE(second->range(), QCPRange(0, 100));
}

void TestExtras::aPlotDeletedByItsTightExport()
{
    for (const int layouts : { 1, 2, 3 }) // the picture, the part of it that shows, the screen again
    {
        const QPointer<QCustomPlot> plot(new QCustomPlot);
        plot->resize(200, 100);
        plot->replot();
        connect(plot, &QCustomPlot::afterLayout, this, [plot, left = layouts]() mutable { if (--left == 0) delete plot; });
        // Gone during the export, which touches it no more: the address sanitizer tells.
        const QPixmap picture = plot->toPixmap({ .tight = QCP::PixelLength { 5 } });
        QVERIFY(!plot);
    }
}

void TestExtras::aTightPictureHasNoEmptyBorder()
{
    mPlot->axisRect()->setMinimumMargins(QMargins(80, 70, 60, 50));
    mPlot->axisRect()->line(Points { 0, 1 }, Points { 0, 1 });
    mPlot->replot();
    const QImage whole = mPlot->toPixmap().toImage();
    const QRect content = contentOf(whole, whole.pixel(0, 0));
    QVERIFY(content.width() < 560);
    const QImage tight = mPlot->toPixmap({ .tight = QCP::PixelLength { 5 } }).toImage();
    QCOMPARE(tight.size(), content.size() + QSize(10, 10));
    QCOMPARE(tight, whole.copy(content.adjusted(-5, -5, 5, 5)));
    const QImage twice = mPlot->toPixmap({ .scale = 2, .tight = QCP::PixelLength { 5 } }).toImage();
    QCOMPARE(twice.size(), 2 * tight.size());
}

void TestExtras::tightVectorFilesAreAsSmall()
{
    mPlot->axisRect()->setMinimumMargins(QMargins(80, 70, 60, 50));
    for (const auto& axis : mPlot->axisRect()->axes())
        axis->setTickLabels(false); // text is as wide as the reader draws it
    mPlot->replot();
    QTemporaryDir dir;
    const QSize tight = mPlot->toPixmap({ .tight = QCP::PixelLength { 5 } }).size();
    QVERIFY(mPlot->saveSvg(dir.filePath("a.svg"), { .tight = QCP::PixelLength { 5 } }));
    QSvgRenderer svg(dir.filePath("a.svg"));
    QCOMPARE(svg.viewBox().size(), tight);
    QImage drawn(tight, QImage::Format_RGB32);
    drawn.fill(Qt::white);
    QPainter painter(&drawn);
    svg.render(&painter, QRectF(QPointF(), QSizeF(tight)));
    painter.end();
    const QRect content = contentOf(drawn, qRgb(255, 255, 255));
    for (const int free : { content.left(), content.top(), tight.width() - 1 - content.right(),
                            tight.height() - 1 - content.bottom() })
        QVERIFY2(free >= 3 && free <= 7, qPrintable(QString::number(free)));
    QVERIFY(mPlot->savePdf(dir.filePath("a.pdf"), { .tight = QCP::PixelLength { 5 } }));
}

void TestExtras::theClipboardHoldsThePicture()
{
    mPlot->replot();
    mPlot->copyToClipboard({ .size = { 321, 123 } });
    QCOMPARE(QGuiApplication::clipboard()->pixmap().size(), QSize(321, 123));
}

void TestExtras::aBrokenAxisShowsItsRanges()
{
    const auto rects = mPlot->setBrokenX({ QCPRange(0, 10), QCPRange(90, 110) });
    QCOMPARE(rects.size(), 2);
    for (const auto& rect : rects)
        rect->line(Points { 0, 5, 100 }, Points { 0, 1, 2 });
    mPlot->replot();
    QCOMPARE(rects[0]->xAxis()->range(), QCPRange(0, 10));
    QCOMPARE(rects[1]->xAxis()->range(), QCPRange(90, 110));
    QVERIFY(rects[0]->rect().right() < rects[1]->rect().left());
    QVERIFY(rects[1]->rect().left() - rects[0]->rect().right() < 25);
    QVERIFY(std::abs(rects[1]->rect().width() - 2 * rects[0]->rect().width()) <= 3); // one scale
    QVERIFY(rects[1]->yAxis()->basePen().style() == Qt::NoPen);
    QCOMPARE(rects[0]->yAxis()->range(), rects[1]->yAxis()->range());
    QCOMPARE(mPlot->itemCount(), 2); // one cut mark on each side of the hole

    const auto stacked = mPlot->setBrokenY({ QCPRange(0, 1), QCPRange(8, 9), QCPRange(20, 21) });
    QCOMPARE(stacked.size(), 3);
    mPlot->replot();
    QVERIFY(stacked[0]->rect().top() > stacked[1]->rect().bottom());
    QVERIFY(stacked[1]->rect().top() > stacked[2]->rect().bottom());
    QVERIFY(std::abs(stacked[0]->rect().height() - stacked[2]->rect().height()) <= 2);
    QCOMPARE(mPlot->itemCount(), 4);
}

void TestExtras::theGridAfterABrokenAxisIsWhole()
{
    const QPen pen = mPlot->axisRect()->xAxis()->basePen();
    const QMargins margins = mPlot->axisRect()->minimumMargins();
    mPlot->setBrokenY({ QCPRange(0, 1), QCPRange(8, 9) });
    QVERIFY(mPlot->axisRect(0, 0)->xAxis()->basePen() != pen);
    mPlot->setAxisRectGrid(1, 1);
    mPlot->replot();
    QCOMPARE(mPlot->axisRect()->xAxis()->basePen(), pen);
    QCOMPARE(mPlot->axisRect()->minimumMargins(), margins);
    QVERIFY(mPlot->axisRect()->xAxis()->ticks());
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestExtras::badBrokenAxesAreRefused()
{
    const test_misuse::Scoped misuse;
    QVERIFY(mPlot->setBrokenX({ QCPRange(0, 1) }).isEmpty());
    QVERIFY(misused("needs two ranges"));
    QVERIFY(mPlot->setBrokenX({ QCPRange(0, 2), QCPRange(1, 3) }).isEmpty());
    QVERIFY(misused("ascend and do not overlap"));
    QCOMPARE(mPlot->axisRectCount(), 1);
}

void TestExtras::aCubicPassesThroughTheCentres()
{
    const Points x { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
    const auto z = [](double at) { return std::sin(at); };
    const Points found = acrossColumns(x, z, 81, QCP::Interpolation::Cubic);
    QCOMPARE(found.size(), std::size_t(81));
    for (std::size_t i = 0; i < x.size(); ++i)
        QVERIFY2(std::abs(found[10 * i] - z(x[i])) < 1e-9, qPrintable(QString::number(found[10 * i])));
    // And closer to the curve between them than straight lines.
    const Points straight = acrossColumns(x, z, 81, QCP::Interpolation::Linear);
    double cubicError = 0, linearError = 0;
    for (std::size_t i = 10; i <= 70; ++i)
    {
        cubicError = std::max(cubicError, std::abs(found[i] - z(double(i) / 10)));
        linearError = std::max(linearError, std::abs(straight[i] - z(double(i) / 10)));
    }
    QVERIFY2(cubicError < 0.25 * linearError, qPrintable(QString("%1 %2").arg(cubicError).arg(linearError)));
}

void TestExtras::aCubicIsExactOnAParabola()
{
    // On centres at one distance the slopes are those of the parabola itself.
    const Points x { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
    const Points found = acrossColumns(x, [](double at) { return at * at; }, 81, QCP::Interpolation::Cubic);
    for (std::size_t i = 10; i <= 70; ++i)
        QVERIFY(std::abs(found[i] - double(i) * double(i) / 100) < 1e-9);
}

void TestExtras::aCubicDoesNotReachAcrossAGap()
{
    // 1000 on the far side of a hole must not bend the near side.
    const Points x { 0, 1, 2, 3, 4, 20, 21, 22, 23, 24 };
    const Points found = acrossColumns(x, [](double at) { return at > 10 ? 1000.0 : 1.0; }, 241,
                                       QCP::Interpolation::Cubic, 1.5);
    for (std::size_t i = 0; i <= 40; ++i)
        QCOMPARE(found[i], 1.0);
}

void TestExtras::theTwoInterpolationPropertiesAgree()
{
    const auto map = mPlot->axisRect()->add<QCPColorMap>();
    QSignalSpy any(map.get(), &QCPColorMap::interpolateChanged);
    QSignalSpy kind(map.get(), &QCPColorMap::interpolationChanged);
    map->setInterpolate(true);
    QVERIFY(map->interpolation() == QCP::Interpolation::Linear);
    map->setInterpolation(QCP::Interpolation::Cubic);
    QVERIFY(map->interpolate());
    QCOMPARE(any.count(), 1); // it was on already
    QCOMPARE(kind.count(), 2);
    map->setInterpolate(false);
    QVERIFY(map->interpolation() == QCP::Interpolation::Nearest);
    QCOMPARE(any.count(), 2);
}

void TestExtras::theCrosshairFollowsTheMouse()
{
    auto rect = mPlot->axisRect();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 1);
    const auto cross = rect->crosshair({ .pen = QPen(Qt::red) });
    mPlot->replot();
    QVERIFY(!cross->at());
    const QPointF pixel(mPlot->xAxis->coordToPixel(4), mPlot->yAxis->coordToPixel(0.5));
    QSignalSpy moved(cross.get(), &QCPItemCrosshair::moved);
    hover(*mPlot, pixel);
    QCOMPARE(moved.count(), 1);
    QVERIFY(cross->at());
    QVERIFY(std::abs(cross->at()->x - 4) < 1e-9 && std::abs(cross->at()->y - 0.5) < 1e-9);
    QCOMPARE(cross->label(), QString("4, 0.5"));
    mPlot->replot();
    const QImage image = mPlot->toPixmap().toImage();
    QVERIFY(image.pixelColor(int(pixel.x()), rect->rect().bottom() - 30).red() > 200);
    QVERIFY(image.pixelColor(int(pixel.x()), rect->rect().bottom() - 30).green() < 160);
    hover(*mPlot, QPointF(1, 1));
    QVERIFY(!cross->at());
    QVERIFY(cross->label().isEmpty());
}

void TestExtras::theCrosshairSnapsToItsGraph()
{
    auto rect = mPlot->axisRect();
    const auto line = rect->line(Points { 0, 1, 2, 3 }, Points { 0, 10, 20, 30 });
    mPlot->xAxis->setRange(0, 3);
    mPlot->yAxis->setRange(0, 30);
    const auto cross = rect->crosshair({ .plottable = line });
    mPlot->replot();
    hover(*mPlot, line->coordsToPixels(1.9, 20.5));
    QVERIFY(cross->at());
    QVERIFY2(std::abs(cross->at()->x - 2) < 1e-6 && std::abs(cross->at()->y - 20) < 1e-6,
             qPrintable(cross->label()));
}

void TestExtras::theCrosshairSurvivesItsGraph()
{
    auto rect = mPlot->axisRect();
    const auto line = rect->line(Points { 0, 1 }, Points { 0, 1 });
    const auto cross = rect->crosshair({ .plottable = line });
    mPlot->replot();
    line.remove();
    hover(*mPlot, rect->rect().center());
    QVERIFY(cross->at());
    QVERIFY(!cross->plottable());
    cross.remove();
    hover(*mPlot, rect->rect().center() + QPoint(5, 5));
}

void TestExtras::theCrosshairWritesACellsValue()
{
    auto rect = mPlot->axisRect();
    const auto map = rect->colorMap(Points { 0, 1, 2 }, Points { 0, 1 }, Points { 1, 2, 3, 4, 5, 6 });
    const auto cross = rect->crosshair({ .plottable = map });
    mPlot->xAxis->setRange(-0.5, 2.5);
    mPlot->yAxis->setRange(-0.5, 1.5);
    mPlot->replot();
    hover(*mPlot, map->coordsToPixels(1, 1));
    QVERIFY2(cross->label().endsWith(": 4"), qPrintable(cross->label()));
}
