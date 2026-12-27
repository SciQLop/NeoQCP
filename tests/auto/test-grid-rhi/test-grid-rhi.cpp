#include "test-grid-rhi.h"
#include "../../../src/painting/plottable-rhi-layer.h"
#include "../../../src/qcp.h"
#include "../../../src/painting/grid-rhi-layer.h"
#include "../../../src/plottables/plottable-draw-utils.h"
#include "keep-images.h"
#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed

namespace {
bool showAndHasRhiGrid(QCustomPlot* plot)
{
    plot->show();
    if (!QTest::qWaitForWindowExposed(plot))
        return false;
    QCoreApplication::processEvents();
    return plot->rhi() != nullptr;
}
} // namespace

void TestGridRhi::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(-5, 5);
    mPlot->yAxis->setRange(-5, 5);
    mPlot->replot();
}

void TestGridRhi::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestGridRhi::theGridLayerIsMadeWithTheRhi()
{
    QVERIFY(!mPlot->gridRhiLayer());
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(mPlot->gridRhiLayer());
}

// The GPU tick marks were only made for the plot's own axis rects, but every axis left its ticks
// to them: a colour scale's axis (its private rect is no layout element) had none on screen.
void TestGridRhi::colorScaleTicksAreDrawnOnScreen()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    auto* map = mPlot->add<QCPColorMap>().get();
    map->data()->setSize(QCP::GridSize { 4, 4 });
    map->data()->setRange(QCP::Extent { QCPRange(-5, 5), QCPRange(-5, 5) });
    map->setColorScale(mPlot->axisRect()->colorScale());
    QCPColorGradient light; // no dark texel: a dark pixel on the scale is its axis
    light.setColorStopAt(0, Qt::white);
    light.setColorStopAt(1, Qt::yellow);
    map->setGradient(light);
    map->setDataRange(QCPRange(0, 10));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    const QImage frame = mPlot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(mPlot->width(), mPlot->height()), .scale = dpr }).toImage();
    // The bar itself: its ticks point inwards, where nothing else is dark. Counted as runs of
    // inked rows, one per tick, so a tick's thickness (a cosmetic pen is one device pixel on a
    // painted screen buffer, two in a 2x export) does not count.
    const QRect bar = mPlot->axisRect()->colorScale()->axis()->axisRect()->rect();
    const auto ticks = [&](const QImage& image)
    {
        int runs = 0;
        bool previous = false;
        for (int y = qRound((bar.top() + 2) * dpr); y < qRound((bar.bottom() - 1) * dpr); ++y)
        {
            bool inked = false;
            for (int x = qRound((bar.left() + 2) * dpr); x < qRound((bar.right() - 1) * dpr); ++x)
                inked = inked || image.pixelColor(x, y).lightness() < 160;
            runs += inked && !previous;
            previous = inked;
        }
        return runs;
    };
    const int onScreen = ticks(frame), inExport = ticks(exported);
    if (inExport == 0 || onScreen != inExport)
        keepImagesForCi(QStringLiteral("colorScaleTicksAreDrawnOnScreen"), frame, exported);
    QVERIFY2(inExport > 0, "the export has no tick inside the bar");
    QCOMPARE(onScreen, inExport);
}

