#include "test-paintbuffer.h"
#include <painting/viewport-offset.h>
#include <painting/paintbuffer-rhi.h>
#include <vector>
#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed

void TestPaintBuffer::init()
{
    mPlot = new QCustomPlot(nullptr);
    mPlot->setGeometry(50, 50, 400, 300);
    mPlot->show();
    QVERIFY(QTest::qWaitForWindowExposed(mPlot));
}

void TestPaintBuffer::cleanup()
{
    delete mPlot;
}

void TestPaintBuffer::contentDirty_newBufferIsDirty()
{
    QCPPaintBufferPixmap buf(QSize(100, 100), 1.0, "test");
    QVERIFY(buf.contentDirty());
}

void TestPaintBuffer::contentDirty_resetAfterReplot()
{
    mPlot->replot();
    for (const auto& buf : mPlot->mPaintBuffers)
        QVERIFY2(!buf->contentDirty(), qPrintable(buf->layerName()));
}

void TestPaintBuffer::contentDirty_setOnResize()
{
    QCPPaintBufferPixmap buf(QSize(100, 100), 1.0, "test");
    buf.setContentDirty(false);
    QVERIFY(!buf.contentDirty());

    buf.setSize(QSize(200, 200));
    QVERIFY(buf.contentDirty());
}

void TestPaintBuffer::contentDirty_setOnInvalidation()
{
    QCPPaintBufferPixmap buf(QSize(100, 100), 1.0, "test");
    buf.setContentDirty(false);
    QVERIFY(!buf.contentDirty());

    buf.setInvalidated(true);
    QVERIFY(buf.contentDirty());

    // setInvalidated(false) should NOT clear contentDirty
    buf.setInvalidated(false);
    QVERIFY(buf.contentDirty());
}

void TestPaintBuffer::contentDirty_markDirtyLayer()
{
    QVERIFY(mPlot->addLayer("vis_test", mPlot->layer("main"), QCustomPlot::limAbove));
    QCPLayer* overlay = mPlot->layer("vis_test");
    overlay->setMode(QCPLayer::lmBuffered);
    mPlot->replot();

    for (const auto& buf : mPlot->mPaintBuffers)
        QVERIFY(!buf->contentDirty());

    overlay->markDirty();

    auto overlayBuf = overlay->mPaintBuffer.toStrongRef();
    QVERIFY(overlayBuf);
    QVERIFY(overlayBuf->contentDirty());

    int dirtyCount = 0;
    for (const auto& buf : mPlot->mPaintBuffers)
    {
        if (buf->contentDirty())
            ++dirtyCount;
    }
    QCOMPARE(dirtyCount, 1);
}

namespace
{
QCPLayer* ownBufferedLayer(QCustomPlot* plot, const QString& name)
{
    QCP_CHECK(plot->addLayer(name, plot->layer("main"), QCustomPlot::limAbove),
              "the test cannot make its buffered layer");
    QCPLayer* layer = plot->layer(name);
    layer->setMode(QCPLayer::lmBuffered);
    return layer;
}
} // namespace

void TestPaintBuffer::axisDelete_dirtiesPlottableLayer()
{
    QCPLayer* layer = ownBufferedLayer(mPlot, "graph_layer");
    QCPGraph* graph = mPlot->addGraph();
    graph->setLayer(QCPHandle<QCPLayer>(layer));
    graph->setData(QVector<double>{0, 1, 2}, QVector<double>{0, 1, 0});
    mPlot->replot();
    auto buf = layer->mPaintBuffer.toStrongRef();
    QVERIFY(buf);
    QVERIFY(!buf->contentDirty());

    delete mPlot->yAxis.get();

    QVERIFY(buf->contentDirty());
}

void TestPaintBuffer::axisDelete_dirtiesItemLayer()
{
    QCPLayer* layer = ownBufferedLayer(mPlot, "item_layer");
    auto item = mPlot->add<QCPItemLine>();
    item->setLayer(QCPHandle<QCPLayer>(layer));
    mPlot->replot();
    auto buf = layer->mPaintBuffer.toStrongRef();
    QVERIFY(buf);
    QVERIFY(!buf->contentDirty());

    delete mPlot->xAxis.get();

    QVERIFY(buf->contentDirty());
}

void TestPaintBuffer::contentDirty_fallbackMarksAllDirty()
{
    mPlot->replot();
    for (const auto& buf : mPlot->mPaintBuffers)
        QVERIFY(!buf->contentDirty());

    // replot() without prior update() should still repaint everything
    mPlot->replot();
    for (const auto& buf : mPlot->mPaintBuffers)
        QVERIFY(!buf->contentDirty());
}

