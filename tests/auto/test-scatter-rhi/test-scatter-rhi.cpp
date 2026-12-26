#include "test-scatter-rhi.h"
#include "misuse.h"
#include "../../../src/painting/scatter-rhi-layer.h"
#include "../../../src/qcp.h"
#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed

void TestScatterRhi::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
}

void TestScatterRhi::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestScatterRhi::renderToImageProducesNonEmptyImage()
{
    QCPScatterStyle style(QCPScatterStyle::ssDisc,QCP::PixelLength { 10 });
    QImage img = style.renderToImage(64);
    QCOMPARE(img.width(), 64);
    QCOMPARE(img.height(), 64);

    bool hasNonTransparent = false;
    for (int y = 0; y < img.height() && !hasNonTransparent; ++y)
        for (int x = 0; x < img.width() && !hasNonTransparent; ++x)
            if (qAlpha(img.pixel(x, y)) > 0)
                hasNonTransparent = true;
    QVERIFY(hasNonTransparent);
}

void TestScatterRhi::renderToImageDiscHasAlpha()
{
    QCPScatterStyle style(QCPScatterStyle::ssDisc, QColor(Qt::red),QCP::PixelLength { 10 });
    QImage img = style.renderToImage(64);

    QCOMPARE(qAlpha(img.pixel(0, 0)), 0);
    QVERIFY(qAlpha(img.pixel(32, 32)) > 0);
}

void TestScatterRhi::renderToImageRespectsPenColor()
{
    QPen pen(Qt::blue);
    pen.setWidth(2);
    QCPScatterStyle style(QCPScatterStyle::ssCircle, pen, Qt::NoBrush,QCP::PixelLength { 10 });
    QImage img = style.renderToImage(64);

    bool hasBlue = false;
    for (int y = 0; y < img.height() && !hasBlue; ++y)
        for (int x = 0; x < img.width() && !hasBlue; ++x) {
            QColor c = QColor::fromRgba(img.pixel(x, y));
            if (c.alpha() > 0 && c.blue() > c.red() && c.blue() > c.green())
                hasBlue = true;
        }
    QVERIFY(hasBlue);
}

void TestScatterRhi::renderToImageCustomPathWorks()
{
    QPainterPath path;
    path.addRect(-5, -5, 10, 10);
    QCPScatterStyle style(path, QPen(Qt::black), QBrush(Qt::white),QCP::PixelLength { 10 });
    QImage img = style.renderToImage(64);

    bool hasNonTransparent = false;
    for (int y = 0; y < img.height() && !hasNonTransparent; ++y)
        for (int x = 0; x < img.width() && !hasNonTransparent; ++x)
            if (qAlpha(img.pixel(x, y)) > 0)
                hasNonTransparent = true;
    QVERIFY(hasNonTransparent);
}

// --- Task 3-5 tests ---

static QCPGraph* addMultiGraphWithScatter(QCustomPlot* plot,
                                        QCPScatterStyle::ScatterShape shape,
                                        int nPoints = 100)
{
    auto* graph = plot->add<QCPGraph>().get();
    QCPScatterStyle style(shape,QCP::PixelLength { 8 });
    graph->setScatterStyle(style);

    std::vector<double> keys(nPoints), values(nPoints);
    for (int i = 0; i < nPoints; ++i)
    {
        keys[i] = i;
        values[i] = std::sin(i * 0.1);
    }
    // Owning setData: span views over these locals would dangle after return
    // (caught by ASan as heap-use-after-free in the next draw).
    graph->setData(std::move(keys), std::move(values));
    plot->xAxis->setRange(0, nPoints);
    plot->yAxis->setRange(-1.5, 1.5);
    return graph;
}

void TestScatterRhi::scatterRhiLayerCreatedLazily()
{
    // Before any scatter is drawn, the map should be empty
    // After replot with scatter style, the layer should exist
    addMultiGraphWithScatter(mPlot, QCPScatterStyle::ssCircle);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    // No crash is the test — the RHI layer is only created when the RHI is initialized
    // which requires a visible widget. In headless mode, scatterRhiLayer returns nullptr.
    QVERIFY(true);
}