// A symlog axis maps its ticks on the CPU and uploads them linear: each GPU grid line lands where
// coordToPixel puts its tick, like the painter's grid in an export, and a wider band moves the
// lines.
void TestGridRhi::aGpuGridOnSymlogMatchesThePainterGrid()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    mPlot->xAxis->setScale(QCPScale::symlog(2));
    mPlot->xAxis->setRange(-100, 100);
    mPlot->yAxis->grid()->setVisible(false);
    mPlot->xAxis->grid()->setSubGridVisible(false);
    // A crisp black grid: the default light grey sits at the lightness threshold itself.
    mPlot->xAxis->grid()->setPen(QPen(Qt::black, 1));
    auto ticker = QSharedPointer<QCPAxisTickerText>::create();
    // Interior ticks: a tick on the rect's own edge lands under the frame, not on a grid pixel.
    const QVector<double> ticks { -50, -10, 2, 10, 50 };
    for (const double tick : ticks)
        ticker->addTick(tick, QString::number(tick));
    mPlot->xAxis->setTicker(ticker);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    const QImage frame = mPlot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(mPlot->width(), mPlot->height()), .scale = dpr }).toImage();
    const QRect rect = mPlot->axisRect()->rect();
    const int row = qRound((rect.top() + rect.height() * 0.4) * dpr);

    const auto columnOf = [&](double value)
    { return qRound(mPlot->xAxis->coordToPixel(value) * dpr); };
    const auto inked = [&](const QImage& image, int column)
    {
        for (int dx = -1; dx <= 1; ++dx)
            if (image.pixelColor(qBound(0, column + dx, image.width() - 1), row).lightness() < 128)
                return true;
        return false;
    };

    for (const double tick : ticks)
    {
        QVERIFY2(inked(frame, columnOf(tick)),
                 qPrintable(QStringLiteral("no grid line on screen at tick %1").arg(tick)));
        QVERIFY2(inked(exported, columnOf(tick)),
                 qPrintable(QStringLiteral("no grid line in the export at tick %1").arg(tick)));
    }
    QVERIFY2(!inked(frame, columnOf(5.0)), "a grid line at a value that is no tick");
    QVERIFY2(!inked(exported, columnOf(5.0)), "a grid line at a value that is no tick (export)");

    // The grid cache keys on the whole scale: a wider band moves x = 2 and the line follows.
    // setScale installs the scale's own ticker, so the text ticker goes back on after it.
    const int oldColumn = columnOf(2.0);
    mPlot->xAxis->setScale(QCPScale::symlog(3));
    mPlot->xAxis->setTicker(ticker);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();
    const QImage moved = mPlot->grabFramebuffer();
    QVERIFY2(columnOf(2.0) != oldColumn, "symlog(3) must map x = 2 to another pixel");
    QVERIFY2(inked(moved, columnOf(2.0)),
             "the grid did not follow symlog(2) -> symlog(3)");
    QVERIFY2(!inked(moved, oldColumn),
             "the grid kept its old line after symlog(2) -> symlog(3)");
}

// A width-0 pen is one device pixel on a painted screen buffer: half a logical pixel on a 2x
// screen, while the GPU layers and a 2x export draw it one logical pixel wide. The painted lines
// must match the export at the screen's ratio; at ratio 1 both are one pixel.
void TestGridRhi::thinLinesAreOneLogicalPixelOnScreen()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    mPlot->xAxis->grid()->setVisible(false);
    mPlot->yAxis->grid()->setVisible(false);
    mPlot->xAxis->setTicks(false); // the base line alone: the ticks are GPU-drawn on screen
    mPlot->xAxis->setSubTicks(false);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    const QImage frame = mPlot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(mPlot->width(), mPlot->height()), .scale = dpr }).toImage();
    // The bottom axis' width-0 base line, which the painter draws.
    const int x = qRound(mPlot->xAxis->coordToPixel(0.3) * dpr);
    const int bottom = mPlot->axisRect()->rect().bottom();
    // The ink across the line, in device pixels of black: a line one device pixel wide spread
    // over two half-grey ones counts one, like a crisp one.
    const auto ink = [&](const QImage& image)
    {
        double sum = 0;
        for (int y = qRound((bottom - 4) * dpr); y <= qRound((bottom + 4) * dpr); ++y)
            sum += (255 - image.pixelColor(x, y).lightness()) / 255.0;
        return sum;
    };
    const double onScreen = ink(frame), inExport = ink(exported);
    if (qAbs(onScreen - inExport) > 0.25 * inExport)
        keepImagesForCi(QStringLiteral("thinLinesAreOneLogicalPixelOnScreen"), frame, exported);
    QVERIFY2(inExport > 0.5, "the export has no axis base line");
    QVERIFY2(qAbs(onScreen - inExport) <= 0.25 * inExport,
             qPrintable(QStringLiteral("base line ink: screen %1, export %2 device pixels")
                            .arg(onScreen)
                            .arg(inExport)));
}