void TestPaintBuffer::contentDirty_incrementalReplotSkipsCleanBuffers()
{
    QCPLayer* data = mPlot->layer("main");
    // The plot's own top layer is already the buffered one: a fresh layer would be logical.
    QCPLayer* overlay = mPlot->layer("overlay");
    QVERIFY(overlay);
    QVERIFY(overlay->index() > data->index());

    QCPGraph* graph = mPlot->addGraph();
    graph->setData({1.0, 2.0, 3.0}, {1.0, 4.0, 2.0});
    auto line = mPlot->add<QCPItemLine>();
    line->setLayer(QCPHandle<QCPLayer>(overlay));
    line->start->set(QCP::Data { 1, 1 });
    line->end->set(QCP::Data { 3, 3 });

    mPlot->replot();

    // Mark only main dirty, replot incrementally
    data->markDirty();
    mPlot->replot();

    // All buffers should be clean after replot
    for (const auto& buf : mPlot->mPaintBuffers)
        QVERIFY(!buf->contentDirty());
}

void TestPaintBuffer::contentDirty_incrementalReplotPreservesContent()
{
    QCPLayer* data = mPlot->layer("main");
    // The plot's own top layer is already the buffered one: a fresh layer would be logical.
    QCPLayer* overlay = mPlot->layer("overlay");
    QVERIFY(overlay);
    QVERIFY(overlay->index() > data->index());

    QCPGraph* graph = mPlot->addGraph();
    graph->setData({1.0, 2.0, 3.0}, {1.0, 4.0, 2.0});
    auto line = mPlot->add<QCPItemLine>();
    line->setLayer(QCPHandle<QCPLayer>(overlay));
    line->start->setPixelPosition(QCP::Pixels { 50, 50 });
    line->end->setPixelPosition(QCP::Pixels { 150, 150 });

    mPlot->replot();

    // Capture overlay buffer content before incremental replot
    auto overlayBuf = overlay->mPaintBuffer.toStrongRef();
    QVERIFY(overlayBuf);
    QPixmap baseline(overlayBuf->size());
    baseline.fill(Qt::transparent);
    {
        QCPPainter painter(&baseline);
        overlayBuf->draw(&painter);
    }

    // Incremental replot: only main dirty
    data->markDirty();
    mPlot->replot();

    // Overlay buffer content should be identical (not cleared/repainted)
    QPixmap afterReplot(overlayBuf->size());
    afterReplot.fill(Qt::transparent);
    {
        QCPPainter painter(&afterReplot);
        overlayBuf->draw(&painter);
    }
    QCOMPARE(afterReplot.toImage(), baseline.toImage());
}

void TestPaintBuffer::replotAndExport_smokeTest()
{
    mPlot->addGraph()->setData({1.0, 2.0}, {3.0, 4.0});
    mPlot->replot();

    QPixmap result = mPlot->toPixmap(QCPExportOptions { .size = QSize(200, 150) });
    QVERIFY(!result.isNull());
    QCOMPARE(result.size(), QSize(200, 150));
}

void TestPaintBuffer::replotOnFirstShow_tabWidget()
{
    // Regression test: a QCustomPlot inside a QTabWidget that is not the
    // initially-visible tab must render content when its tab is first selected.
    // The bug was that initialize() (called by QRhiWidget on first expose)
    // did not trigger a replot, leaving paint buffers empty.
    //
    // In offscreen mode QRhi is unavailable so initialize() is never called,
    // but we can still verify the non-RHI path: paint buffers must contain
    // drawn content after the widget becomes visible and events are processed.

    QTabWidget tabs;
    tabs.resize(400, 300);

    auto* dummyTab = new QWidget;
    auto* plotTab = new QWidget;
    auto* lay = new QVBoxLayout(plotTab);
    lay->setContentsMargins(0, 0, 0, 0);
    auto* plot = new QCustomPlot(plotTab);
    lay->addWidget(plot);

    plot->addGraph()->setData({1.0, 2.0, 3.0}, {1.0, 4.0, 2.0});
    plot->rescaleAxes();

    tabs.addTab(dummyTab, "Dummy");
    tabs.addTab(plotTab, "Plot");
    tabs.setCurrentIndex(0); // plot tab is hidden initially

    tabs.show();
    QVERIFY(QTest::qWaitForWindowExposed(&tabs));

    // Switch to the plot tab
    tabs.setCurrentIndex(1);
    QCoreApplication::processEvents();

    // Paint buffers should have been drawn into (not blank)
    QVERIFY(!plot->mPaintBuffers.isEmpty());
    bool anyDirty = false;
    for (const auto& buf : plot->mPaintBuffers)
        if (buf->contentDirty())
            anyDirty = true;
    // After a replot, buffers should be clean (content was drawn)
    QVERIFY2(!anyDirty, "Paint buffers still dirty after tab switch — replot did not run");

    // Verify non-blank content via toPixmap (QPainter export path)
    QPixmap snap = plot->toPixmap(QCPExportOptions { .size = QSize(200, 150) });
    QVERIFY(!snap.isNull());
    QImage img = snap.toImage();
    // The image should not be uniformly one color (i.e. content was drawn)
    QSet<QRgb> colors;
    for (int y = 0; y < img.height(); y += 10)
        for (int x = 0; x < img.width(); x += 10)
            colors.insert(img.pixel(x, y));
    QVERIFY2(colors.size() > 1, "toPixmap produced a blank/uniform image");
}

