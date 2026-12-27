#include "test-polar-colormap.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "painting/draw-commands.h"
#include "polar/angularaxis.h"
#include "polar/polar-area.h"
#include "polar/radialaxis.h"
#include "plottables/plottable-polarcolormap.h"
#include "qcustomplot.h"

#include <QCoreApplication>
#include <cmath>
#include <limits>
#include <vector>

using qcp::detail::Internals;

namespace
{
QCPPolarArea* makeArea(QCustomPlot& plot)
{
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QCP_CHECK(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)),
              "the plot cannot take the polar area");
    plot.resize(400, 300);
    plot.replot();
    for (int i = 0; i < 10 && plot.isReplotQueued(); ++i)
        QCoreApplication::processEvents();
    return area;
}

void settle(QCustomPlot& plot, QCPPolarColorMap* map)
{
    for (int i = 0; i < 200; ++i)
    {
        plot.replot();
        QCoreApplication::processEvents();
        if (!map || !map->pipeline().isBusy())
            break;
        QTest::qWait(2);
    }
    plot.replot();
    QCoreApplication::processEvents();
}

QPoint pixelFor(const QCPPolarArea& area, double angle, double radius)
{
    const QPointF point = area.angularAxis()->coordToPixel(angle, radius);
    return QPoint(qRound(point.x()), qRound(point.y()));
}

QColor pixelAt(QCustomPlot& plot, QPoint point)
{
    return plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().pixelColor(point);
}

QColor colourOf(const QCPPolarColorMap& map, double z)
{
    return QColor::fromRgba(
        qUnpremultiply(map.gradient().color(z, map.dataRange(), map.dataScale())));
}

bool sameColour(const QColor& a, const QColor& b, int tolerance = 3)
{
    return qAbs(a.red() - b.red()) <= tolerance && qAbs(a.green() - b.green()) <= tolerance
        && qAbs(a.blue() - b.blue()) <= tolerance;
}
} // namespace

void TestPolarColorMap::init()
{
    mPlot = new QCustomPlot;
    mArea = makeArea(*mPlot);
    mArea->angularAxis()->setRange(0, 360);
    mArea->radialAxis()->setRange(0, 1);
}

void TestPolarColorMap::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mArea = nullptr;
    mMap = nullptr;
}

void TestPolarColorMap::shortcutBuildsOneSource()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.25, 0.75 },
        std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7 },
        { .gradient = QCPColorGradient::gpViridis, .name = QStringLiteral("heat") });
    QVERIFY(map);
    mMap = map.get();
    QCOMPARE(mMap->dataSource()->xSize(), qsizetype(4));
    QCOMPARE(mMap->dataSource()->ySize(), qsizetype(2));
    QCOMPARE(mMap->name(), QStringLiteral("heat"));
    QVERIFY(mMap->gradient() == QCPColorGradient(QCPColorGradient::gpViridis));
    QVERIFY(mMap->colorScale());
    QCOMPARE(mMap->colorScale().get(), mArea->colorScale().get());
}

void TestPolarColorMap::pixelsFollowTheirCells()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.25, 0.75 },
        std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7 },
        { .gradient = QCPColorGradient::gpViridis });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    const std::vector<double> angles { 0, 90, 180, 270 };
    const std::vector<double> radii { 0.25, 0.75 };
    for (std::size_t ix = 0; ix < angles.size(); ++ix)
        for (std::size_t iy = 0; iy < radii.size(); ++iy)
        {
            const double z = 2.0 * double(ix) + double(iy);
            // Beside the centre of the cell: a grid line runs through it.
            const QColor got = pixelAt(*mPlot, pixelFor(*mArea, angles[ix] + 20.0, radii[iy] + 0.05));
            QVERIFY2(sameColour(got, colourOf(*mMap, z)),
                     qPrintable(QStringLiteral("cell (%1,%2): got %3 expected %4")
                                    .arg(ix)
                                    .arg(iy)
                                    .arg(got.name(), colourOf(*mMap, z).name())));
        }
}