void TestGridRhi::replotDoesNotCrash()
{
    mPlot->replot();
    QVERIFY(true);
}

void TestGridRhi::replotWithSubGridDoesNotCrash()
{
    mPlot->xAxis->grid()->setSubGridVisible(true);
    mPlot->yAxis->grid()->setSubGridVisible(true);
    mPlot->replot();
    QVERIFY(true);
}

void TestGridRhi::replotWithZeroLineDoesNotCrash()
{
    mPlot->xAxis->setRange(-10, 10);
    mPlot->yAxis->setRange(-10, 10);
    mPlot->xAxis->grid()->setZeroLinePen(QPen(Qt::black, 1, Qt::SolidLine));
    mPlot->yAxis->grid()->setZeroLinePen(QPen(Qt::black, 1, Qt::SolidLine));
    mPlot->replot();
    QVERIFY(true);
}

void TestGridRhi::replotWithLogAxisDoesNotCrash()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(0.01, 1000);
    mPlot->xAxis->setTicker(QSharedPointer<QCPAxisTickerLog>(new QCPAxisTickerLog));
    mPlot->replot();
    QVERIFY(true);
}

void TestGridRhi::replotWithReversedAxisDoesNotCrash()
{
    mPlot->xAxis->setRangeReversed(true);
    mPlot->yAxis->setRangeReversed(true);
    mPlot->replot();
    QVERIFY(true);
}

void TestGridRhi::replotMultipleAxisRectsDoesNotCrash()
{
    QVERIFY(mPlot->plotLayout()->addElement(0, 1, std::make_unique<QCPAxisRect>(mPlot)));
    mPlot->replot();
    QVERIFY(true);
}

void TestGridRhi::exportStillUsesQPainter()
{
    QPixmap pm = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 150) });
    QVERIFY(!pm.isNull());
    QCOMPARE(pm.width(), 200);
    QCOMPARE(pm.height(), 150);
}

// A shown plot draws QCPGraph lines and fills on the GPU. toPixmap() and the raster saves
// paint with pmNoCaching only, and the line/fill code checked pmVectorized alone, so the
// export sent them to the live GPU layer and the image came out without them.
void TestGridRhi::rasterExportOfAShownPlotKeepsGpuLinesAndFills()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU line path needs a real backend");
    QCPGraph* graph = mPlot->addGraph();
    graph->setData(QVector<double> { -4, 0, 4 }, QVector<double> { -4, 4, -4 });
    graph->setPen(QPen(Qt::red, 4));
    graph->setBrush(QBrush(Qt::blue));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    const QImage image = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    int red = 0, blue = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor c = image.pixelColor(x, y);
            red += c.red() > 200 && c.green() < 60 && c.blue() < 60;
            blue += c.blue() > 200 && c.red() < 60 && c.green() < 60;
        }
    QVERIFY2(red > 100, qPrintable(QStringLiteral("line pixels: %1").arg(red)));
    QVERIFY2(blue > 1000, qPrintable(QStringLiteral("fill pixels: %1").arg(blue)));
}

// QCPLayer::replot() repaints one buffered layer. It cleared the paint buffer but not the
// layer's GPU geometry, so every partial replot added the plottables' lines once more.
void TestGridRhi::layerReplotDoesNotStackGpuGeometry()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — GPU geometry needs a real backend");
    QVERIFY(mPlot->addLayer("cursor", mPlot->layer("main"), QCustomPlot::limAbove));
    QCPLayer* layer = mPlot->layer("cursor");
    layer->setMode(QCPLayer::lmBuffered);
    QCPGraph* graph = mPlot->addGraph();
    graph->setLayer(QCPHandle<QCPLayer>(layer));
    graph->setData(QVector<double> { -4, 0, 4 }, QVector<double> { -4, 4, -4 });
    graph->setPen(QPen(Qt::red, 2));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();
    auto* prl = mPlot->plottableRhiLayer(layer);
    QVERIFY(prl);
    const auto entries = prl->drawEntries().size();
    QVERIFY(entries > 0);

    for (int i = 0; i < 3; ++i)
        layer->replot();
    QCOMPARE(prl->drawEntries().size(), entries);
}