void TestPaintBuffer::rhi_reallocatedTextureRequiresUpload()
{
    // Regression test (macOS pink empty plot): reallocateBuffer() deletes the
    // GPU texture and creates a fresh one whose memory is uninitialized (solid
    // magenta on Metal, transparent on GL). The buffer must force an upload of
    // the staging image before that texture is ever composited — even when the
    // layer is later skipped as "stale" because its plottables exist but
    // produce no content yet (ranged but empty plot).
    QCPPaintBufferRhi buf(QSize(100, 100), 1.0, "test", nullptr);
    QVERIFY(buf.needsUpload());
    buf.setUploaded(); // first frame uploaded fine
    QVERIFY(!buf.needsUpload());

    buf.setSize(QSize(200, 200)); // reallocates the GPU texture
    QVERIFY2(buf.needsUpload(),
             "reallocated texture must be uploaded before compositing");
}

void TestPaintBuffer::skipRepaint_multiGraphPanOnly()
{
    auto* graph2 = mPlot->add<QCPGraph>().get();
    std::vector<double> keys = {1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<double> vals = {1.0, 4.0, 2.0, 5.0, 3.0};
    graph2->setData(std::move(keys), std::move(vals));
    mPlot->xAxis->setRange(0, 6);
    mPlot->yAxis->setRange(0, 6);
    mPlot->replot();

    mPlot->xAxis->setRange(0.5, 6.5);
    QCPAxisRect* axisRect = mPlot->axisRect();
    axisRect->markAffectedLayersDirty();

    QCPLayer* mainLayer = mPlot->layer("main");
    QVERIFY(mainLayer);

    auto mainBuf = mainLayer->mPaintBuffer.toStrongRef();
    QVERIFY(mainBuf);
    QVERIFY(mainBuf->contentDirty());

    QVERIFY(mainLayer->canSkipRepaintForTranslation());
}

void TestPaintBuffer::skipRepaint_disabledWithItems()
{
    auto* graph2 = mPlot->add<QCPGraph>().get();
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<double> vals = {1.0, 4.0, 2.0};
    graph2->setData(std::move(keys), std::move(vals));

    auto line = mPlot->add<QCPItemLine>();
    line->setLayer(QStringLiteral("main"));; // same layer as the graph
    line->start->set(QCP::Data { 1, 1 });
    line->end->set(QCP::Data { 3, 3 });

    mPlot->xAxis->setRange(0, 6);
    mPlot->yAxis->setRange(0, 6);
    mPlot->replot();

    mPlot->xAxis->setRange(0.5, 6.5);
    mPlot->axisRect()->markAffectedLayersDirty();

    QCPLayer* mainLayer = mPlot->layer("main");
    QVERIFY(!mainLayer->canSkipRepaintForTranslation());
}

void TestPaintBuffer::skipRepaint_disabledOnInvalidation()
{
    auto* graph2 = mPlot->add<QCPGraph>().get();
    std::vector<double> keys = {1.0, 2.0, 3.0};
    std::vector<double> vals = {1.0, 4.0, 2.0};
    graph2->setData(std::move(keys), std::move(vals));
    mPlot->xAxis->setRange(0, 6);
    mPlot->yAxis->setRange(0, 6);
    mPlot->replot();

    auto mainBuf = mPlot->layer("main")->mPaintBuffer.toStrongRef();
    QVERIFY(mainBuf);
    mainBuf->setInvalidated(true);

    mPlot->xAxis->setRange(0.5, 6.5);
    mPlot->axisRect()->markAffectedLayersDirty();

    QCPLayer* mainLayer = mPlot->layer("main");
    QVERIFY(!mainLayer->canSkipRepaintForTranslation());
}

void TestPaintBuffer::setVisible_dirtiesLayerBuffer()
{
    // Regression test (NeoQCP commit 92fbbd4): visibility transitions on a
    // buffered layer must mark the layer dirty so the next replot redraws it.
    // Without this, items toggled invisible→visible after their initial replot
    // never reach drawToPaintBuffer() — breaking GPU-registered items (vspans)
    // whose registration is lazy in draw().
    QVERIFY(mPlot->addLayer("vis_test", mPlot->layer("main"), QCustomPlot::limAbove));
    QCPLayer* overlay = mPlot->layer("vis_test");
    overlay->setMode(QCPLayer::lmBuffered);

    auto line = mPlot->add<QCPItemLine>();
    line->setLayer(QCPHandle<QCPLayer>(overlay));
    line->start->set(QCP::Data { 1, 1 });
    line->end->set(QCP::Data { 3, 3 });
    line->setVisible(false);

    mPlot->replot();
    auto buf = overlay->mPaintBuffer.toStrongRef();
    QVERIFY(buf);
    QVERIFY(!buf->contentDirty());

    line->setVisible(true);
    QVERIFY2(buf->contentDirty(),
             "setVisible(false→true) must dirty the layer buffer");

    mPlot->replot();
    QVERIFY(!buf->contentDirty());

    line->setVisible(false);
    QVERIFY2(buf->contentDirty(),
             "setVisible(true→false) must dirty the layer buffer");
}

void TestPaintBuffer::setVisible_noOpWhenUnchanged()
{
    // Calling setVisible() with the current value must not dirty the buffer —
    // preserves the perf gains of selective dirty-marking on hot paths.
    QVERIFY(mPlot->addLayer("vis_test", mPlot->layer("main"), QCustomPlot::limAbove));
    QCPLayer* overlay = mPlot->layer("vis_test");
    overlay->setMode(QCPLayer::lmBuffered);

    auto line = mPlot->add<QCPItemLine>();
    line->setLayer(QCPHandle<QCPLayer>(overlay));
    line->start->set(QCP::Data { 1, 1 });
    line->end->set(QCP::Data { 3, 3 });

    mPlot->replot();
    auto buf = overlay->mPaintBuffer.toStrongRef();
    QVERIFY(buf);
    QVERIFY(!buf->contentDirty());

    line->setVisible(true); // already true
    QVERIFY(!buf->contentDirty());
}

void TestPaintBuffer::skipRepaint_bufferNotReuploadedOnPan()
{
    auto* graph2 = mPlot->add<QCPGraph>().get();
    std::vector<double> keys = {1.0, 2.0, 3.0, 4.0, 5.0};
    std::vector<double> vals = {1.0, 4.0, 2.0, 5.0, 3.0};
    graph2->setData(std::move(keys), std::move(vals));
    mPlot->xAxis->setRange(0, 6);
    mPlot->yAxis->setRange(0, 6);

    // Full replot to establish baseline
    mPlot->replot();

    QCPLayer* mainLayer = mPlot->layer("main");
    auto mainBuf = mainLayer->mPaintBuffer.toStrongRef();
    QVERIFY(mainBuf);
    QVERIFY(!mainBuf->contentDirty());

    // Simulate pan
    mPlot->xAxis->setRange(0.5, 6.5);
    mPlot->axisRect()->markAffectedLayersDirty();
    QVERIFY(mainBuf->contentDirty());

    // Replot — skip should kick in
    mPlot->replot();

    // contentDirty should be cleared
    QVERIFY(!mainBuf->contentDirty());

    // The skip worked: stallPixelOffset still returns non-null
    // because draw() was NOT called (mRenderedRange not updated)
    QVERIFY(!mainLayer->pixelOffset().isNull());
}

void TestPaintBuffer::colormap_panDirtiesLayerBuffer()
{
    // A ViewportDependent colormap resamples asynchronously on pan. It must
    // still dirty its layer on every viewport change so the existing image
    // redraws repositioned to the current axes — otherwise the spectrogram
    // freezes in place while the axes scroll until the resample lands.
    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 100);
    std::vector<double> x{0, 5, 10}, y{0, 50, 100};
    std::vector<double> z(x.size() * y.size(), 1.0);
    cm->setData(std::move(x), std::move(y), std::move(z));

    mPlot->replot();

    auto buf = cm->layer()->mPaintBuffer.toStrongRef();
    QVERIFY(buf);
    buf->setContentDirty(false);  // clean slate (ignore any queued async redraw)

    mPlot->xAxis->setRange(2, 12);  // pure pan
    QVERIFY2(buf->contentDirty(),
             "colormap pan did not dirty its layer — spectrogram frozen during drag");
}

