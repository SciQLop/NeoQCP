#include "test-polar-colormap.h"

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
    for (int i = 0; i < 10 && plot.isRepaintQueued(); ++i)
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
    return plot.toPixmap(400, 300).toImage().pixelColor(point);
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
            const double z = double(ix) + 2.0 * double(iy);
            const QColor got = pixelAt(*mPlot, pixelFor(*mArea, angles[ix], radii[iy]));
            QVERIFY2(sameColour(got, colourOf(*mMap, z)),
                     qPrintable(QStringLiteral("cell (%1,%2): got %3 expected %4")
                                    .arg(ix)
                                    .arg(iy)
                                    .arg(got.name(), colourOf(*mMap, z).name())));
        }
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
          .dataRange = QCPRange(1, 100), .colorBar = false });
    QVERIFY(map);
    mMap = map.get();
    settle(*mPlot, mMap);
    const QColor got = pixelAt(*mPlot, pixelFor(*mArea, 45.0, 0.5));
    const QColor expected = colourOf(*mMap, 10.0);
    QVERIFY2(sameColour(got, expected),
             qPrintable(QStringLiteral("log colour got %1 expected %2")
                            .arg(got.name(), expected.name())));
    mMap->setDataScale(QCPScale::linear());
    mMap->setDataRange(QCPRange(1, 100));
    settle(*mPlot, mMap);
    const QColor linear = pixelAt(*mPlot, pixelFor(*mArea, 45.0, 0.5));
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
    for (const qcp::QCPDrawCommand& command : mMap->mCore.recordedList().commands)
        if (const auto* image = std::get_if<qcp::ImageCmd>(&command))
            screenImage = image->pixels->image.size();
    QVERIFY(screenImage.width() > 0);
    const QImage exported = mPlot->toPixmap(800, 600).toImage();
    QVERIFY(!exported.isNull());
    QSize exportImage;
    for (const qcp::QCPDrawCommand& command : mMap->mCore.recordedList().commands)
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

    scale->rescaleDataRange(true);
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