// The GPU fill of a QCPGraph took brush().color() only: a gradient became a flat colour (black
// for a QLinearGradient, whose colour() is black) on screen, while exports painted the gradient.
void TestGridRhi::gradientGraphFillLooksTheSameOnScreenAndInExports()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU fill needs a real backend");
    mPlot->xAxis->grid()->setVisible(false);
    mPlot->yAxis->grid()->setVisible(false);
    QCPGraph* graph = mPlot->addGraph();
    graph->setData(QVector<double> { -5, 5 }, QVector<double> { 4, 4 });
    graph->setPen(Qt::NoPen);
    QLinearGradient gradient(0, 0, 0, 300);
    gradient.setColorAt(0, Qt::red);
    gradient.setColorAt(1, Qt::blue);
    graph->setBrush(gradient);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    const QImage screen = mPlot->grabFramebuffer();
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300), .scale = screen.devicePixelRatio() }).toImage();
    const int x = qRound(mPlot->xAxis->coordToPixel(0) * screen.devicePixelRatio());
    const int y = qRound(mPlot->yAxis->coordToPixel(2) * screen.devicePixelRatio());
    const QColor onScreen = screen.pixelColor(x, y), inExport = exported.pixelColor(x, y);
    QVERIFY2(qAbs(onScreen.red() - inExport.red()) < 40 && qAbs(onScreen.blue() - inExport.blue()) < 40,
             qPrintable(QString("screen %1, export %2").arg(onScreen.name(), inExport.name())));
}

// The GPU grid drew every line solid: QCustomPlot's default dotted grid was solid on screen and
// dotted only in exports.
namespace {
/*! The share of the axis rect's rows inked where the vertical grid line at \a coord is drawn.
  The line may sit across a pixel boundary (the screen antialiases it, the export does not): a
  row counts when any of the device columns around the line is dark. */
double gridLineInk(const QImage& image, QCustomPlot* plot, double coord, double dpr)
{
    const int x = qRound(plot->xAxis->coordToPixel(coord) * dpr);
    const QRect r = plot->axisRect()->rect();
    int ink = 0, all = 0;
    for (int y = qRound((r.top() + 5) * dpr); y < qRound((r.bottom() - 5) * dpr); ++y, ++all)
    {
        bool dark = false;
        for (int dx = -qCeil(dpr); dx <= qCeil(dpr); ++dx)
            dark = dark || image.pixelColor(x + dx, y).lightness() < 128;
        ink += dark;
    }
    return double(ink) / all;
}
} // namespace

void TestGridRhi::dashedGridPenIsDashedOnScreen()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    mPlot->yAxis->grid()->setVisible(false);
    mPlot->xAxis->grid()->setPen(QPen(Qt::black, 2, Qt::DashLine));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    const QImage frame = mPlot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300), .scale = dpr }).toImage();
    double tick = 0; // a tick other than 0, which the zero-line pen draws
    for (double t : mPlot->xAxis->tickVector())
        if (t != 0 && t > mPlot->xAxis->range().lower && t < mPlot->xAxis->range().upper)
            tick = t;
    const double onScreen = gridLineInk(frame, mPlot, tick, dpr);
    const double inExport = gridLineInk(exported, mPlot, tick, dpr);
    if (onScreen >= 0.95 || qAbs(onScreen - inExport) >= 0.1)
        keepImagesForCi(QStringLiteral("dashedGridPenIsDashedOnScreen"), frame, exported);
    QVERIFY2(onScreen < 0.95, qPrintable(QString("solid on screen: %1").arg(onScreen)));
    QVERIFY2(qAbs(onScreen - inExport) < 0.1,
             qPrintable(QString("screen %1, export %2").arg(onScreen).arg(inExport)));
}