void TestPaintBuffer::colormap_panDirtiesLayerBufferLogY()
{
    // Same, with a logarithmic value axis (energy spectrogram): a pure pan in
    // log space must still dirty the layer (regression for the reported stuck
    // log-Y spectrogram).
    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(1, 1000);
    std::vector<double> x{0, 5, 10}, y{1, 10, 100, 1000};
    std::vector<double> z(x.size() * y.size(), 1.0);
    cm->setData(std::move(x), std::move(y), std::move(z));

    mPlot->replot();

    auto buf = cm->layer()->mPaintBuffer.toStrongRef();
    QVERIFY(buf);
    buf->setContentDirty(false);

    mPlot->yAxis->setRange(2, 2000);  // pure pan in log space (×2)
    QVERIFY2(buf->contentDirty(),
             "colormap log-Y pan did not dirty its layer — spectrogram frozen during drag");
}

void TestPaintBuffer::colormap_stallOffsetOnPan()
{
    // Skip-on-translate: after a pan the colormap reports a pixel offset so the
    // compositor shifts the existing texture instead of repainting+re-uploading.
    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 100);
    std::vector<double> x{0, 5, 10}, y{0, 50, 100};
    std::vector<double> z(x.size() * y.size(), 1.0);
    cm->setData(std::move(x), std::move(y), std::move(z));
    // A screen paint establishes the baseline a pan translates from (an export records for
    // another image and never becomes the layer's painted frame).
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
    mPlot->replot();
    QVERIFY(cm->hasRenderedRange());
    QCOMPARE(cm->stallPixelOffset(), QPointF(0, 0));  // no pan yet

    const QCPRange oldKey(0, 10), oldVal(0, 100);
    mPlot->xAxis->setRange(2, 12);  // pure pan
    const QPointF expected =
        qcp::computeViewportOffset(mPlot->xAxis, mPlot->yAxis, oldKey, oldVal);
    QVERIFY(!expected.isNull());
    QCOMPARE(cm->stallPixelOffset(), expected);
    QCOMPARE(cm->layer()->pixelOffset(), expected);  // its layer, "maps", aggregates it
}