void TestPolarColorMap::theColourBarTakesItsRoomOnce()
{
    const int whole = mArea->rect().width();
    const auto map = mArea->colorMap(std::vector<double> { 0, 180 }, std::vector<double> { 0.25, 0.75 },
                                     std::vector<double> { 0, 1, 2, 3 });
    QVERIFY(map);
    settle(*mPlot, map.get());
    const QRect beside = mArea->rect();
    QVERIFY(beside.width() < whole);
    for (int i = 0; i < 3; ++i)
    {
        mArea->colorScale()->setBarWidth(QCP::PixelLength { 20.0 + i });
        mArea->colorScale()->setBarWidth(QCP::PixelLength { 20.0 });
        mPlot->replot();
    }
    QVERIFY(std::abs(mArea->rect().width() - beside.width()) <= 1);
}

void TestPolarColorMap::nanCellIsTransparent()
{
    const QColor background(10, 20, 30);
    mPlot->setBackground(background);
    std::vector<double> z(8, 0.0);
    z[0] = std::numeric_limits<double>::quiet_NaN();
    const auto map = mArea->colorMap(std::vector<double> { 0, 90, 180, 270 },
                                     std::vector<double> { 0.25, 0.75 }, z,
                                     { .colorBar = false });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    const QColor nanPixel = pixelAt(*mPlot, pixelFor(*mArea, 20.0, 0.35));
    QVERIFY2(sameColour(nanPixel, background),
             qPrintable(QStringLiteral("NaN cell drew %1 over %2")
                            .arg(nanPixel.name(), background.name())));
    const QColor other = pixelAt(*mPlot, pixelFor(*mArea, 110.0, 0.75));
    QVERIFY(!sameColour(other, background));
}

void TestPolarColorMap::anglesWrapAndTheTurnHasNoGap()
{
    std::vector<double> angles(36);
    for (int i = 0; i < 36; ++i)
        angles[std::size_t(i)] = i * 10.0;
    const auto map = mArea->colorMap(angles, std::vector<double> { 0.5 }, angles,
                                     { .colorBar = false });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    for (double angle = 0.0; angle < 360.0; angle += 10.0)
    {
        const QColor got = pixelAt(*mPlot, pixelFor(*mArea, angle, 0.5));
        QVERIFY2(sameColour(got, colourOf(*mMap, angle)),
                 qPrintable(QStringLiteral("angle %1 got %2 expected %3")
                                .arg(angle)
                                .arg(got.name(), colourOf(*mMap, angle).name())));
    }
    // The cell centred on zero covers both sides of the seam.
    QVERIFY(sameColour(pixelAt(*mPlot, pixelFor(*mArea, 357.0, 0.5)), colourOf(*mMap, 0.0)));
    QVERIFY(sameColour(pixelAt(*mPlot, pixelFor(*mArea, 3.0, 0.5)), colourOf(*mMap, 0.0)));
    QVERIFY(sameColour(pixelAt(*mPlot, pixelFor(*mArea, 347.0, 0.5)), colourOf(*mMap, 350.0)));
}

void TestPolarColorMap::logDataScaleMapsColours()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.5 },
        std::vector<double> { 10, 10, 10, 10 },
        { .gradient = QCPColorGradient::gpViridis, .dataScale = QCPScale::log(),
          .colorBar = false, .dataRange = QCPRange(1, 100) });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    const QColor got = pixelAt(*mPlot, pixelFor(*mArea, 60.0, 0.5));
    const QColor expected = colourOf(*mMap, 10.0);
    QVERIFY2(sameColour(got, expected),
             qPrintable(QStringLiteral("log colour got %1 expected %2")
                            .arg(got.name(), expected.name())));
    mMap->setDataScale(QCPScale::linear());
    mMap->setDataRange(QCPRange(1, 100));
    settle(*mPlot, mMap);
    const QColor linear = pixelAt(*mPlot, pixelFor(*mArea, 60.0, 0.5));
    QVERIFY(!sameColour(linear, expected));
}

void TestPolarColorMap::minMaxFollowTheSource()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.25, 0.75 },
        std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7 });
    QVERIFY(map);
    mMap = map.get();
    bool found = false;
    QCOMPARE(mMap->getKeyRange(found), QCPRange(0, 270));
    QVERIFY(found);
    QCOMPARE(mMap->getValueRange(found), QCPRange(0.25, 0.75));
    QVERIFY(found);
    QCOMPARE(mMap->colorDataBounds(found), QCPRange(0, 7));
    QVERIFY(found);
    mMap->setData(std::vector<double> {}, std::vector<double> {}, std::vector<double> {});
    (void)mMap->getKeyRange(found);
    QVERIFY(!found);
    (void)mMap->colorDataBounds(found);
    QVERIFY(!found);
}