// The zero line has its own pen. The screen drew the tick's grid line over it, so a dark grid pen
// hid the light zero line there, while the export drew the zero line alone.
void TestGridRhi::zeroLineIsNotOverdrawnOnScreen()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    mPlot->yAxis->grid()->setVisible(false);
    mPlot->xAxis->grid()->setPen(QPen(Qt::black, 2));
    mPlot->xAxis->grid()->setZeroLinePen(QPen(QColor(220, 220, 220), 2));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    const QImage frame = mPlot->grabFramebuffer();
    const double dpr = frame.devicePixelRatio();
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300), .scale = dpr }).toImage();
    QCOMPARE(gridLineInk(exported, mPlot, 0, dpr), 0.0);
    QCOMPARE(gridLineInk(frame, mPlot, 0, dpr), 0.0);
}

namespace {
//! Ticks at the halves only, and nothing but the zero line drawn.
void showOnlyTheZeroLine(QCustomPlot* plot)
{
    auto halves = QSharedPointer<QCPAxisTickerFixed>::create();
    halves->setTickOrigin(0.5);
    plot->xAxis->setTicker(halves);
    plot->xAxis->setSubTicks(false);
    plot->yAxis->grid()->setVisible(false);
    plot->xAxis->grid()->setPen(Qt::NoPen);
    plot->xAxis->grid()->setZeroLinePen(QPen(Qt::black, 2));
}
} // namespace

void TestGridRhi::theZeroLineIsDrawnBetweenTicks()
{
    showOnlyTheZeroLine(mPlot);
    mPlot->xAxis->setRange(-0.3, 8.1);
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QVERIFY(gridLineInk(exported, mPlot, 0, 1) > 0.95);

    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    mPlot->xAxis->setRange(0.1, 8.4); // the same ticks, no zero
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();
    mPlot->xAxis->setRange(-0.3, 8.1);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();
    const QImage frame = mPlot->grabFramebuffer();
    QVERIFY(gridLineInk(frame, mPlot, 0, frame.devicePixelRatio()) > 0.95);
}

// Near zero in data is not near zero on screen: a wide symlog axis has ticks a pixel test keeps apart.
void TestGridRhi::theZeroLineReplacesNoOtherTickOfASymlogAxis()
{
    mPlot->yAxis->grid()->setVisible(false);
    mPlot->xAxis->grid()->setPen(QPen(Qt::black, 2));
    mPlot->xAxis->grid()->setZeroLinePen(QPen(QColor(230, 230, 230), 2));
    mPlot->xAxis->setScale(QCPScale::symlog(1.0));
    mPlot->xAxis->setRange(-1e7, 1e7);
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QVERIFY(mPlot->xAxis->tickVector().contains(1.0));
    QVERIFY(gridLineInk(exported, mPlot, 1, 1) > 0.95);
    QCOMPARE(gridLineInk(exported, mPlot, 0, 1), 0.0);

    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();
    const QImage frame = mPlot->grabFramebuffer();
    QVERIFY(gridLineInk(frame, mPlot, 1, frame.devicePixelRatio()) > 0.95);
    QCOMPARE(gridLineInk(frame, mPlot, 0, frame.devicePixelRatio()), 0.0);
}

void TestGridRhi::aSubTickAtZeroDoesNotHideTheZeroLineOnScreen()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    showOnlyTheZeroLine(mPlot);
    mPlot->xAxis->setRange(-2, 2);
    mPlot->xAxis->setSubTicks(true); // one sub tick at least halves each step, so zero is one
    mPlot->xAxis->ticker()->setTickCount(5);
    mPlot->xAxis->grid()->setSubGridVisible(true);
    mPlot->xAxis->grid()->setSubGridPen(QPen(QColor(220, 220, 220), 2));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();
    const QImage frame = mPlot->grabFramebuffer();
    QVERIFY(gridLineInk(frame, mPlot, 0, frame.devicePixelRatio()) > 0.95);
}