void TestPaintBuffer::colormap_stallOffsetOnLogYPan()
{
    // A pure pan on a log Y axis must still translate (regression for the stuck
    // log-Y energy spectrogram): the zoom check is scale-aware.
    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(1, 1000);
    std::vector<double> x{0, 5, 10}, y{1, 10, 100, 1000};
    std::vector<double> z(x.size() * y.size(), 1.0);
    cm->setData(std::move(x), std::move(y), std::move(z));
    mPlot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(!cm->pipeline().isBusy(), 2000);
    mPlot->replot();
    QVERIFY(cm->hasRenderedRange());

    mPlot->yAxis->setRange(2, 2000);  // pure pan in log space (x2)
    QVERIFY2(!cm->stallPixelOffset().isNull(),
             "log-Y pan misread as zoom — colormap would repaint+reupload every frame");
}

void TestPaintBuffer::colormap_stallOffsetNullOnZoom()
{
    // A genuine zoom must NOT translate (texture would be wrongly scaled); fall
    // back to a real repaint.
    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 100);
    std::vector<double> x{0, 5, 10}, y{0, 50, 100};
    std::vector<double> z(x.size() * y.size(), 1.0);
    cm->setData(std::move(x), std::move(y), std::move(z));
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY(cm->hasRenderedRange());

    mPlot->xAxis->setRange(0, 20);  // zoom out 2x
    QVERIFY(cm->stallPixelOffset().isNull());
}

void TestPaintBuffer::colormap_drawSkipsNonOverlappingStaleResample()
{
    // If the resample pipeline hasn't caught up with a large pan (e.g. the
    // user panned an entire screen-width or more while a resample was still
    // in flight), mPipeline.result() can still hold an old result whose
    // key/value range no longer overlaps the current viewport at all.
    // Drawing that image would misposition it off-screen; the colormap
    // should instead keep showing its last relevant frame.
    auto* cm = mPlot->add<QCPColorMap>().get();
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 100);
    std::vector<double> x{0, 5, 10}, y{0, 50, 100};
    std::vector<double> z(x.size() * y.size(), 1.0);
    cm->setData(std::move(x), std::move(y), std::move(z));

    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());  // synchronous draw establishes a rendered baseline for key~[0,10]
    QVERIFY(cm->hasRenderedRange());

    // Pan far beyond the data's own extent so the (still cached, stale)
    // resample result no longer overlaps the viewport at all. mPipeline
    // already holds a non-null result, so this second toPixmap() call draws
    // straight from that stale cache instead of re-resampling.
    mPlot->xAxis->setRange(1000, 1010);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());

    // A small further pan should be rejected as out-of-bounds by
    // stallPixelOffset() -- UNLESS the previous draw() wrongly moved the
    // rendered baseline to match its own (mismatched) axis range, in which
    // case this tiny pan looks like a small, in-bounds, acceptable offset.
    mPlot->xAxis->setRange(1001, 1011);
    QVERIFY2(cm->stallPixelOffset().isNull(),
             "draw() updated its baseline against a non-overlapping stale resample");
}