void TestPolarColorMap::exportDrawsAtItsOwnResolution()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.5 },
        std::vector<double> { 5, 5, 5, 5 }, { .gradient = QCPColorGradient::gpViridis });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    QSize screenImage;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mMap->mCore).commands)
        if (const auto* image = std::get_if<qcp::ImageCmd>(&command))
            screenImage = image->pixels->image.size();
    QVERIFY(screenImage.width() > 0);
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(800, 600) }).toImage();
    QVERIFY(!exported.isNull());
    QSize exportImage;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mMap->mCore).commands)
        if (const auto* image = std::get_if<qcp::ImageCmd>(&command))
            exportImage = image->pixels->image.size();
    QVERIFY2(exportImage.width() > screenImage.width(),
             qPrintable(QStringLiteral("export image %1x%2, screen %3x%4")
                            .arg(exportImage.width())
                            .arg(exportImage.height())
                            .arg(screenImage.width())
                            .arg(screenImage.height())));
}

void TestPolarColorMap::colourScaleJoinsRescalesAndHides()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.25, 0.75 },
        std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7 });
    QVERIFY(map);
    mMap = map.get();
    const auto second = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.25, 0.75 },
        std::vector<double> { -5, -4, -3, -2, -1, 0, 1, 2 });
    QVERIFY(second);
    QCPColorScale* scale = mArea->colorScale().get();
    QVERIFY(scale);
    QCOMPARE(mMap->colorScale().get(), scale);
    QCOMPARE(second->colorScale().get(), scale);
    settle(*mPlot, mMap);
    QVERIFY(scale->visible());
    QCOMPARE(scale->type(), QCPAxis::atRight);
    QVERIFY2(scale->outerRect().left() > mArea->rect().right(),
             qPrintable(QStringLiteral("scale starts at %1, disc ends at %2")
                            .arg(scale->outerRect().left())
                            .arg(mArea->rect().right())));
    QCOMPARE(scale->outerRect().right(), mArea->outerRect().right());
    QCOMPARE(mPlot->plotLayout()->elementCount(), 1);

    scale->rescaleDataRange();
    QCOMPARE(scale->dataRange().lower, -5.0);
    QCOMPARE(scale->dataRange().upper, 7.0);
    QCOMPARE(mMap->dataRange().upper, 7.0);
    QCOMPARE(second->dataRange().lower, -5.0);

    mMap->setColorScale(nullptr);
    second->setColorScale(nullptr);
    mPlot->replot();
    QVERIFY(!scale->visible());
}

void TestPolarColorMap::mismatchedGridIsRefused()
{
    const test_misuse::Scoped misuse;
    const int before = mPlot->plottableCount();
    const auto bad = mArea->colorMap(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                                     std::vector<double> { 0, 1, 2 });
    QVERIFY(!bad);
    QVERIFY(!test_misuse::calls.empty());
    QCOMPARE(mPlot->plottableCount(), before);
}

void TestPolarColorMap::feedReplacesTheSource()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.25, 0.75 },
        std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7 });
    QVERIFY(map);
    mMap = map.get();
    const auto feed = mMap->feed();
    feed.setData(std::vector<double> { 0, 180 }, std::vector<double> { 0.5 },
                 std::vector<double> { 1, 2 });
    QCoreApplication::processEvents();
    QCOMPARE(mMap->dataSource()->xSize(), qsizetype(2));
    QCOMPARE(mMap->dataSource()->ySize(), qsizetype(1));
    settle(*mPlot, mMap);
}