void TestGridRhi::theGridOnScreenFollowsItsTicksAndPen()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the GPU grid needs a real backend");
    mPlot->yAxis->grid()->setVisible(false);
    mPlot->xAxis->grid()->setPen(QPen(Qt::black, 2));
    const auto inkAt = [&](double tick)
    {
        mPlot->replot(QCustomPlot::rpImmediateRefresh);
        QCoreApplication::processEvents();
        const QImage frame = mPlot->grabFramebuffer();
        return gridLineInk(frame, mPlot, tick, frame.devicePixelRatio());
    };
    QVERIFY(inkAt(2) > 0.95);
    mPlot->xAxis->setRange(100, 200);
    QVERIFY(inkAt(140) > 0.95);
    mPlot->xAxis->grid()->setPen(QPen(QColor(230, 230, 230), 2));
    QCOMPARE(inkAt(140), 0.0);
}

void TestGridRhi::tickMarksFollowPanWithoutRebuild()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the grid RHI layer needs a real backend");
    // Sub-ticks are recomputed from the exact range edges, so even a pan that
    // keeps the same major ticks shifts the sub-tick set near the boundary and
    // would trigger the (correct, pre-existing) full-rebuild path. Disable them
    // so this test isolates the tick-mark-pixel re-bake this fix is about.
    mPlot->xAxis->setSubTicks(false);
    // Ranges chosen so a small pan keeps the same major tick set.
    mPlot->xAxis->setRange(0.5, 10.5);
    mPlot->yAxis->setRange(0.5, 10.5);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    auto* grl = mPlot->gridRhiLayer();
    QVERIFY(grl);
    auto upload = [&]() {
        QRhiResourceUpdateBatch* batch = mPlot->rhi()->nextResourceUpdateBatch();
        grl->uploadResources(batch, mPlot->rhiOutputSize(), float(mPlot->bufferDevicePixelRatio()),
                             mPlot->rhi()->isYUpInNDC());
        batch->release();
    };
    upload();

    int tickGroup = -1;
    for (int i = 0; i < grl->drawGroups().size(); ++i)
        if (!grl->drawGroups()[i].isGridLines) { tickGroup = i; break; }
    QVERIFY(tickGroup >= 0);
    const auto groupsBefore = grl->drawGroups().size();
    QRhiBuffer* uboBefore = grl->drawGroups()[tickGroup].uniformBuffer;
    const int groupFloatOffset = grl->drawGroups()[tickGroup].vertexOffset * 11;
    const int groupVertexCount = grl->drawGroups()[tickGroup].vertexCount;
    const double firstTick = mPlot->xAxis->tickVector().first();

    // The tick group interleaves both axes' vertices; the internal axis emission
    // order (which axis comes first within the group) is not part of the public
    // contract, so locate the x axis's first major-tick vertex by its known pixel
    // position rather than assuming it is at the group's first vertex.
    int floatOffset = -1;
    const float expectedXBefore = float(mPlot->xAxis->coordToPixel(firstTick));
    for (int v = 0; v < groupVertexCount; ++v)
    {
        const int off = groupFloatOffset + v * 11;
        if (qAbs(grl->stagingVertices()[off] - expectedXBefore) < 1.0f)
        {
            floatOffset = off;
            break;
        }
    }
    QVERIFY(floatOffset >= 0);
    const float xBefore = grl->stagingVertices()[floatOffset];
    QVERIFY(qAbs(xBefore - expectedXBefore) < 1.0f);

    const auto ticksBefore = mPlot->xAxis->tickVector();
    mPlot->xAxis->setRange(0.6, 10.6);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(mPlot->xAxis->tickVector(), ticksBefore); // same ticks: no rebuild expected
    upload();

    QCOMPARE(grl->drawGroups().size(), groupsBefore);
    QCOMPARE(grl->drawGroups()[tickGroup].uniformBuffer, uboBefore); // no group churn
    const float xAfter = grl->stagingVertices()[floatOffset];
    QVERIFY(xAfter != xBefore);
    QVERIFY(qAbs(xAfter - float(mPlot->xAxis->coordToPixel(firstTick))) < 1.0f);
}