namespace {
QImage bufferImage(const QSharedPointer<QCPAbstractPaintBuffer>& buf)
{
    QPixmap pm(buf->size());
    pm.fill(Qt::transparent);
    QCPPainter painter(&pm);
    buf->draw(&painter);
    painter.end();
    return pm.toImage();
}
}

void TestPaintBuffer::bufferedLayerAddedLate_leavesNoStaleAxisLabels()
{
    QVERIFY(mPlot->addLayer("spans", mPlot->layer("main"), QCustomPlot::limAbove));
    mPlot->layer("spans")->setMode(QCPLayer::lmBuffered);
    QVERIFY(mPlot->addLayer("cmap", mPlot->layer("main"), QCustomPlot::limBelow));
    mPlot->layer("cmap")->setMode(QCPLayer::lmBuffered);
    auto* curve = mPlot->add<QCPCurve>().get();
    curve->setName("MMS1 GSE");
    curve->setData(QVector<double>{0, 1, 2, 3}, QVector<double>{0, 5, 2, 4});
    mPlot->legend->setVisible(true);
    mPlot->xAxis->setRange(0, 5);
    mPlot->yAxis->setRange(0, 5);
    mPlot->requestReplot();
    QTest::qWait(50);

    // A buffered layer inserted after content was rendered shifts every later
    // layer to a different buffer index, orphaning the buffer that held the labels.
    QVERIFY(mPlot->addLayer("markers", mPlot->layer("main"), QCustomPlot::limAbove));
    mPlot->layer("markers")->setMode(QCPLayer::lmBuffered);

    mPlot->xAxis->setRange(-40, 60);
    mPlot->yAxis->setRange(-40, 60);
    mPlot->requestReplot();
    QTest::qWait(50);

    QList<QImage> incremental;
    for (const auto& buf : std::as_const(mPlot->mPaintBuffers))
        incremental << bufferImage(buf);

    for (const auto& buf : std::as_const(mPlot->mPaintBuffers))
        buf->setInvalidated();
    mPlot->replot();

    for (int i = 0; i < mPlot->mPaintBuffers.size(); ++i)
        QVERIFY2(incremental[i] == bufferImage(mPlot->mPaintBuffers[i]),
                 qPrintable(QString("buffer %1 differs from a full repaint").arg(i)));
}

// WebGL has no BGRA8 textures: an image uploaded to an RGBA8 texture must hold R,G,B,A bytes,
// or red and blue come out swapped (the legend and colormaps of a WebAssembly build).
void TestPaintBuffer::rhi_imageBytesMatchTextureChannelOrder()
{
    QImage painted(1, 1, QImage::Format_ARGB32_Premultiplied);
    painted.fill(QColor(200, 100, 50));
    const auto bytes = [&](QRhiTexture::Format format) {
        const QImage converted = painted.convertedTo(qcp::rhi::imageFormatFor(format));
        const uchar* p = converted.constBits();
        return QList<int> { p[0], p[1], p[2], p[3] };
    };
    QCOMPARE(bytes(QRhiTexture::RGBA8), (QList<int> { 200, 100, 50, 255 }));
    QCOMPARE(bytes(QRhiTexture::BGRA8), (QList<int> { 50, 100, 200, 255 }));
}