void TestPolarColorMap::exportAtScaleTwoUsesDevicePixels()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.5 },
        std::vector<double> { 0, 100, 100, 0 },
        { .gradient = QCPColorGradient::gpViridis, .colorBar = false,
          .dataRange = QCPRange(0, 100) });
    QVERIFY(map);
    mMap = map.get();
    mArea->radialAxis()->setAngle(QCP::Degrees { 90 }); // the cells meet at 45 degrees, where it lies
    settle(*mPlot, mMap);
    QSize screenImage;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mMap->mCore).commands)
        if (const auto* image = std::get_if<qcp::ImageCmd>(&command))
            screenImage = image->pixels->image.size();
    QVERIFY(screenImage.width() > 0);
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300), .scale = 2.0 }).toImage();
    QVERIFY(!exported.isNull());
    QSize exportImage;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mMap->mCore).commands)
        if (const auto* image = std::get_if<qcp::ImageCmd>(&command))
            exportImage = image->pixels->image.size();
    QVERIFY2(std::abs(exportImage.width() - 2 * screenImage.width()) <= 2,
             qPrintable(QStringLiteral("export image %1x%2, screen %3x%4")
                            .arg(exportImage.width())
                            .arg(exportImage.height())
                            .arg(screenImage.width())
                            .arg(screenImage.height())));
    QVERIFY(std::abs(exportImage.height() - 2 * screenImage.height()) <= 2);

    const QColor first = colourOf(*mMap, 0.0);
    const QColor second = colourOf(*mMap, 100.0);
    const QPointF logical = mArea->angularAxis()->coordToPixel(45.0, 0.5);
    const int row = qRound(logical.y() * 2.0);
    const int around = int(std::floor(logical.x() * 2.0));
    bool borderFound = false;
    for (int x = around - 4; x <= around + 3; ++x)
    {
        const QColor left = exported.pixelColor(x, row);
        const QColor right = exported.pixelColor(x + 1, row);
        if ((sameColour(left, first) && sameColour(right, second))
            || (sameColour(left, second) && sameColour(right, first)))
            borderFound = true;
    }
    QVERIFY2(borderFound, "no device pixel border between neighbouring cells");
}

void TestPolarColorMap::oldImageFollowsTheMovedDisc()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.25, 0.75 },
        std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7 },
        { .gradient = QCPColorGradient::gpViridis, .colorBar = false });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    const auto recordedBox = [&]() -> std::pair<QPointF, QPointF>
    {
        for (const qcp::QCPDrawCommand& command : Internals::recordedList(mMap->mCore).commands)
            if (const auto* image = std::get_if<qcp::ImageCmd>(&command))
                if (const auto* a = std::get_if<QCP::Pixels>(&image->a))
                    if (const auto* b = std::get_if<QCP::Pixels>(&image->b))
                        return { QPointF(a->x, a->y), QPointF(b->x, b->y) };
        return { };
    };
    const QPointF oldCenter = mArea->center();
    const double oldRadius = mArea->radius();
    const QPointF oldA = recordedBox().first;
    QVERIFY(std::abs(oldA.x() - (oldCenter.x() - oldRadius)) < 1e-6);

    mPlot->resize(600, 400);
    mPlot->replot();
    QCoreApplication::processEvents();
    const QPointF center = mArea->center();
    const double radius = mArea->radius();
    QVERIFY(std::abs(center.x() - oldCenter.x()) > 1.0
            || std::abs(radius - oldRadius) > 1.0);
    const auto box = recordedBox();
    QVERIFY(!box.first.isNull());
    QVERIFY2(std::abs(box.first.x() - (center.x() - radius)) < 1e-6
                 && std::abs(box.first.y() - (center.y() - radius)) < 1e-6
                 && std::abs(box.second.x() - (center.x() + radius)) < 1e-6
                 && std::abs(box.second.y() - (center.y() + radius)) < 1e-6,
             qPrintable(QStringLiteral("image box (%1,%2)-(%3,%4), disc box (%5,%6)-(%7,%8)")
                            .arg(box.first.x())
                            .arg(box.first.y())
                            .arg(box.second.x())
                            .arg(box.second.y())
                            .arg(center.x() - radius)
                            .arg(center.y() - radius)
                            .arg(center.x() + radius)
                            .arg(center.y() + radius)));
}