void TestGridRhi::gridLinesStayAlignedWithTicksAtEpochScale()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the grid RHI layer needs a real backend");

    // A 2025-epoch-scale range (~1.757e9), as wide as a 40 minute plot: large
    // enough in magnitude that a naive float32 cast of the raw coordinate
    // loses ~128s of precision (2^(30-23) ULP at this magnitude) -- a
    // sizeable fraction of the 2400s span. The offset keeps `lower` off a
    // "nice" tick value -- otherwise the first tick equals `lower` exactly
    // and both round to the same float32, masking the bug by coincidence.
    const double lower = 1757000000.0 + 37.123;
    const double upper = lower + 2400.0;
    mPlot->xAxis->setRange(lower, upper);
    mPlot->xAxis->setSubTicks(false);
    mPlot->yAxis->grid()->setVisible(false); // isolate the x axis's grid lines
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    auto* grl = mPlot->gridRhiLayer();
    QVERIFY(grl);
    QRhiResourceUpdateBatch* batch = mPlot->rhi()->nextResourceUpdateBatch();
    grl->uploadResources(batch, mPlot->rhiOutputSize(), float(mPlot->bufferDevicePixelRatio()),
                         mPlot->rhi()->isYUpInNDC());
    batch->release();

    QVERIFY(!mPlot->xAxis->tickVector().isEmpty());
    const double tickValue = mPlot->xAxis->tickVector().first();
    const float expectedPixel = float(mPlot->xAxis->coordToPixel(tickValue));

    int gridGroup = -1;
    for (int i = 0; i < grl->drawGroups().size(); ++i)
        if (grl->drawGroups()[i].isGridLines) { gridGroup = i; break; }
    QVERIFY(gridGroup >= 0);
    const auto& group = grl->drawGroups()[gridGroup];
    QVERIFY(group.vertexCount > 0);

    const auto* params = grl->lastUboParams(group.axisRect);
    QVERIFY(params);

    // The y grid is hidden and sub-ticks are off, so the group's first vertex
    // is unambiguously the first major x tick's line.
    const float vx = grl->stagingVertices()[group.vertexOffset * 11];

    // Reproduce the vertex shader's linear transform in float32: the actual
    // pixel position the GPU will draw, not the CPU-precise coordToPixel().
    const float t = (vx - params->keyRangeLower) / (params->keyRangeUpper - params->keyRangeLower);
    const float shaderPixel = t * params->keyAxisLength + params->keyAxisOffset;

    QVERIFY(qAbs(shaderPixel - expectedPixel) < 1.0f);
}