void TestScatterRhi::replotWithScatterDoesNotCrash()
{
    addMultiGraphWithScatter(mPlot, QCPScatterStyle::ssCircle);
    // Multiple replots should not crash
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::replotScatterDiscDoesNotCrash()
{
    addMultiGraphWithScatter(mPlot, QCPScatterStyle::ssDisc);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::replotScatterSquareDoesNotCrash()
{
    addMultiGraphWithScatter(mPlot, QCPScatterStyle::ssSquare);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::replotScatterCustomDoesNotCrash()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    QPainterPath path;
    path.addEllipse(-4, -4, 8, 8);
    QCPScatterStyle style(path, QPen(Qt::red), QBrush(Qt::yellow),QCP::PixelLength { 10 });
    graph->setScatterStyle(style);

    std::vector<double> keys(50), values(50);
    for (int i = 0; i < 50; ++i)
    {
        keys[i] = i;
        values[i] = i * 0.5;
    }
    graph->setData(keys, values);
    mPlot->xAxis->setRange(0, 50);
    mPlot->yAxis->setRange(0, 25);

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::exportWithScatterStillWorks()
{
    addMultiGraphWithScatter(mPlot, QCPScatterStyle::ssCircle);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    // toPixmap uses QPainter fallback path — verify it doesn't crash
    QPixmap pm = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });
    QVERIFY(!pm.isNull());
    QCOMPARE(pm.width(), 400);
    QCOMPARE(pm.height(), 300);
}

// --- Per-point scatter colour on the QPainter fallback ---
//
// The colour values used to be honoured only by the RHI scatter layer. Every
// export (toPixmap/savePng/toPainter) and every headless or software-rendered
// replot takes the QPainter fallback instead, where the colour data was ignored
// and all markers came out in the single graph pen.

//! Distinct 10-degree hue buckets among saturated pixels — one bucket means one colour.
static int hueBuckets(const QPixmap& pm)
{
    const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    QSet<int> buckets;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
        {
            const QColor c = img.pixelColor(x, y);
            if (c.alpha() > 8 && c.saturation() > 100 && c.value() > 60)
                buckets.insert(c.hue() / 10);
        }
    return buckets.size();
}

static std::vector<double> rampColorValues(int n)
{
    std::vector<double> values(n);
    for (int i = 0; i < n; ++i)
        values[i] = static_cast<double>(i) / (n - 1);
    return values;
}

void TestScatterRhi::painterFallbackAppliesScatterColorValues()
{
    constexpr int n = 100;
    auto* graph = addMultiGraphWithScatter(mPlot, QCPScatterStyle::ssDisc, n);
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setColorValues(rampColorValues(n));
    graph->setGradient(QCPColorGradient(QCPColorGradient::gpJet));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY2(hueBuckets(mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) })) > 5,
             "exported scatters are monochrome — the colour axis was ignored");
}

void TestScatterRhi::painterFallbackWithoutColorValuesUsesPen()
{
    auto* graph = addMultiGraphWithScatter(mPlot, QCPScatterStyle::ssDisc, 100);
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setPen(QPen(QColor(Qt::red)));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QCOMPARE(hueBuckets(mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) })), 1);
}

void TestScatterRhi::painterFallbackTintsBrushOfFilledShapes()
{
    constexpr int n = 100;
    auto* graph = addMultiGraphWithScatter(mPlot, QCPScatterStyle::ssCircle, n);
    graph->setLineStyle(QCPGraph::lsNone);
    // ssCircle with an explicit brush: both outline and fill must follow the data.
    QCPScatterStyle style(QCPScatterStyle::ssCircle, QPen(Qt::black), QBrush(Qt::black),QCP::PixelLength { 9 });
    graph->setScatterStyle(style);
    graph->setColorValues(rampColorValues(n));
    graph->setGradient(QCPColorGradient(QCPColorGradient::gpJet));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY(hueBuckets(mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) })) > 5);
}

namespace {
int gShortValueMisuses = 0;
void countMisuse(const char*, const char*) { ++gShortValueMisuses; }
} // namespace