// Under pmNonCosmetic a horizontal or vertical line is filled as the rectangle its pen covers,
// not stroked: the pixels must be the stroker's, at every device pixel ratio. Each pen gets its own
// picture, so a later, wider pen cannot hide what an earlier one drew (a zero-length line with a
// flat cap is nothing to the stroker).
void TestPaintBuffer::alignedLinesFillTheSamePixelsAsTheStroker()
{
  const QList<QPen> pens { QPen(Qt::black, 0, Qt::SolidLine, Qt::SquareCap),
                           QPen(Qt::red, 2, Qt::SolidLine, Qt::FlatCap),
                           QPen(Qt::blue, 1, Qt::SolidLine, Qt::SquareCap),
                           QPen(Qt::darkGreen, 3, Qt::SolidLine, Qt::SquareCap),
                           QPen(Qt::magenta, 4, Qt::SolidLine, Qt::FlatCap) };
  const QList<QLine> lines { QLine(10, 10, 80, 10), QLine(80, 20, 15, 20), QLine(30, 5, 30, 90),
                             QLine(50, 90, 50, 40), QLine(60, 60, 60, 60) };
  for (const double dpr : { 1.0, 1.5, 2.0, 3.0 })
  {
    for (const QPen& pen : pens)
    {
      QImage fast(qRound(100 * dpr), qRound(100 * dpr), QImage::Format_ARGB32_Premultiplied);
      fast.setDevicePixelRatio(dpr);
      fast.fill(Qt::white);
      QImage stroked = fast;
      {
        QCPPainter painter(&fast);
        painter.setMode(QCPPainter::pmNonCosmetic);
        painter.setPen(pen);
        for (const QLine& line : lines)
          painter.drawLine(QLineF(line));
      }
      {
        QPainter painter(&stroked);
        QPen strokedPen = pen;
        if (strokedPen.isCosmetic()) // what pmNonCosmetic makes of it
        {
          strokedPen.setWidth(qMax(1, strokedPen.width()));
          strokedPen.setCosmetic(false);
        }
        painter.setPen(strokedPen);
        for (const QLine& line : lines)
          painter.drawLine(line);
      }
      QVERIFY2(fast == stroked, qPrintable(QStringLiteral("ratio %1, %2 px pen, cap %3")
                                               .arg(dpr)
                                               .arg(pen.widthF())
                                               .arg(int(pen.capStyle()))));
    }
  }
}

// N3: a slice covers the whole output. Its clip goes from device pixels to logical units and back,
// which drops the last device column and row at a fractional ratio unless it rounds outward.
void TestPaintBuffer::outputClip_coversTheOutputAtFractionalRatios()
{
  for (const double dpr : { 1.0, 1.25, 1.5, 2.0 })
  {
    for (const QSize pixels : { QSize(400, 300), QSize(602, 451), QSize(601, 401) })
    {
      const QRect scissor = qcp::rhi::deviceScissor(qcp::rhi::outputClip(pixels, dpr), dpr);
      QVERIFY2(scissor.width() >= pixels.width() && scissor.height() >= pixels.height(),
               qPrintable(QStringLiteral("dpr %1, %2x%3 output: scissor %4x%5")
                              .arg(dpr)
                              .arg(pixels.width())
                              .arg(pixels.height())
                              .arg(scissor.width())
                              .arg(scissor.height())));
    }
  }
}

void TestPaintBuffer::anEmptyMapsLayerCostsNoBuffer()
{
    // "maps" is buffered so a pan shifts a colour map's texture, but a plot without a map must not
    // pay a viewport-sized buffer for it: the empty layer shares the buffer below.
    mPlot->replot();
    const int without = int(mPlot->mPaintBuffers.size());
    const QCPHandle<QCPLayer> maps = mPlot->layer(QStringLiteral("maps"));
    QVERIFY(maps);
    QCOMPARE(maps->mPaintBuffer.toStrongRef(), mPlot->layer(QStringLiteral("grid"))->mPaintBuffer.toStrongRef());

    auto* cm = mPlot->add<QCPColorMap>().get();
    QCOMPARE(cm->layer(), maps);
    mPlot->replot();
    QCOMPARE(int(mPlot->mPaintBuffers.size()), without + 1);
    QVERIFY(maps->mPaintBuffer.toStrongRef() != mPlot->layer(QStringLiteral("grid"))->mPaintBuffer.toStrongRef());

    mPlot->removePlottable(QCPHandle<QCPPlottable>(cm));
    mPlot->replot();
    QCOMPARE(int(mPlot->mPaintBuffers.size()), without);
}

void TestPaintBuffer::aReassignedBufferKeepsNoStalePixels()
{
    // A colour map joining the empty "maps" layer gives it a buffer: the one "main" drew into
    // until then, by position. The map is still binning, which normally keeps a buffer's old
    // pixels to avoid a blink; here they are main's, which drew again into its new buffer, and
    // would show twice.
    auto* graph = mPlot->add<QCPGraph>().get();
    graph->setData(std::vector<double> { 0, 10 }, std::vector<double> { 0, 100 });
    graph->setPen(QPen(Qt::red, 20));
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 100);
    mPlot->replot();
    const QSharedPointer<QCPAbstractPaintBuffer> mainBefore
        = mPlot->layer(QStringLiteral("main"))->mPaintBuffer.toStrongRef();

    auto* cm = mPlot->add<QCPColorMap>().get();
    std::vector<double> x { 0, 5, 10 }, y { 0, 50, 100 };
    cm->setData(std::move(x), std::move(y), std::vector<double>(9, 1.0));
    QVERIFY(!static_cast<QCPPlottable*>(cm)->canProduceContent());   // still binning: keeps old pixels
    mPlot->replot();
    const QSharedPointer<QCPAbstractPaintBuffer> maps
        = mPlot->layer(QStringLiteral("maps"))->mPaintBuffer.toStrongRef();
    QCOMPARE(maps, mainBefore);   // the case: maps took main's old buffer

    QImage image(mPlot->viewport().size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QCPPainter painter(&image);
        maps->draw(&painter);
    }
    int red = 0;
    for (int py = 0; py < image.height(); ++py)
        for (int px = 0; px < image.width(); ++px)
        {
            const QColor c = image.pixelColor(px, py);
            red += c.alpha() > 0 && c.red() > 200 && c.green() < 80;
        }
    QCOMPARE(red, 0);
}