// A symlog axis zoomed far from zero works in a scale space of a few units, where the whole range
// is a handful of float32 steps: a vertex baked on the absolute scale-space coordinate collapses
// onto those steps and the grid lands tens of pixels off its ticks unless the range is the origin.
void TestGridRhi::aZoomedSymlogGridKeepsTheTicksAligned()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the grid RHI layer needs a real backend");

    mPlot->xAxis->setScale(QCPScale::symlog(2));
    mPlot->xAxis->setRange(1000.0, 1000.01);
    mPlot->xAxis->grid()->setSubGridVisible(false);
    mPlot->yAxis->grid()->setVisible(false);
    auto ticker = QSharedPointer<QCPAxisTickerText>::create();
    const QVector<double> ticks { 1000.0025, 1000.005, 1000.0075 };
    for (const double tick : ticks)
        ticker->addTick(tick, QString::number(tick, 'f', 4));
    mPlot->xAxis->setTicker(ticker);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    auto* grl = mPlot->gridRhiLayer();
    QVERIFY(grl);
    QRhiResourceUpdateBatch* batch = mPlot->rhi()->nextResourceUpdateBatch();
    grl->uploadResources(batch, mPlot->rhiOutputSize(), float(mPlot->bufferDevicePixelRatio()),
                         mPlot->rhi()->isYUpInNDC());
    batch->release();

    int gridGroup = -1;
    for (int i = 0; i < grl->drawGroups().size(); ++i)
        if (grl->drawGroups()[i].isGridLines)
        {
            gridGroup = i;
            break;
        }
    QVERIFY(gridGroup >= 0);
    const auto& group = grl->drawGroups()[gridGroup];
    const auto* params = grl->lastUboParams(group.axisRect);
    QVERIFY(params);
    QCOMPARE(mPlot->xAxis->tickVector(), ticks);

    // The default grid pen is dotted, so one line is many quads: collect where every vertex the
    // shader will draw lands, and check it against the pixels the painter puts the same ticks on.
    const auto& buf = grl->stagingVertices();
    const auto shaderPixel = [&](float vx)
    {
        const float t
            = (vx - params->keyRangeLower) / (params->keyRangeUpper - params->keyRangeLower);
        return t * params->keyAxisLength + params->keyAxisOffset;
    };
    const auto expectedPixel = [&](double tick) { return float(mPlot->xAxis->coordToPixel(tick)); };
    QVector<float> drawn;
    for (int v = 0; v < group.vertexCount; ++v)
        drawn.append(shaderPixel(buf[(group.vertexOffset + v) * 11]));

    for (const double tick : ticks)
    {
        const float expected = expectedPixel(tick);
        bool found = false;
        for (const float pixel : drawn)
            if (qAbs(pixel - expected) < 1.0f)
                found = true;
        QVERIFY2(found,
                 qPrintable(QStringLiteral("no grid line on the GPU at tick %1 (%2 px)")
                                .arg(tick, 0, 'f', 4)
                                .arg(expected)));
    }
    // No vertex lands between the ticks either: snapping moves the line, it does not add one. The
    // vertical axes of the rect draw on its edges, which no tick sits on.
    const QRect rect = mPlot->axisRect()->rect();
    for (const float pixel : drawn)
    {
        if (pixel < rect.left() + 2.0f || pixel > rect.right() - 2.0f)
            continue;
        bool onATick = false;
        for (const double tick : ticks)
            if (qAbs(pixel - expectedPixel(tick)) < 1.0f)
                onATick = true;
        QVERIFY2(onATick,
                 qPrintable(QStringLiteral("a grid line at %1 px, which is no tick").arg(pixel)));
    }
}

void TestGridRhi::noGpuLayerIsOfferedWhileExporting()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available");
    QCPLayer* layer = mPlot->layer("main");
    QVERIFY(qcp::gpuLayer(mPlot, layer, false) != nullptr);
    QVERIFY(qcp::gpuLayer(mPlot, layer, true) == nullptr);
}

// The ticks of an axis whose grid was deleted are still drawn: an unchanged frame must not rebuild.
void TestGridRhi::deletedGridKeepsTickCache()
{
    if (!showAndHasRhiGrid(mPlot))
        QSKIP("No QRhi available — the grid RHI layer needs a real backend");
    delete mPlot->xAxis->grid();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCoreApplication::processEvents();

    auto* grl = mPlot->gridRhiLayer();
    QVERIFY(grl);
    auto upload = [&]() {
        QRhiResourceUpdateBatch* batch = mPlot->rhi()->nextResourceUpdateBatch();
        grl->uploadResources(batch, mPlot->rhiOutputSize(), float(mPlot->bufferDevicePixelRatio()),
                             mPlot->rhi()->isYUpInNDC());
        batch->release();
    };
    upload();
    QVERIFY(!grl->drawGroups().isEmpty());
    QRhiBuffer* uboBefore = grl->drawGroups().first().uniformBuffer;

    upload();

    QCOMPARE(grl->drawGroups().first().uniformBuffer, uboBefore);
    QVERIFY(mPlot->xAxis->gridIfExists() == nullptr);
}