void TestPolarColorMap::perAngleRadiiColourTheirCells()
{
    const std::vector<double> angles { 0, 90, 180, 270 };
    const qsizetype rows = 2;
    std::vector<double> radii;
    std::vector<double> values;
    for (std::size_t i = 0; i < angles.size(); ++i)
    {
        if (i == 2)
            radii.insert(radii.end(), { 0.1, 0.5 });
        else
            radii.insert(radii.end(), { 0.4, 0.8 });
        for (qsizetype j = 0; j < rows; ++j)
            values.push_back(double(i * 2 + j));
    }
    const auto map = mArea->add<QCPPolarColorMap>();
    QVERIFY(map);
    mMap = map.get();
    mMap->setGradient(QCPColorGradient::gpViridis);
    mMap->setDataRange(QCPRange(0, 7));
    mMap->setColorScale(nullptr);
    mMap->setDataSource(std::make_shared<QCPSoADataSource2D<std::vector<double>,
                                                            std::vector<double>,
                                                            std::vector<double>>>(angles, radii,
                                                                                  values));
    QVERIFY(mMap->dataSource()->yIs2D());
    settle(*mPlot, mMap);
    const QColor atZero = pixelAt(*mPlot, pixelFor(*mArea, 0.0, 0.5));
    QVERIFY2(sameColour(atZero, colourOf(*mMap, 0.0)),
             qPrintable(QStringLiteral("angle 0 radius 0.5: got %1 expected %2")
                            .arg(atZero.name(), colourOf(*mMap, 0.0).name())));
    const QColor atPi = pixelAt(*mPlot, pixelFor(*mArea, 180.0, 0.5));
    QVERIFY2(sameColour(atPi, colourOf(*mMap, 5.0)),
             qPrintable(QStringLiteral("angle 180 radius 0.5: got %1 expected %2")
                            .arg(atPi.name(), colourOf(*mMap, 5.0).name())));
}

void TestPolarColorMap::logRadialAxisBordersAreGeometric()
{
    mArea->radialAxis()->setScale(QCPScale::log());
    mArea->radialAxis()->setRange(1, 100);
    std::vector<double> values;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 3; ++j)
            values.push_back(double(i * 3 + j));
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 1, 10, 100 }, values,
        { .gradient = QCPColorGradient::gpViridis, .colorBar = false,
          .dataRange = QCPRange(0, 11) });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    const QColor got = pixelAt(*mPlot, pixelFor(*mArea, 0.0, 4.0));
    QVERIFY2(sameColour(got, colourOf(*mMap, 1.0)),
             qPrintable(QStringLiteral("log border pixel got %1 expected %2")
                            .arg(got.name(), colourOf(*mMap, 1.0).name())));
}

void TestPolarColorMap::shortcutSortsDescendingAnglesAndRadii()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 270, 90, 0, 180 }, std::vector<double> { 0.75, 0.25 },
        std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7 },
        { .gradient = QCPColorGradient::gpViridis, .colorBar = false,
          .dataRange = QCPRange(0, 7) });
    QVERIFY(map);
    mMap = map.get();
    QCOMPARE(mMap->dataSource()->xAt(0), 0.0);
    QCOMPARE(mMap->dataSource()->xAt(3), 270.0);
    QCOMPARE(mMap->dataSource()->yAt(0, 0), 0.25);
    QCOMPARE(mMap->dataSource()->yAt(0, 1), 0.75);
    settle(*mPlot, mMap);
    QVERIFY(sameColour(pixelAt(*mPlot, pixelFor(*mArea, 90.0, 0.25)),
                       colourOf(*mMap, 3.0)));
    QVERIFY(sameColour(pixelAt(*mPlot, pixelFor(*mArea, 270.0, 0.75)),
                       colourOf(*mMap, 0.0)));
}

void TestPolarColorMap::onlyThisPlottableGetsItsFirstFrame()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.5 },
        std::vector<double> { 5, 5, 5, 5 },
        { .gradient = QCPColorGradient::gpViridis, .colorBar = false });
    QVERIFY(map);
    mMap = map.get();
    mPlot->show();
    if (!QTest::qWaitForWindowExposed(mPlot) || (QCoreApplication::processEvents(), !mPlot->rhi()))
        QSKIP("no QRhi available in this environment");
    for (int i = 0; i < 200 && !mMap->pipeline().result(); ++i)
    {
        mPlot->replot();
        QCoreApplication::processEvents();
        QTest::qWait(2);
    }
    QVERIFY(mMap->pipeline().result());
    const QImage frame = mPlot->grabFramebuffer();
    QVERIFY(!frame.isNull());
    // Beside the radial axis: it is above the cells, at 45 degrees.
    const QPoint point = pixelFor(*mArea, 70.0, 0.5);
    const QColor got = frame.pixelColor(point);
    QVERIFY2(sameColour(got, colourOf(*mMap, 5.0)),
             qPrintable(QStringLiteral("first frame pixel %1 expected %2")
                            .arg(got.name(), colourOf(*mMap, 5.0).name())));
}

