#include "test-span-rhi.h"
#include <QtWidgets/qtestsupport_widgets.h>
#include "../../../src/qcp.h"

void TestSpanRhi::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mSpan = mPlot->add<QCPItemSpan>(Qt::Vertical);
    mSpan->lowerEdge->set(QCP::DataXRatioY { 2, 0 });
    mSpan->upperEdge->set(QCP::DataXRatioY { 4, 0 });
    // Shown so that resize() delivers a resizeEvent (hidden widgets defer it),
    // which is what propagates the new viewport into the axis rect layout.
    mPlot->show();
    mPlot->replot();
}

void TestSpanRhi::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mSpan = nullptr;
}

namespace {
//! A span that exposes its recording: the GPU path replays it.
class RecordingSpan : public QCPItemSpan
{
public:
    using QCPItemSpan::QCPItemSpan;

    int recordedCommands() const { return mCore.recordedCommandCount(); }
};

bool waitForRhi(QCustomPlot* plot)
{
    if (!QTest::qWaitForWindowExposed(plot))
        return false;
    QCoreApplication::processEvents();
    return plot->rhi() != nullptr;
}

// Fraction of rows, down the vertical line at key inside the axis rect, where the line is drawn.
// A line on a half pixel is antialiased over two grey columns: look at the darkest of three.
double darkFractionDown(const QImage& image, QCustomPlot* plot, double key)
{
    const double dpr = image.devicePixelRatio();
    const int x = qRound(plot->xAxis->coordToPixel(key) * dpr);
    const QRect r = plot->axisRect()->rect();
    int dark = 0, all = 0;
    for (int y = qRound((r.top() + 5) * dpr); y < qRound((r.bottom() - 5) * dpr); ++y, ++all)
    {
        int darkest = 255;
        for (int dx = -1; dx <= 1; ++dx)
            darkest = std::min(darkest, image.pixelColor(x + dx, y).lightness());
        dark += darkest < 160;
    }
    return double(dark) / all;
}
} // namespace

// Spans draw a band and two border lines. Exports also stroked the band's rectangle with the
// item pen (black by default): every exported span got a frame the screen never showed.
void TestSpanRhi::exportedSpanHasNoOutlineTheScreenLacks()
{
    if (!waitForRhi(mPlot))
        QSKIP("No QRhi available — spans are drawn on the GPU only with a real backend");
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(2, 8));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(mPlot->width(), mPlot->height()) }).toImage();
    const QRect r = mPlot->axisRect()->rect();
    const int x = qRound(mPlot->xAxis->coordToPixel(5));
    for (int y = r.top() - 1; y <= r.top() + 1; ++y)
    {
        const QColor c = exported.pixelColor(x, y);
        QVERIFY2(c.lightness() > 100, qPrintable(QString("exported span outline at row %1: %2")
                                                      .arg(y - r.top()).arg(c.name())));
    }
}

// The GPU drew span borders solid whatever the pen style; exports dashed them.
void TestSpanRhi::dashedSpanBorderIsDashedOnScreen()
{
    if (!waitForRhi(mPlot))
        QSKIP("No QRhi available — spans are drawn on the GPU only with a real backend");
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->xAxis->grid()->setVisible(false);
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical); // clear of the fixture's span (2..4)
    span->setRange(QCPRange(5, 8));
    span->setBrush(Qt::NoBrush);
    span->setBorderPen(QPen(Qt::black, 2, Qt::DashLine));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage screen = mPlot->grabFramebuffer();
    QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(mPlot->width(), mPlot->height()), .scale = screen.devicePixelRatio() }).toImage();
    exported.setDevicePixelRatio(screen.devicePixelRatio()); // the export is scaled, not tagged
    const double onScreen = darkFractionDown(screen, mPlot, 5);
    const double inExport = darkFractionDown(exported, mPlot, 5);
    QVERIFY2(onScreen < 0.95, qPrintable(QString("solid on screen: %1").arg(onScreen)));
    QVERIFY2(qAbs(onScreen - inExport) < 0.15,
             qPrintable(QString("screen %1, export %2").arg(onScreen).arg(inExport)));
}

// The GPU span fill is one flat colour (brush().color(): black for a gradient).
void TestSpanRhi::gradientSpanBrushLooksTheSameOnScreen()
{
    if (!waitForRhi(mPlot))
        QSKIP("No QRhi available — spans are drawn on the GPU only with a real backend");
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(5, 9));
    QLinearGradient gradient(0, 0, 0, 300);
    gradient.setColorAt(0, Qt::red);
    gradient.setColorAt(1, Qt::blue);
    span->setBrush(gradient);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage screen = mPlot->grabFramebuffer();
    const double dpr = screen.devicePixelRatio();
    const QImage exported = mPlot->toPixmap(QCPExportOptions { .size = QSize(mPlot->width(), mPlot->height()), .scale = dpr }).toImage();
    const int x = qRound(mPlot->xAxis->coordToPixel(7) * dpr);
    const int y = qRound(mPlot->yAxis->coordToPixel(5) * dpr);
    const QColor onScreen = screen.pixelColor(x, y), inExport = exported.pixelColor(x, y);
    QVERIFY2(qAbs(onScreen.red() - inExport.red()) < 40 && qAbs(onScreen.blue() - inExport.blue()) < 40,
             qPrintable(QString("screen %1, export %2").arg(onScreen.name(), inExport.name())));
}

// All GPU spans were composited right after the "main" layer, whatever layer they were on: a
// span put on "background" to sit under the data covered the graphs on screen (not in exports).
void TestSpanRhi::spanOnALowerLayerStaysUnderTheData()
{
    if (!waitForRhi(mPlot))
        QSKIP("No QRhi available — spans are drawn on the GPU only with a real backend");
    auto span = mPlot->add<QCPItemSpan>(Qt::Vertical);
    span->setRange(QCPRange(5, 9));
    span->setBrush(QColor(0, 0, 255));
    span->setLayer("background");
    QCPGraph* graph = mPlot->addGraph();
    graph->setData(QVector<double> { 0, 10 }, QVector<double> { 5, 5 });
    graph->setPen(QPen(Qt::red, 4));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    const QImage screen = mPlot->grabFramebuffer();
    const double dpr = screen.devicePixelRatio();
    const QColor onLine = screen.pixelColor(qRound(mPlot->xAxis->coordToPixel(7) * dpr),
                                            qRound(mPlot->yAxis->coordToPixel(5) * dpr));
    QVERIFY2(onLine.red() > 200 && onLine.blue() < 60,
             qPrintable("the line under a background span is " + onLine.name()));
}

// The span is recorded and the GPU path draws that recording: the band is on screen and the
// recording is what was replayed.
void TestSpanRhi::aRecordedSpanDrawsOnTheGpuPath()
{
    if (!waitForRhi(mPlot))
        QSKIP("No QRhi available — spans are drawn on the GPU only with a real backend");
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    auto span = mPlot->add<RecordingSpan>(Qt::Vertical);
    span->setRange(QCPRange(5, 9));
    span->setBrush(QColor(0, 0, 255));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);

    QVERIFY2(span->recordedCommands() > 0, "the span did not record");
    const QImage screen = mPlot->grabFramebuffer();
    const double dpr = screen.devicePixelRatio();
    const QColor inBand = screen.pixelColor(qRound(mPlot->xAxis->coordToPixel(7) * dpr),
                                            qRound(mPlot->yAxis->coordToPixel(5) * dpr));
    QVERIFY2(inBand.blue() > 200 && inBand.red() < 60,
             qPrintable("the recorded span is " + inBand.name()));
}