void TestPaintBuffer::aGrownPlotShowsItsItemsWholeOnTheFirstFrame()
{
    // The replot of a resize runs before QRhiWidget resizes its texture: a scissor flipped against
    // the render target's height then would use the old one, and cut the GPU content (here an
    // item's painter slice) above the old height until the next replot.
    if (!mPlot->rhi())
        QSKIP("No QRhi available - the frame comes from the GPU");
    mPlot->xAxis->setRange(0, 100);
    mPlot->yAxis->setRange(0, 100);
    auto* span = mPlot->add<QCPItemSpan>(Qt::Vertical).get();
    span->setRange(QCPRange(15, 35));
    span->setBrush(QBrush(QColor(0, 100, 255)));
    span->setBorderPen(Qt::NoPen);
    mPlot->replot();
    QTest::qWait(100);

    mPlot->resize(800, 600);
    QTest::qWait(300);
    const QImage frame = mPlot->grabFramebuffer();
    const double scale = frame.width() / double(mPlot->width());
    const QRect rect = mPlot->axisRect()->rect();
    const int x = int(mPlot->xAxis->coordToPixel(25) * scale);
    const QColor top = frame.pixelColor(x, int((rect.top() + 10) * scale));
    const QColor bottom = frame.pixelColor(x, int((rect.bottom() - 10) * scale));
    QCOMPARE(bottom.name(), QStringLiteral("#0064ff"));
    QCOMPARE(top.name(), QStringLiteral("#0064ff"));
}

namespace
{
//! Painter content, which lives in the layer's buffer, that shifts with a pan of its own accord.
class ShiftedPaint : public QCPPlottable
{
public:
    QPointF shift;

    QPointF stallPixelOffset() const override { return shift; }
    void draw(QCPDrawContext& context) const override
    {
        context.painter([rect = clipRect()](QCPPainter& painter, const QCPTransform&)
                        { painter.fillRect(rect, QColor(0, 100, 255)); });
    }
    double selectTest(const QPointF&, bool, QVariant* = nullptr) const override { return -1; }
    QCPRange getKeyRange(bool& found, QCP::SignDomain = QCP::sdBoth) const override
    { found = false; return {}; }
    QCPRange getValueRange(bool& found, QCP::SignDomain = QCP::sdBoth,
                           const QCPRange& = QCPRange()) const override
    { found = false; return {}; }
};
} // namespace

void TestPaintBuffer::aPannedLayerIsClippedToItsAxisRect()
{
    // The compositor shifts the layer's buffer and clips it to the axis rect. The margins differ on
    // purpose: a clip mirrored top to bottom cuts the top. It was, but for OpenGL: run this with
    // NEOQCP_RHI_BACKEND=vulkan (or metal, d3d11) to see it.
    if (!mPlot->rhi())
        QSKIP("No QRhi available - the frame comes from the GPU");
    mPlot->axisRect()->setMinimumMargins(QMargins());
    mPlot->axisRect()->setAutoMargins(QCP::msNone);
    mPlot->axisRect()->setMargins(QMargins(40, 10, 10, 120));
    auto* paint = mPlot->add<ShiftedPaint>().get();
    mPlot->replot();
    paint->shift = QPointF(3, 0);
    mPlot->replot();
    QVERIFY(paint->layer()->canSkipRepaintForTranslation());

    const QImage frame = mPlot->grabFramebuffer();
    const double scale = frame.width() / double(mPlot->width());
    const QRect rect = mPlot->axisRect()->rect();
    const auto colour = [&](int y)
    { return frame.pixelColor(int((rect.center().x() + 7) * scale), int(y * scale)).name(); };
    QCOMPARE(colour(rect.bottom() - 7), QStringLiteral("#0064ff"));
    QCOMPARE(colour(rect.top() + 7), QStringLiteral("#0064ff"));
}