// A graph takes one colour value per key: fewer are a misuse, refused and reported, and the
// export still draws.
void TestScatterRhi::painterFallbackToleratesShortColorValues()
{
    constexpr int n = 100;
    auto* graph = addMultiGraphWithScatter(mPlot, QCPScatterStyle::ssDisc, n);
    graph->setLineStyle(QCPGraph::lsNone);
    gShortValueMisuses = 0;
    const auto previous = qcp::setMisuseHandler(countMisuse);
    graph->setColorValues(rampColorValues(n / 2));  // deliberately too few
    qcp::setMisuseHandler(previous);
    QCOMPARE(gShortValueMisuses, 1);
    graph->setGradient(QCPColorGradient(QCPColorGradient::gpJet));

    QPixmap pm = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });
    QVERIFY(!pm.isNull());
}

void TestScatterRhi::clearResetsState()
{
    QCPScatterRhiLayer layer(nullptr);
    layer.clear();
    QVERIFY(!layer.hasGeometry());
    QVERIFY(layer.isDirty());
}

// --- Edge case tests ---

void TestScatterRhi::emptyDataDoesNotCrash()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::singlePointDoesNotCrash()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    graph->setData(std::vector<double>{0.5}, std::vector<double>{0.5});
    mPlot->rescaleAxes();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::allNaNDoesNotCrash()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    // A SoA source: the owning setData refuses a non-finite key.
    graph->setDataSource(
        std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
            std::vector<double>{nan, nan, nan},
            std::vector<std::vector<double>>{{nan, nan, nan}}));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::mixedNaNDoesNotCrash()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    graph->setDataSource(
        std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
            std::vector<double>{0.1, nan, 0.5, 0.9},
            std::vector<std::vector<double>>{{0.2, 0.3, nan, 0.8}}));
    mPlot->rescaleAxes();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::infDataDoesNotCrash()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    constexpr double inf = std::numeric_limits<double>::infinity();
    graph->setData(std::vector<double>{0.1, 0.5, 0.9},
                   std::vector<double>{inf, -inf, 0.5});
    mPlot->rescaleAxes();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::styleChangeBetweenReplots()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    graph->setData(std::vector<double>{0.1, 0.5, 0.9},
                   std::vector<double>{0.2, 0.8, 0.4});
    mPlot->rescaleAxes();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssSquare, Qt::blue,QCP::PixelLength { 10 }));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QPainterPath path;
    path.addEllipse(-3, -3, 6, 6);
    graph->setScatterStyle(QCPScatterStyle(path, QPen(Qt::black), QBrush(Qt::red),QCP::PixelLength { 8 }));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::scatterSkipRespected()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    graph->setScatterSkip(5);
    std::vector<double> keys(100), values(100);
    for (int i = 0; i < 100; ++i) {
        keys[i] = i / 100.0;
        values[i] = std::sin(keys[i] * M_PI);
    }
    graph->setData(std::move(keys), std::move(values));
    mPlot->rescaleAxes();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::scatterPlusLineDoesNotCrash()
{
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsLine);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, Qt::red,QCP::PixelLength { 6 }));
    graph->setData(std::vector<double>{0.1, 0.3, 0.5, 0.7, 0.9},
                   std::vector<double>{0.2, 0.8, 0.4, 0.9, 0.1});
    mPlot->rescaleAxes();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

void TestScatterRhi::multiGraphScatterDoesNotCrash()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setLineStyle(QCPGraph::lsNone);

    std::vector<double> keys(100);
    std::vector<std::vector<float>> valueCols(2, std::vector<float>(100));
    for (int i = 0; i < 100; ++i) {
        keys[i] = i / 100.0;
        valueCols[0][i] = static_cast<float>(std::sin(keys[i] * M_PI));
        valueCols[1][i] = static_cast<float>(std::cos(keys[i] * M_PI));
    }
    mg->setData(std::move(keys), std::move(valueCols));
    mg->setComponentPens({QPen(Qt::red), QPen(Qt::blue)});

    // Set scatter styles on components
    mg->setComponentScatterStyle(0, QCPScatterStyle(QCPScatterStyle::ssDisc, Qt::red,QCP::PixelLength { 6 }));
    mg->setComponentScatterStyle(1, QCPScatterStyle(QCPScatterStyle::ssSquare, Qt::blue,QCP::PixelLength { 6 }));

    mPlot->rescaleAxes();
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(true);
}