void TestPolarColorMap::hitTestNeedsADrawnCellInsideDisc()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.5, 1.5 },
        std::vector<double> { 1, 2, std::numeric_limits<double>::quiet_NaN(), 4, 5, 6, 7, 8 },
        { .colorBar = false });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    QVariant details;
    const QPointF centre = mArea->center();
    const double radius = mArea->radius();
    const QPointF outside(centre.x() + 0.8 * radius, centre.y() + 0.8 * radius);
    QVERIFY(!mMap->hitTest(QCP::Pixels { outside.x(), outside.y() }, &details)
                 .has_value());
    const QPointF nanPixel = mArea->angularAxis()->coordToPixel(90.0, 0.5);
    QVERIFY(!mMap->hitTest(QCP::Pixels { nanPixel.x(), nanPixel.y() }, &details)
                 .has_value());
    const QPointF drawn = mArea->angularAxis()->coordToPixel(0.0, 0.5);
    QVERIFY(mMap->hitTest(QCP::Pixels { drawn.x(), drawn.y() }, &details).has_value());
    QCOMPARE(details.value<QCPDataSelection>(), QCPDataSelection(QCPDataRange(0, 1)));
}

void TestPolarColorMap::aMapOfPartOfTheTurnShowsEveryCell()
{
    std::vector<double> angles, values;
    for (int i = 0; i < 18; ++i)
    {
        angles.push_back(180.0 + 10.0 * i);
        values.insert(values.end(), { double(i), double(i) });
    }
    const auto map = mArea->colorMap(angles, std::vector<double> { 0.25, 0.75 }, values,
                                     { .colorBar = false });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    const auto hit = [&](double angle)
    {
        const QPointF pixel = mArea->angularAxis()->coordToPixel(angle, 0.5);
        return mMap->hitTest(QCP::Pixels { pixel.x(), pixel.y() }, nullptr).has_value();
    };
    QVERIFY(hit(200));
    QVERIFY(hit(300));
    QVERIFY(!hit(90));
    QVERIFY(sameColour(pixelAt(*mPlot, pixelFor(*mArea, 300, 0.5)), colourOf(*mMap, 12)));
}

void TestPolarColorMap::newDataIsAnnouncedOnceItIsThere()
{
    const auto map = mArea->colorMap(
        std::vector<double> { 0, 90, 180, 270 }, std::vector<double> { 0.25, 0.75 },
        std::vector<double> { 0, 1, 2, 3, 4, 5, 6, 7 });
    QVERIFY(map);
    mMap = map.get();
    mPlot->replot(); // its job runs from here
    const std::shared_ptr<QCPDataSource2D> newer
        = std::make_shared<QCPSoADataSource2D<QVector<double>, QVector<double>, QVector<double>>>(
            QVector<double> { 0, 90, 180, 270 }, QVector<double> { 0.25, 0.75 },
            QVector<double> { 7, 6, 5, 4, 3, 2, 1, 0 });
    mMap->setDataSource(newer);
    int early = 0, announced = 0;
    connect(mMap, &QCPPlottable::dataCommitted, this,
            [&]
            {
                ++announced;
                early += mMap->pipeline().result() == nullptr;
            });
    settle(*mPlot, mMap);
    QCOMPARE(announced, 1);
    QCOMPARE(early, 0);
}

void TestPolarColorMap::theAxesAreAboveTheMap()
{
    const auto map = mArea->colorMap(std::vector<double> { 0, 180 }, std::vector<double> { 0.25, 0.75 },
                                     std::vector<double> { 0, 1, 2, 3 });
    QVERIFY(map);
    mMap = map.get();
    const auto extra = mArea->addRadialAxis();
    QCOMPARE(mArea->angularAxis()->layer(), mPlot->layer("axes"));
    QCOMPARE(mArea->radialAxis()->layer(), mPlot->layer("axes"));
    QCOMPARE(extra->layer(), mPlot->layer("axes"));
    QCOMPARE(mArea->grid()->layer(), mPlot->layer("grid"));
}

void TestPolarColorMap::theMapReachesTheRimAllAround()
{
    const auto map = mArea->colorMap(std::vector<double> { 0, 180 }, std::vector<double> { 0.25, 0.75 },
                                     std::vector<double> { 1, 1, 1, 1 },
                                     { .gradient = QCPColorGradient::gpViridis });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const QPointF centre = mArea->center();
    const int reach = int(mArea->radius()) - 1;
    // Beside the axis lines and ticks, which are above the map.
    for (const int side : { -1, 1 })
        QVERIFY(image.pixelColor(int(centre.x()) + 4, int(centre.y()) + side * reach) != QColor(Qt::white));
}