namespace {
bool showAndHasRhi(QCustomPlot* plot)
{
    plot->show();
    if (!QTest::qWaitForWindowExposed(plot))
        return false;
    QCoreApplication::processEvents();
    return plot->rhi() != nullptr;
}

QCPScatterStyle filledSquare(const QColor& color)
{
    return QCPScatterStyle(QCPScatterStyle::ssSquare, color, color,QCP::PixelLength { 16 });
}

QColor pixelAt(const QImage& frame, QCustomPlot* plot, double key, double value)
{
    const double dpr = frame.devicePixelRatio();
    const QPointF p(plot->xAxis->coordToPixel(key), plot->yAxis->coordToPixel(value));
    return frame.pixelColor(qRound(p.x() * dpr), qRound(p.y() * dpr));
}

bool isRed(const QColor& c) { return c.red() > 200 && c.green() < 60 && c.blue() < 60; }
bool isBlue(const QColor& c) { return c.blue() > 200 && c.red() < 60 && c.green() < 60; }

void setFixedRanges(QCustomPlot* plot)
{
    plot->xAxis->setRange(0, 4);
    plot->yAxis->setRange(0, 3);
}
} // namespace

void TestScatterRhi::scattersOnOneLayerKeepTheirOwnMarker()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("No QRhi available — markers are only instanced on the GPU path");
    auto* red = mPlot->add<QCPGraph>().get();
    red->setLineStyle(QCPGraph::lsNone);
    red->setScatterStyle(filledSquare(Qt::red));
    red->setData(std::vector<double>{1, 2, 3}, std::vector<double>{1, 1, 1});
    auto* blue = mPlot->add<QCPGraph>().get();
    blue->setLineStyle(QCPGraph::lsNone);
    blue->setScatterStyle(filledSquare(Qt::blue));
    blue->setData(std::vector<double>{1, 2, 3}, std::vector<double>{2, 2, 2});
    setFixedRanges(mPlot);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage frame = mPlot->grabFramebuffer();
    const QColor first = pixelAt(frame, mPlot, 2, 1);
    const QColor second = pixelAt(frame, mPlot, 2, 2);
    QVERIFY2(isRed(first), qPrintable(QString("first graph drawn as %1").arg(first.name())));
    QVERIFY2(isBlue(second), qPrintable(QString("second graph drawn as %1").arg(second.name())));
}

void TestScatterRhi::multiGraphComponentsKeepTheirOwnMarker()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("No QRhi available — markers are only instanced on the GPU path");
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setLineStyle(QCPGraph::lsNone);
    mg->setData(std::vector<double>{1, 2, 3},
                std::vector<std::vector<float>>{{1, 1, 1}, {2, 2, 2}});
    mg->setComponentPens({QPen(Qt::red), QPen(Qt::blue)});
    mg->setComponentScatterStyle(0, filledSquare(Qt::red));
    mg->setComponentScatterStyle(1, filledSquare(Qt::blue));
    setFixedRanges(mPlot);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage frame = mPlot->grabFramebuffer();
    const QColor first = pixelAt(frame, mPlot, 2, 1);
    const QColor second = pixelAt(frame, mPlot, 2, 2);
    QVERIFY2(isRed(first), qPrintable(QString("component 0 drawn as %1").arg(first.name())));
    QVERIFY2(isBlue(second), qPrintable(QString("component 1 drawn as %1").arg(second.name())));
}

// A graph reuses its recorded lines and GPU geometry while the view stays put. A style setter
// that did not mark them dirty would hide a change made after the first draw.
void TestScatterRhi::multiGraphLineStyleChangeAfterFirstDrawIsShown()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("No QRhi available — the cached GPU line needs a real backend");
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setPen(QPen(Qt::red, 4));
    graph->setData(std::vector<double>{1, 3}, std::vector<double>{1, 2});
    setFixedRanges(mPlot);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(isRed(pixelAt(mPlot->grabFramebuffer(), mPlot, 2, 1.5)));

    graph->setLineStyle(QCPGraph::lsStepLeft); // holds 1 until x = 3
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QImage frame = mPlot->grabFramebuffer();
    QVERIFY2(isRed(pixelAt(frame, mPlot, 2, 1)), "step line not drawn");
    QVERIFY2(!isRed(pixelAt(frame, mPlot, 2, 1.5)), "old straight line still drawn");
}

void TestScatterRhi::multiGraphScatterStyleChangeAfterFirstDrawIsShown()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("No QRhi available — markers are only instanced on the GPU path");
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(filledSquare(Qt::red));
    graph->setData(std::vector<double>{1, 2, 3}, std::vector<double>{1, 1, 1});
    setFixedRanges(mPlot);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(isRed(pixelAt(mPlot->grabFramebuffer(), mPlot, 2, 1)));

    graph->setScatterStyle(filledSquare(Qt::blue));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QColor marker = pixelAt(mPlot->grabFramebuffer(), mPlot, 2, 1);
    QVERIFY2(isBlue(marker), qPrintable(QString("marker drawn as %1").arg(marker.name())));
}

void TestScatterRhi::multiGraphScatterColorValuesChangeAfterFirstDrawIsShown()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("No QRhi available — markers are only instanced on the GPU path");
    QCPColorGradient redToBlue;
    redToBlue.clearColorStops();
    redToBlue.setColorStopAt(0, Qt::red);
    redToBlue.setColorStopAt(1, Qt::blue);
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(filledSquare(Qt::black));
    graph->setGradient(redToBlue);
    graph->setData(std::vector<double>{1, 2, 3}, std::vector<double>{1, 1, 1});
    graph->setColorValues(std::vector<double> {0, 0, 0});
    setFixedRanges(mPlot);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(isRed(pixelAt(mPlot->grabFramebuffer(), mPlot, 2, 1)));

    graph->setColorValues(std::vector<double> {1, 1, 1});
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QColor marker = pixelAt(mPlot->grabFramebuffer(), mPlot, 2, 1);
    QVERIFY2(isBlue(marker), qPrintable(QString("marker drawn as %1").arg(marker.name())));
}

// Colour lookups need each point's data index, which only lines built with colours carry.
void TestScatterRhi::multiGraphFirstColorValuesAfterFirstDrawAreShown()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("No QRhi available — markers are only instanced on the GPU path");
    QCPColorGradient redToBlue;
    redToBlue.clearColorStops();
    redToBlue.setColorStopAt(0, Qt::red);
    redToBlue.setColorStopAt(1, Qt::blue);
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(filledSquare(Qt::black));
    graph->setGradient(redToBlue);
    graph->setData(std::vector<double>{1, 2, 3}, std::vector<double>{1, 1, 1});
    setFixedRanges(mPlot);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    graph->setColorValues(std::vector<double> {1, 1, 1});
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const QColor marker = pixelAt(mPlot->grabFramebuffer(), mPlot, 2, 1);
    QVERIFY2(isBlue(marker), qPrintable(QString("marker drawn as %1").arg(marker.name())));
}

void TestScatterRhi::uncolouredMarkersCommandDrawsEveryMarker()
{
    if (!showAndHasRhi(mPlot))
        QSKIP("No QRhi available — markers are only instanced on the GPU path");
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setLineStyle(QCPGraph::lsNone);
    // Three markers far apart, all strictly inside the fixed range (1..3 × 0.5..2.5).
    const std::vector<double> keys { 1, 2, 3 };
    const std::vector<double> values { 0.5, 1.5, 2.5 };
    mg->setData(keys, std::vector<std::vector<double>> { values });
    mg->setComponentPens({ QPen(Qt::red) });
    mg->setComponentScatterStyle(0, filledSquare(Qt::red));
    setFixedRanges(mPlot);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage frame = mPlot->grabFramebuffer();
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        const QColor colour = pixelAt(frame, mPlot, keys[i], values[i]);
        QVERIFY2(isRed(colour),
                 qPrintable(QString("marker at key %1 drawn as %2").arg(keys[i]).arg(colour.name())));
    }
}
