#include "test-repaint.h"
#include "internals.h"
#include <chrono>
#include "../wait-for-rhi.h"
#include "axis/labelrenderer.h"
#include "datasource/soa-datasource.h"
#include "items/item-bracket.h"
#include "items/item-curve.h"
#include "items/item-ellipse.h"
#include "items/item-line.h"
#include "items/item-pixmap.h"
#include "items/item-rect.h"
#include "items/item-richtext.h"
#include "items/item-span.h"
#include "items/item-text.h"
#include "items/item-tracer.h"
#include "coordinate-system.h"
#include "layoutelements/layoutelement-colorscale.h"
#include "layoutelements/layoutelement-legend.h"
#include "layoutelements/layoutelement-textelement.h"
#include "painting/command-replay-rhi.h"
#include "painting/line-extruder.h"
#include "painting/draw-commands.h"
#include "painting/draw-context.h"
#include "painting/plottable-rhi-layer.h"
#include "painting/raster-fallback.h"
#include "plottables/plottable-bars.h"
#include "plottables/plottable-colormap.h"
#include "plottables/plottable-curve.h"
#include "plottables/plottable-errorbar.h"
#include "plottables/plottable-financial.h"
#include "plottables/plottable-group.h"
#include "plottables/plottable-histogram2d.h"

#include "plottables/plottable-graph.h"
#include "plottables/plottable-statisticalbox.h"
#include "plottables/plottable-waterfall.h"
#include "polar/angularaxis.h"
#include "polar/polar-area.h"
#include "polar/polargrid.h"
#include "reference-image.h"
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QtWidgets/qtestsupport_widgets.h>
#include <algorithm>
#include <array>
#include <drawable.h>
#include <functional>
#include <memory>
#include "../misuse-recorder.h"
#include "misuse.h"

using qcp::detail::Internals;

namespace
{
std::unique_ptr<QCustomPlot> settledPlot()
{
    auto plot = std::make_unique<QCustomPlot>();
    plot->resize(400, 300);
    plot->addGraph()->setData(QVector<double> { 0, 10 }, QVector<double> { 0, 10 });
    plot->graph(0)->setPen(QPen(Qt::red, 4));
    plot->xAxis->setRange(0, 10);
    plot->yAxis->setRange(0, 10);
    plot->replot();
    for (int i = 0; i < 10 && plot->isReplotQueued(); ++i)
        QCoreApplication::processEvents();
    return plot;
}

class DrawHook : public QCPLayerable
{
public:
    using QCPLayerable::QCPLayerable;
    void leaveItsLayer() { leaveLayerSilently(); }
    std::function<void()> onDraw;
    std::function<void(QCPPainter*)> onPaint;

protected:
    void applyDefaultAntialiasingHint(QCPPainter*) const override { }

    void draw(QCPPainter* painter) override
    {
        if (onPaint)
            onPaint(painter);
        if (onDraw)
            onDraw();
    }
};

// A layerable whose visibility is set through QCPLayerable::change() and which counts the redraw
// the helper asks for.
class ChangeProbe : public QCPLayerable
{
public:
    using QCPLayerable::QCPLayerable;
    void setVisibleThroughHelper(bool on)
    {
        change(mVisible, on, &QCPLayerable::visibleChanged);
    }
    void setVisibleThroughRedraw(bool on)
    {
        changeWith(mVisible, on, &QCPLayerable::visibleChanged, &QCPLayerable::update);
    }
    int updates = 0;
    bool redrawSawVisible = false;

    void update() override
    {
        redrawSawVisible = mVisible;
        ++updates;
        QCPLayerable::update();
    }

protected:
    void applyDefaultAntialiasingHint(QCPPainter*) const override { }
    void draw(QCPPainter*) override { }
};

// Pending data that counts commits, like a pipeline result waiting for its swap window.
class PendingStub : public QCPPlottable
{
public:
    PendingStub() : QCPPlottable() { }

    int commits = 0;

    bool hasPendingData() const override { return commits == 0; }

    bool commitPendingData() override
    {
        ++commits;
        return true;
    }

    void draw(QCPDrawContext&) const override { } // only the commit is under test: records nothing
    double selectTest(const QPointF&, bool, QVariant* = nullptr) const override { return -1; }

    QCPRange getKeyRange(bool& found, QCP::SignDomain = QCP::sdBoth) const override
    {
        found = false;
        return { };
    }

    QCPRange getValueRange(bool& found, QCP::SignDomain = QCP::sdBoth,
                           const QCPRange& = QCPRange()) const override
    {
        found = false;
        return { };
    }
};

// A plottable that joins any system: it needs no capability and draws nothing, so only the layer
// it sits on is under test.
class SystemStub : public QCPPlottable
{
public:
    SystemStub() : QCPPlottable(QCP::Capabilities()) { }

    void draw(QCPDrawContext&) const override { } // only its layer is under test: records nothing
    double selectTest(const QPointF&, bool, QVariant* = nullptr) const override { return -1; }

    QCPRange getKeyRange(bool& found, QCP::SignDomain = QCP::sdBoth) const override
    {
        found = false;
        return { };
    }

    QCPRange getValueRange(bool& found, QCP::SignDomain = QCP::sdBoth,
                           const QCPRange& = QCPRange()) const override
    {
        found = false;
        return { };
    }
};

// Busy, like a pipeline that has not delivered yet: the plot keeps its layer's last frame.
class NoContentStub : public PendingStub
{
public:
    using PendingStub::PendingStub;

    bool canProduceContent() const override { return false; }
};

// Fills its axis rect with its pen colour. A non-null stall makes its layer translate on replot.
class FillStub : public PendingStub
{
public:
    using PendingStub::PendingStub;
    QPointF stall;

    bool hasPendingData() const override { return false; }

    QPointF stallPixelOffset() const override { return stall; }

    void draw(QCPDrawContext& context) const override
    {
        context.rect(QCP::AxisRatio { 0, 0 }, QCP::AxisRatio { 1, 1 }, QPen(Qt::NoPen),
                     QBrush(pen().color()));
    }
};

const QColor kBlue(0, 0, 255);

void waitUntilSettled(QCustomPlot& plot)
{
    QTRY_VERIFY(!plot.isReplotQueued());
    QCoreApplication::processEvents();
}

void waitUntilDrawn(QCustomPlot& plot, const QCPColorMap& map)
{
    waitUntilSettled(plot);
    QTRY_VERIFY(!map.pipeline().isBusy());
    waitUntilSettled(plot);
}

int pixelsOfColor(const QImage& image, const QColor& color)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor c = image.pixelColor(x, y);
            if (qAbs(c.red() - color.red()) < 40 && qAbs(c.green() - color.green()) < 40
                && qAbs(c.blue() - color.blue()) < 40)
                ++count;
        }
    return count;
}

// The mean x of the blue pixels: where a vertical blue line was drawn, or -1 if none was. Defined
// further down, declared here for the range-change test above it.
double blueColumn(const QImage& image);

// Returns the exported image, or a null image for a vector export.
QImage exportWith(QCustomPlot& plot, const QString& how, const QString& dir)
{
    if (how == QLatin1String("toPixmap"))
        return plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    if (how == QLatin1String("savePng"))
    {
        const QString file = dir + QStringLiteral("/plot.png");
        return plot.savePng(file, QCPExportOptions { .size = QSize(400, 300) }) ? QImage(file) : QImage();
    }
    if (how == QLatin1String("toPainter"))
    {
        QPixmap pixmap(400, 300);
        pixmap.fill(Qt::white);
        QCPPainter painter(&pixmap);
        plot.toPainter(&painter, 400, 300);
        painter.end();
        return pixmap.toImage();
    }
    if (how == QLatin1String("saveSvg"))
    {
        [[maybe_unused]] const bool saved = plot.saveSvg(dir + QStringLiteral("/plot.svg"), { .size = QSize(400, 300) });
        return { };
    }
    [[maybe_unused]] const bool saved = plot.savePdf(dir + QStringLiteral("/plot.pdf"), QCPExportOptions { .size = QSize(400, 300) });
    return { }; // the caller checks the file
}

int gMisuses = 0;

void countMisuse(const char*, const char*)
{
    ++gMisuses;
}
} // namespace

void TestRepaint::markDirtySchedulesOneRepaint()
{
    auto plot = settledPlot();
    QSignalSpy after(plot.get(), &QCustomPlot::afterReplot);
    for (int i = 0; i < 1000; ++i)
        plot->graph(0)->update();
    QVERIFY(plot->isReplotQueued());
    QCOMPARE(after.count(), 0);
    QTRY_COMPARE(after.count(), 1);
    QCoreApplication::processEvents();
    QCOMPARE(after.count(), 1);
    QVERIFY(!plot->isReplotQueued());
}

void TestRepaint::dirtyAfterDrawRepaintsNextTurn()
{
    auto plot = settledPlot();
    int count = 0;
    QList<bool> replottingAtEntry;
    connect(plot.get(), &QCustomPlot::afterReplot, plot.get(),
            [&]
            {
                replottingAtEntry << plot->isReplotting();
                if (++count == 1)
                {
                    plot->graph(0)->setPen(QPen(kBlue, 4));
                    plot->graph(0)->update();
                }
            });
    plot->replot();
    QCOMPARE(count, 1);
    QVERIFY(plot->isReplotQueued());
    QTRY_COMPARE(count, 2);
    for (int i = 0; i < 3; ++i)
        QCoreApplication::processEvents();
    QCOMPARE(count, 2);
    QCOMPARE(replottingAtEntry, (QList<bool> { false, false }));
    const QImage screen = screenOf(plot.get());
    QVERIFY(pixelsOfColor(screen, kBlue) > 50);
    QCOMPARE(pixelsOfColor(screen, Qt::red), 0);
}

void TestRepaint::markDuringDrawRepaintsNextTurn()
{
    auto plot = settledPlot();
    auto* hook = new DrawHook(plot.get(), QStringLiteral("overlay"));
    int draws = 0;
    hook->onDraw = [&]
    {
        if (++draws > 1)
            return;
        plot->graph(0)->setPen(QPen(kBlue, 4));
        plot->graph(0)->update(); // "main" is drawn before "overlay"
    };
    QSignalSpy after(plot.get(), &QCustomPlot::afterReplot);
    plot->replot();
    QCOMPARE(after.count(), 1);
    QVERIFY(plot->isReplotQueued());
    QTRY_COMPARE(after.count(), 2);
    for (int i = 0; i < 3; ++i)
        QCoreApplication::processEvents();
    QCOMPARE(after.count(), 2);
    const QImage screen = screenOf(plot.get());
    QVERIFY(pixelsOfColor(screen, kBlue) > 50);
    QCOMPARE(pixelsOfColor(screen, Qt::red), 0);
}

void TestRepaint::markAfterDrawSurvivesAnotherDirtyBuffer()
{
    auto plot = settledPlot();
    auto* hook = new DrawHook(plot.get(), QStringLiteral("overlay"));
    int draws = 0;
    hook->onDraw = [&]
    {
        if (++draws > 1)
            return;
        plot->graph(0)->setPen(QPen(kBlue, 4));
        plot->graph(0)->update();
    };
    int replots = 0;
    connect(plot.get(), &QCustomPlot::afterReplot, plot.get(),
            [&]
            {
                if (++replots == 1)
                    hook->update();
            });
    plot->replot();
    waitUntilSettled(*plot);
    const QImage screen = screenOf(plot.get());
    QVERIFY(pixelsOfColor(screen, kBlue) > 50);
    QCOMPARE(pixelsOfColor(screen, Qt::red), 0);
}

void TestRepaint::appearanceChangeIsNotHiddenByTranslation()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    auto* fill = plot.add<FillStub>().get();
    fill->setPen(QPen(Qt::red));
    plot.replot();
    fill->stall = QPointF(5, 0); // a pan in progress: the layer would shift its old frame
    fill->setPen(QPen(kBlue));
    fill->update();
    waitUntilSettled(plot);
    const QImage screen = screenOf(&plot);
    QVERIFY(pixelsOfColor(screen, kBlue) > 1000);
    QCOMPARE(pixelsOfColor(screen, Qt::red), 0);
}

void TestRepaint::requestDuringReplotRunsNextTurn()
{
    auto plot = settledPlot();
    auto* hook = new DrawHook(plot.get(), QStringLiteral("overlay"));
    int draws = 0;
    hook->onDraw = [&]
    {
        if (++draws == 1)
            plot->requestReplot();
    };
    QSignalSpy after(plot.get(), &QCustomPlot::afterReplot);
    plot->replot();
    QVERIFY(plot->isReplotQueued());
    QTRY_COMPARE(after.count(), 2);
    for (int i = 0; i < 3; ++i)
        QCoreApplication::processEvents();
    QCOMPARE(after.count(), 2);
}

namespace
{
template <typename Plot>
concept ReplotsWithAnArgument = requires(Plot& plot) { plot.replot(3); }
    || requires(Plot& plot) { plot.requestReplot(3); } || requires { typename Plot::RefreshPriority; };
}

void TestRepaint::anySignalConnectsToBothReplots()
{
    static_assert(!ReplotsWithAnArgument<QCustomPlot>);
    QVERIFY(QCustomPlot::staticMetaObject.indexOfSlot("replot()") >= 0);
    QVERIFY(QCustomPlot::staticMetaObject.indexOfSlot("requestReplot()") >= 0);

    auto plot = settledPlot();
    QSignalSpy after(plot.get(), &QCustomPlot::afterReplot);

    connect(plot->xAxis, &QCPAxis::rangeChanged, plot.get(), &QCustomPlot::replot);
    plot->xAxis->setRange(2, 3);
    QCOMPARE(after.count(), 1);
    waitUntilSettled(*plot);
    disconnect(plot->xAxis, nullptr, plot.get(), nullptr);

    after.clear();
    QObject source;
    connect(&source, &QObject::objectNameChanged, plot.get(), &QCustomPlot::requestReplot);
    source.setObjectName(QStringLiteral("one"));
    source.setObjectName(QStringLiteral("two"));
    QCOMPARE(after.count(), 0);
    QVERIFY(plot->isReplotQueued());
    QTRY_COMPARE(after.count(), 1);
    waitUntilSettled(*plot);
    QCOMPARE(after.count(), 1);
}

void TestRepaint::afterReplotSlotDirtyingEveryTimeDoesNotStarve()
{
    auto plot = settledPlot();
    int count = 0;
    connect(plot.get(), &QCustomPlot::afterReplot, plot.get(),
            [&]
            {
                ++count;
                plot->graph(0)->update();
            });
    bool timerFired = false;
    QTimer::singleShot(0, plot.get(), [&] { timerFired = true; });
    plot->replot();
    QCOMPARE(count, 1);
    for (int i = 0; i < 5; ++i)
    {
        const int before = count;
        QCoreApplication::processEvents();
        QVERIFY2(count - before <= 1, qPrintable(QString::number(count - before)));
    }
    QVERIFY(timerFired);
    QVERIFY(count > 1);
    QVERIFY(count <= 6);
}

void TestRepaint::hiddenPlotQueuesNoVisibleWork()
{
    auto plot = settledPlot();
    plot->setSkipReplotsWhenHidden(true);
    plot->show();
    QVERIFY(QTest::qWaitForWindowExposed(plot.get()));
    plot->hide();
    for (int i = 0; i < 10 && plot->isReplotQueued(); ++i)
        QCoreApplication::processEvents();
    QSignalSpy after(plot.get(), &QCustomPlot::afterReplot);
    plot->graph(0)->setPen(QPen(kBlue, 4));
    plot->graph(0)->update();
    QCoreApplication::processEvents();
    QCOMPARE(after.count(), 0);
    QVERIFY(!plot->isReplotQueued());
    plot->show();
    QTRY_VERIFY(after.count() > 0);
    waitUntilSettled(*plot);
    const QImage screen = screenOf(plot.get());
    QVERIFY(pixelsOfColor(screen, kBlue) > 50);
    QCOMPARE(pixelsOfColor(screen, Qt::red), 0);
}

void TestRepaint::markDirtyWithoutPlotIsNoOp()
{
    const auto previous = qcp::setMisuseHandler(countMisuse);
    gMisuses = 0;
    DrawHook orphan(nullptr);
    orphan.update();
    auto plot = settledPlot();
    auto* layerless = new DrawHook(plot.get());
    layerless->leaveItsLayer();
    waitUntilSettled(*plot); // joining and leaving a layer repaints it
    layerless->update();
    QVERIFY(!plot->isReplotQueued());
    QCOMPARE(gMisuses, 0);
    qcp::setMisuseHandler(previous);
}

void TestRepaint::aSetterHelperIgnoresAnEqualValue()
{
    auto plot = settledPlot();
    auto* probe = new ChangeProbe(plot.get(), QStringLiteral("overlay"));
    waitUntilSettled(*plot);
    waitUntilSettled(*plot);
    probe->updates = 0;
    QSignalSpy spy(probe, &QCPLayerable::visibleChanged);

    probe->setVisibleThroughHelper(probe->visible());

    QCOMPARE(spy.count(), 0);
    QCOMPARE(probe->updates, 0);
    QVERIFY(!plot->isReplotQueued());
}

void TestRepaint::aSetterHelperRedrawsAndSignalsOnceForANewValue()
{
    auto plot = settledPlot();
    auto* probe = new ChangeProbe(plot.get(), QStringLiteral("overlay"));
    waitUntilSettled(*plot);
    waitUntilSettled(*plot);
    probe->updates = 0;
    QSignalSpy spy(probe, &QCPLayerable::visibleChanged);
    bool seenInSlot = true;
    bool seenArgument = true;
    QObject::connect(probe, &QCPLayerable::visibleChanged, probe,
                     [&](bool on)
                     {
                         seenInSlot = probe->visible();
                         seenArgument = on;
                     });
    const bool next = !probe->visible();

    probe->setVisibleThroughHelper(next);

    QCOMPARE(probe->updates, 1);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(seenArgument, next);
    QCOMPARE(seenInSlot, next);
    QCOMPARE(probe->visible(), next);
    QVERIFY(plot->isReplotQueued());
}

void TestRepaint::aSetterHelperSurvivesASlotDeletingTheObject()
{
    auto plot = settledPlot();
    auto* probe = new ChangeProbe(plot.get(), QStringLiteral("overlay"));
    waitUntilSettled(*plot);
    QPointer<ChangeProbe> alive(probe);
    QObject::connect(probe, &QCPLayerable::visibleChanged, probe, [&] { delete probe; });

    probe->setVisibleThroughHelper(!probe->visible());

    QVERIFY(alive.isNull());
    waitUntilSettled(*plot);
}

void TestRepaint::aSetterHelperRedrawSeesTheNewValue()
{
    auto plot = settledPlot();
    auto* probe = new ChangeProbe(plot.get(), QStringLiteral("overlay"));
    waitUntilSettled(*plot);
    waitUntilSettled(*plot);
    probe->updates = 0;
    const bool next = !probe->visible();
    probe->redrawSawVisible = !next;

    probe->setVisibleThroughRedraw(next);

    QCOMPARE(probe->redrawSawVisible, next);
    QCOMPARE(probe->updates, 1);
    QVERIFY(plot->isReplotQueued());
}

void TestRepaint::layerKeptWhileBusyIsNotRequeued()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QVERIFY(plot.add<NoContentStub>().get());
    plot.replot();
    for (int i = 0; i < 3; ++i)
    {
        plot.replot();
        QVERIFY(!plot.isReplotQueued());
    }
}

void TestRepaint::syncReplotStillWorks()
{
    auto plot = settledPlot();
    QSignalSpy after(plot.get(), &QCustomPlot::afterReplot);
    plot->replot();
    QCOMPARE(after.count(), 1);
}

void TestRepaint::syncReplotCancelsTheQueuedOne()
{
    auto plot = settledPlot();
    QSignalSpy after(plot.get(), &QCustomPlot::afterReplot);
    plot->graph(0)->update();
    plot->replot();
    QCOMPARE(after.count(), 1);
    QVERIFY(!plot->isReplotQueued());
    for (int i = 0; i < 3; ++i)
        QCoreApplication::processEvents();
    QCOMPARE(after.count(), 1);
}

void TestRepaint::exportSettlesFirst_data()
{
    QTest::addColumn<QString>("how");
    QTest::newRow("toPixmap") << QStringLiteral("toPixmap");
    QTest::newRow("savePng") << QStringLiteral("savePng");
    QTest::newRow("savePdf") << QStringLiteral("savePdf");
    QTest::newRow("saveSvg") << QStringLiteral("saveSvg");
    QTest::newRow("toPainter") << QStringLiteral("toPainter");
}

void TestRepaint::exportSettlesFirst()
{
    QFETCH(QString, how);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    auto plot = settledPlot();
    auto* pending = plot->add<PendingStub>().get();
    plot->setDataSwapDebounce(std::chrono::milliseconds { 10000 });
    plot->requestDataSwap();
    const QColor newColor(0, 0, 255);
    plot->graph(0)->setPen(QPen(newColor, 4));
    plot->graph(0)->update();

    const QImage image = exportWith(*plot, how, dir.path());

    QCOMPARE(pending->commits, 1);
    QVERIFY(plot->isReplotQueued()); // the screen catches up next turn
    if (how == QLatin1String("savePdf"))
        QVERIFY(QFileInfo(dir.path() + QStringLiteral("/plot.pdf")).size() > 0);
    else if (how == QLatin1String("saveSvg"))
    {
        QFile svg(dir.path() + QStringLiteral("/plot.svg"));
        QVERIFY(svg.open(QIODevice::ReadOnly));
        const QByteArray text = svg.readAll();
        QVERIFY(text.contains("#0000ff"));
        QVERIFY(!text.contains("#ff0000"));
    }
    else
    {
        QVERIFY(!image.isNull());
        QVERIFY(pixelsOfColor(image, newColor) > 50);
        QCOMPARE(pixelsOfColor(image, Qt::red), 0);
    }
}

void TestRepaint::anSvgKeepsItsTextAndItsClip()
{
    QTemporaryDir dir;
    auto plot = settledPlot();
    plot->xAxis->setLabel(QStringLiteral("time"));
    const QString path = dir.filePath(QStringLiteral("plot.svg"));
    QVERIFY(plot->saveSvg(path, { .size = QSize(500, 250), .pdfTitle = QStringLiteral("a title") }));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QXmlStreamReader svg(&file);
    QString viewBox, title;
    QStringList words;
    int clips = 0;
    while (!svg.atEnd())
    {
        if (svg.readNext() != QXmlStreamReader::StartElement)
            continue;
        const QString name = svg.name().toString();
        clips += name == QLatin1String("clipPath");
        if (name == QLatin1String("svg"))
            viewBox = svg.attributes().value(QLatin1String("viewBox")).toString();
        else if (name == QLatin1String("title"))
            title = svg.readElementText();
        else if (name == QLatin1String("text"))
            words << svg.readElementText().trimmed();
    }
    QVERIFY2(!svg.hasError(), qPrintable(svg.errorString()));
    QCOMPARE(viewBox, QStringLiteral("0 0 500 250"));
    QCOMPARE(title, QStringLiteral("a title"));
    QVERIFY2(words.contains(QStringLiteral("time")), qPrintable(words.join(u'|')));
    QVERIFY(clips > 0);
    QVERIFY(!plot->saveSvg(dir.filePath(QStringLiteral("no/such/folder.svg"))));
    QVERIFY(plot->viewport().size() != QSize(500, 250));
}

void TestRepaint::exportShowsReadyStagedData()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    auto* mg = plot.add<QCPGraph>().get();
    mg->setDeferredDataSwap(true); // the staged export path is opt-in
    mg->setData(std::vector<double> { 0, 10 }, std::vector<std::vector<double>> { { 2, 2 } });
    mg->setComponentPens({ QPen(Qt::red, 4) });
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.replot();
    plot.setDataSwapDebounce(std::chrono::milliseconds { 10000 });
    using Source = QCPSoADataSource<std::vector<double>, std::vector<double>>;
    mg->setDataSource(std::make_shared<Source>(std::vector<double> { 0, 10 },
                                               std::vector<std::vector<double>> { { 8, 8 } }));
    QVERIFY(mg->hasPendingData());

    const QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();

    QVERIFY(!mg->hasPendingData());
    QVERIFY(plot.isReplotQueued());
    const int x = qRound(plot.xAxis->coordToPixel(5));
    const auto redNear = [&](double value)
    {
        const int y = qRound(plot.yAxis->coordToPixel(value));
        int red = 0;
        for (int dy = -2; dy <= 2; ++dy)
            red += pixelsOfColor(image.copy(x, y + dy, 1, 1), Qt::red);
        return red;
    };
    QVERIFY(redNear(8) > 0);
    QCOMPARE(redNear(2), 0);
}

// The legend is on its own buffer ("axes" and "legend"): marking the graph's layer does not redraw
// it.
void TestRepaint::legendShowsAddedGraphAndItsName()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.legend->setVisible(true);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.replot();
    waitUntilSettled(plot);
    const QImage empty = screenOf(&plot);

    auto g = plot.add<QCPGraph>(QVector<double> { 0, 1 }, QVector<double> { 0, 1 }).setName("Bx");
    waitUntilSettled(plot);
    const QImage oneRow = screenOf(&plot);
    const QRect rowArea = plot.legend->outerRect();
    QVERIFY(oneRow.copy(rowArea) != empty.copy(rowArea));

    g.setName("Bx2, a longer name");
    waitUntilSettled(plot);
    const QRect renamedArea = plot.legend->outerRect();
    QVERIFY(screenOf(&plot).copy(renamedArea) != oneRow.copy(renamedArea));
}

void TestRepaint::setLayerRepaintsTheLayerLeft()
{
    auto plot = settledPlot();
    plot->layer(QStringLiteral("overlay"))->setVisible(false);
    plot->replot();
    waitUntilSettled(*plot);
    QVERIFY(pixelsOfColor(screenOf(plot.get()), Qt::red) > 50);

    plot->graph(0)->setLayer(QStringLiteral("overlay"));
    QVERIFY(plot->isReplotQueued());
    waitUntilSettled(*plot);
    QCOMPARE(pixelsOfColor(screenOf(plot.get()), Qt::red), 0);
}

namespace
{
struct AxisAppearanceCase
{
    const char* name;
    std::function<void(QCustomPlot&)> change;
};

// One entry per "yes" row of docs/plans/neoqcp-3/milestone-2-setters.md, section "axes".
const QVector<AxisAppearanceCase>& axisAppearanceCases()
{
    static const QVector<AxisAppearanceCase> cases = {
        { "grid.setSubGridVisible",
          [](QCustomPlot& plot) { plot.xAxis->grid()->setSubGridVisible(true); } },
        { "grid.setAntialiasedSubGrid",
          [](QCustomPlot& plot) { plot.xAxis->grid()->setAntialiasedSubGrid(true); } },
        { "grid.setAntialiasedZeroLine",
          [](QCustomPlot& plot) { plot.xAxis->grid()->setAntialiasedZeroLine(true); } },
        { "grid.setPen",
          [](QCustomPlot& plot) { plot.xAxis->grid()->setPen(QPen(Qt::darkGreen)); } },
        { "grid.setSubGridPen",
          [](QCustomPlot& plot) { plot.xAxis->grid()->setSubGridPen(QPen(Qt::darkCyan)); } },
        { "grid.setZeroLinePen",
          [](QCustomPlot& plot) { plot.xAxis->grid()->setZeroLinePen(QPen(Qt::darkMagenta)); } },
        { "axis.setScaleType",
          [](QCustomPlot& plot) { plot.xAxis->setScale(QCPScale::log()); } },
        { "axis.setSelectedParts",
          [](QCustomPlot& plot) { plot.xAxis->setSelectedParts(QCPAxis::spAxis); } },
        { "axis.setTicker", [](QCustomPlot& plot)
          { plot.xAxis->setTicker(QSharedPointer<QCPAxisTickerFixed>::create()); } },
        { "axis.setTicks", [](QCustomPlot& plot) { plot.xAxis->setTicks(false); } },
        { "axis.setTickLabels", [](QCustomPlot& plot) { plot.xAxis->setTickLabels(false); } },
        { "axis.setTickLabelPadding", [](QCustomPlot& plot)
          { plot.xAxis->setTickLabelPadding(QCP::PixelLength { plot.xAxis->tickLabelPadding().px + 3 }); } },
        { "axis.setTickLabelFont",
          [](QCustomPlot& plot)
          {
              QFont font = plot.xAxis->tickLabelFont();
              font.setPointSizeF(font.pointSizeF() + 2);
              plot.xAxis->setTickLabelFont(font);
          } },
        { "axis.setTickLabelColor",
          [](QCustomPlot& plot) { plot.xAxis->setTickLabelColor(Qt::blue); } },
        { "axis.setTickLabelRotation",
          [](QCustomPlot& plot) { plot.xAxis->setTickLabelRotation(QCP::Degrees { 35 }); } },
        { "axis.setTickLabelSide",
          [](QCustomPlot& plot) { plot.xAxis->setTickLabelSide(QCPAxis::lsInside); } },
        { "axis.setNumberFormat",
          [](QCustomPlot& plot) { plot.xAxis->setNumberFormat(QCP::NumberFormat { 'e', false, false }); } },
        { "axis.setNumberPrecision", [](QCustomPlot& plot)
          { plot.xAxis->setNumberPrecision(plot.xAxis->numberPrecision() + 2); } },
        { "axis.setTickLength", [](QCustomPlot& plot) { plot.xAxis->setTickLengthIn(QCP::PixelLength { 9 }); plot.xAxis->setTickLengthOut(QCP::PixelLength { 0 }); } },
        { "axis.setTickLengthIn", [](QCustomPlot& plot) { plot.xAxis->setTickLengthIn(QCP::PixelLength { 7 }); } },
        { "axis.setTickLengthOut", [](QCustomPlot& plot) { plot.xAxis->setTickLengthOut(QCP::PixelLength { 5 }); } },
        { "axis.setSubTicks", [](QCustomPlot& plot) { plot.xAxis->setSubTicks(false); } },
        { "axis.setSubTickLength", [](QCustomPlot& plot) { plot.xAxis->setSubTickLengthIn(QCP::PixelLength { 6 }); plot.xAxis->setSubTickLengthOut(QCP::PixelLength { 0 }); } },
        { "axis.setSubTickLengthIn", [](QCustomPlot& plot) { plot.xAxis->setSubTickLengthIn(QCP::PixelLength { 5 }); } },
        { "axis.setSubTickLengthOut",
          [](QCustomPlot& plot) { plot.xAxis->setSubTickLengthOut(QCP::PixelLength { 4 }); } },
        { "axis.setBasePen", [](QCustomPlot& plot) { plot.xAxis->setBasePen(QPen(Qt::red, 2)); } },
        { "axis.setTickPen", [](QCustomPlot& plot) { plot.xAxis->setTickPen(QPen(Qt::red, 2)); } },
        { "axis.setSubTickPen",
          [](QCustomPlot& plot) { plot.xAxis->setSubTickPen(QPen(Qt::red, 2)); } },
        { "axis.setLabelFont",
          [](QCustomPlot& plot)
          {
              QFont font = plot.xAxis->labelFont();
              font.setPointSizeF(font.pointSizeF() + 2);
              plot.xAxis->setLabelFont(font);
          } },
        { "axis.setLabelColor", [](QCustomPlot& plot) { plot.xAxis->setLabelColor(Qt::blue); } },
        { "axis.setLabel", [](QCustomPlot& plot) { plot.xAxis->setLabel(QStringLiteral("X")); } },
        { "axis.setLabelPadding",
          [](QCustomPlot& plot) { plot.xAxis->setLabelPadding(QCP::PixelLength { plot.xAxis->labelPadding().px + 3 }); } },
        { "axis.setPadding",
          [](QCustomPlot& plot) { plot.xAxis->setPadding(QCP::PixelLength { plot.xAxis->padding().px + 3 }); } },
        { "axis.setOffset",
          [](QCustomPlot& plot) { plot.xAxis->setOffset(QCP::PixelLength { plot.xAxis->offset().px + 3 }); } },
        { "axis.setSelectedTickLabelFont",
          [](QCustomPlot& plot)
          {
              QFont font = plot.xAxis->tickLabelFont();
              font.setPointSizeF(font.pointSizeF() + 2);
              plot.xAxis->setSelectedTickLabelFont(font);
          } },
        { "axis.setSelectedLabelFont",
          [](QCustomPlot& plot)
          {
              QFont font = plot.xAxis->labelFont();
              font.setPointSizeF(font.pointSizeF() + 2);
              plot.xAxis->setSelectedLabelFont(font);
          } },
        { "axis.setSelectedTickLabelColor",
          [](QCustomPlot& plot) { plot.xAxis->setSelectedTickLabelColor(Qt::magenta); } },
        { "axis.setSelectedLabelColor",
          [](QCustomPlot& plot) { plot.xAxis->setSelectedLabelColor(Qt::magenta); } },
        { "axis.setSelectedBasePen",
          [](QCustomPlot& plot) { plot.xAxis->setSelectedBasePen(QPen(Qt::magenta, 3)); } },
        { "axis.setSelectedTickPen",
          [](QCustomPlot& plot) { plot.xAxis->setSelectedTickPen(QPen(Qt::magenta, 3)); } },
        { "axis.setSelectedSubTickPen",
          [](QCustomPlot& plot) { plot.xAxis->setSelectedSubTickPen(QPen(Qt::magenta, 3)); } },
        { "axis.setLowerEnding",
          [](QCustomPlot& plot) { plot.xAxis->setLowerEnding(QCPLineEnding::esSpikeArrow); } },
        { "axis.setUpperEnding",
          [](QCustomPlot& plot) { plot.xAxis->setUpperEnding(QCPLineEnding::esSpikeArrow); } },
        { "axisRect.setBackground(brush)",
          [](QCustomPlot& plot) { plot.axisRect(0)->setBackground(QBrush(Qt::yellow)); } },
        { "axisRect.setBackground(pixmap)",
          [](QCustomPlot& plot) { plot.axisRect(0)->setBackground(QPixmap(8, 8)); } },
        { "axisRect.setBackground(pixmap, scaled, mode)", [](QCustomPlot& plot)
          { plot.axisRect(0)->setBackground(QPixmap(8, 8), true, Qt::KeepAspectRatio); } },
        { "axisRect.setBackgroundScaled",
          [](QCustomPlot& plot) { plot.axisRect(0)->setBackgroundScaled(false); } },
        { "axisRect.setBackgroundScaledMode", [](QCustomPlot& plot)
          { plot.axisRect(0)->setBackgroundScaledMode(Qt::KeepAspectRatio); } },
        { "axis.setRangeReversed", [](QCustomPlot& plot) { plot.xAxis->setRangeReversed(true); } },
        { "axis.setLabelRenderer",
          [](QCustomPlot& plot) { plot.xAxis->setLabelRenderer(QCPLabelRenderer::plainRenderer()); } },
    };
    return cases;
}

const QVector<AxisAppearanceCase>& equalValueCases()
{
    static const QVector<AxisAppearanceCase> cases {
        { "axis.setLabel", [](QCustomPlot& plot) { plot.xAxis->setLabel(QStringLiteral("x")); } },
        { "axis.setTickLengthIn", [](QCustomPlot& plot) { plot.xAxis->setTickLengthIn(QCP::PixelLength { 7 }); } },
        { "axis.setTickLabelColor",
          [](QCustomPlot& plot) { plot.xAxis->setTickLabelColor(Qt::blue); } },
        { "axis.setPadding", [](QCustomPlot& plot) { plot.xAxis->setPadding(QCP::PixelLength { 6 }); } },
        { "grid.setPen", [](QCustomPlot& plot) { plot.xAxis->grid()->setPen(QPen(Qt::red, 2)); } },
        { "axisRect.setBackgroundScaled",
          [](QCustomPlot& plot) { plot.axisRect(0)->setBackgroundScaled(false); } },
    };
    return cases;
}
} // namespace

void TestRepaint::axisSettersScheduleRepaint_data()
{
    QTest::addColumn<QString>("setter");
    for (const AxisAppearanceCase& c : axisAppearanceCases())
        QTest::newRow(c.name) << QString::fromLatin1(c.name);
}

void TestRepaint::axisSettersScheduleRepaint()
{
    QFETCH(QString, setter);
    auto plot = settledPlot();
    QVERIFY(!plot->isReplotQueued());

    const auto& cases = axisAppearanceCases();
    auto it = std::find_if(cases.cbegin(), cases.cend(), [&setter](const AxisAppearanceCase& c)
                           { return setter == QLatin1String(c.name); });
    QVERIFY(it != cases.cend());
    it->change(*plot);

    QVERIFY2(plot->isReplotQueued(), qPrintable(setter + QStringLiteral(" scheduled no repaint")));
}

namespace
{
struct PlottableAppearanceCase
{
    const char* name;
    // Creates the plottable; the test settles afterwards so only the setter's own dirty counts.
    std::function<QCPPlottable*(QCustomPlot&)> prepare;
    std::function<void(QCPPlottable*)> change;
};

const QVector<PlottableAppearanceCase>& plottableAppearanceCases()
{
    using Plot = QCustomPlot&;
    static const QVector<PlottableAppearanceCase> cases {
        { "graph.setLineStyle", [](Plot plot) -> QCPPlottable* { return plot.graph(0); },
          [](QCPPlottable* p)
          { static_cast<QCPGraph*>(p)->setLineStyle(QCPGraph::lsStepLeft); } },
        { "graph.setScatterSkip", [](Plot plot) -> QCPPlottable* { return plot.graph(0); },
          [](QCPPlottable* p) { static_cast<QCPGraph*>(p)->setScatterSkip(2); } },
        { "graph.setAdaptiveSampling",
          [](Plot plot) -> QCPPlottable* { return plot.graph(0); },
          [](QCPPlottable* p) { static_cast<QCPGraph*>(p)->setAdaptiveSampling(false); } },
        { "graph.setPen", [](Plot plot) -> QCPPlottable* { return plot.graph(0); },
          [](QCPPlottable* p) { p->setPen(QPen(Qt::darkGreen, 3)); } },
        { "graph.setBrush", [](Plot plot) -> QCPPlottable* { return plot.graph(0); },
          [](QCPPlottable* p) { p->setBrush(QBrush(Qt::yellow)); } },
        { "graph.setName", [](Plot plot) -> QCPPlottable* { return plot.graph(0); },
          [](QCPPlottable* p) { p->setName(QStringLiteral("renamed")); } },
        { "curve.setPen",
          [](Plot plot) -> QCPPlottable* { return plot.add<QCPCurve>().get(); },
          [](QCPPlottable* p) { p->setPen(QPen(Qt::darkCyan, 3)); } },
        { "curve.setBrush",
          [](Plot plot) -> QCPPlottable* { return plot.add<QCPCurve>().get(); },
          [](QCPPlottable* p) { p->setBrush(QBrush(Qt::cyan)); } },
        { "curve.setScatterStyle",
          [](Plot plot) -> QCPPlottable* { return plot.add<QCPCurve>().get(); },
          [](QCPPlottable* p)
          {
              static_cast<QCPCurve*>(p)->setScatterStyle(
                  QCPScatterStyle(QCPScatterStyle::ssCircle,QCP::PixelLength { 6 }));
          } },
        { "bars.setWidth",
          [](Plot plot) -> QCPPlottable* { return plot.add<QCPBars>().get(); },
          [](QCPPlottable* p) { static_cast<QCPBars*>(p)->setWidth(0.5); } },
        { "bars.setWidthPixels", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPBars>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPBars*>(p)->setWidth(QCP::PixelLength { 5 }); } },
        { "bars.setBaseValue",
          [](Plot plot) -> QCPPlottable* { return plot.add<QCPBars>().get(); },
          [](QCPPlottable* p) { static_cast<QCPBars*>(p)->setBaseValue(0.5); } },
        { "bars.setStackingGap",
          [](Plot plot) -> QCPPlottable* { return plot.add<QCPBars>().get(); },
          [](QCPPlottable* p) { static_cast<QCPBars*>(p)->setStackingGap(QCP::PixelLength { 2 }); } },
        { "financial.setWidth", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPFinancial>().get(); },
          [](QCPPlottable* p) { static_cast<QCPFinancial*>(p)->setWidth(0.3); } },
        { "financial.setChartStyle", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPFinancial>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPFinancial*>(p)->setChartStyle(QCPFinancial::csOhlc); } },
        { "financial.setPenNegative", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPFinancial>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPFinancial*>(p)->setPenNegative(QPen(Qt::magenta, 2)); } },
        { "statisticalbox.setWidth", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPStatisticalBox>().get(); },
          [](QCPPlottable* p) { static_cast<QCPStatisticalBox*>(p)->setWidth(0.6); } },
        { "statisticalbox.setWhiskerPen", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPStatisticalBox>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPStatisticalBox*>(p)->setWhiskerPen(QPen(Qt::magenta, 2)); } },
        { "statisticalbox.setMedianPen", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPStatisticalBox>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPStatisticalBox*>(p)->setMedianPen(QPen(Qt::darkGreen, 3)); } },
        { "errorbars.setWhiskerWidth", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPErrorBars>().get(); },
          [](QCPPlottable* p) { static_cast<QCPErrorBars*>(p)->setWhiskerWidth(QCP::PixelLength { 10 }); } },
        { "errorbars.setErrorType", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPErrorBars>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPErrorBars*>(p)->setErrorType(QCPErrorBars::etKeyError); } },
        { "colormap.setDataRange", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPColorMap>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPColorMap*>(p)->setDataRange(QCPRange(0, 5)); } },
        { "colormap.setDataScaleType", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPColorMap>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPColorMap*>(p)->setDataScale(QCPScale::log()); } },
        { "colormap.setGradient", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPColorMap>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPColorMap*>(p)->setGradient(QCPColorGradient::gpJet); } },
        { "colormap.setInterpolate", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPColorMap>().get(); },
          [](QCPPlottable* p) { static_cast<QCPColorMap*>(p)->setInterpolate(true); } },
        { "colormap.setTightBoundary", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPColorMap>().get(); },
          [](QCPPlottable* p) { static_cast<QCPColorMap*>(p)->setTightBoundary(true); } },
        { "colormap.setGapThreshold", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPColorMap>().get(); },
          [](QCPPlottable* p) { static_cast<QCPColorMap*>(p)->setGapThreshold(0.5); } },
        { "colormap.setContourPen", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPColorMap>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPColorMap*>(p)->setContourPen(QPen(Qt::magenta, 2)); } },
        { "colormap.setAutoContourLevels", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPColorMap>().get(); },
          [](QCPPlottable* p) { static_cast<QCPColorMap*>(p)->setAutoContourLevels(8); } },
        { "histogram.setBins", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPHistogram>().get(); },
          [](QCPPlottable* p) { static_cast<QCPHistogram*>(p)->setBins(12); } },
        { "histogram.setStyle", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPHistogram>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPHistogram*>(p)->setStyle(QCPHistogram::Style::Step); } },
        { "histogram2d.setContourPen", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPHistogram2D>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPHistogram2D*>(p)->setContourPen(QPen(Qt::magenta, 2)); } },
        { "multigraph.setLineStyle", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPGraph>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPGraph*>(p)->setLineStyle(QCPGraph::lsNone); } },
        { "multigraph.setAdaptiveSampling", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPGraph>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPGraph*>(p)->setAdaptiveSampling(false); } },
        { "waterfall.setOffsetMode", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPWaterfallGraph>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPWaterfallGraph*>(p)->setOffsetMode(QCPWaterfallGraph::OffsetMode::Custom); } },
        { "waterfall.setGain", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPWaterfallGraph>().get(); },
          [](QCPPlottable* p) { static_cast<QCPWaterfallGraph*>(p)->setGain(2.0); } },
        { "waterfall.setNormalize", [](Plot plot) -> QCPPlottable*
          { return plot.add<QCPWaterfallGraph>().get(); }, [](QCPPlottable* p)
          { static_cast<QCPWaterfallGraph*>(p)->setNormalize(false); } },
    };
    return cases;
}
} // namespace

void TestRepaint::plottableSettersScheduleRepaint_data()
{
    QTest::addColumn<QString>("setter");
    for (const PlottableAppearanceCase& c : plottableAppearanceCases())
        QTest::newRow(c.name) << QString::fromLatin1(c.name);
}

void TestRepaint::plottableSettersScheduleRepaint()
{
    QFETCH(QString, setter);
    const auto& cases = plottableAppearanceCases();
    auto it = std::find_if(cases.cbegin(), cases.cend(), [&setter](const PlottableAppearanceCase& c)
                           { return setter == QLatin1String(c.name); });
    QVERIFY(it != cases.cend());

    auto plot = settledPlot();
    QCPPlottable* plottable = it->prepare(*plot);
    QVERIFY(plottable);
    waitUntilSettled(*plot);
    QVERIFY(!plot->isReplotQueued());

    it->change(plottable);
    QVERIFY2(plot->isReplotQueued(), qPrintable(setter + QStringLiteral(" scheduled no repaint")));
}

void TestRepaint::plottableEqualValueDoesNotDirty_data()
{
    QTest::addColumn<QString>("setter");
    static const char* const names[]
        = { "graph.setPen",         "graph.setName",           "curve.setPen",     "bars.setWidth",
            "colormap.setGradient", "multigraph.setLineStyle", "waterfall.setGain" };
    for (const char* name : names)
        QTest::newRow(name) << QString::fromLatin1(name);
}

void TestRepaint::plottableEqualValueDoesNotDirty()
{
    QFETCH(QString, setter);
    const auto& cases = plottableAppearanceCases();
    auto it = std::find_if(cases.cbegin(), cases.cend(), [&setter](const PlottableAppearanceCase& c)
                           { return setter == QLatin1String(c.name); });
    QVERIFY(it != cases.cend());

    auto plot = settledPlot();
    QCPPlottable* plottable = it->prepare(*plot);
    QVERIFY(plottable);
    waitUntilSettled(*plot);

    it->change(plottable);
    QVERIFY2(plot->isReplotQueued(), qPrintable(setter + QStringLiteral(" changed nothing")));
    waitUntilSettled(*plot);

    it->change(plottable); // same value: there is nothing new to draw
    QVERIFY2(!plot->isReplotQueued(),
             qPrintable(setter + QStringLiteral(" repainted an equal value")));
}

void TestRepaint::plottableGroupVisibilityRepaints()
{
    auto plot = settledPlot();
    QCPPlottableGroup* group = plot->addPlottableGroup(QStringLiteral("g"));
    QVERIFY(group);
    group->addMember(plot->graph(0));
    waitUntilSettled(*plot);

    group->setVisible(false);
    QVERIFY(plot->isReplotQueued());
}

void TestRepaint::axisMarginChangeDuringPanRepaints()
{
    // A margin change moves the axis rect, so every layer must be redrawn at the new geometry: a
    // pan in progress would otherwise translate the old frame and leave the fill at the old edge.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto* fill = plot.add<FillStub>().get();
    fill->setPen(QPen(kBlue));
    plot.xAxis->setLabel(QStringLiteral("x"));
    plot.yAxis->setLabel(QStringLiteral("y"));
    plot.replot();
    waitUntilSettled(plot);
    const QRect before = plot.axisRect()->rect();

    fill->stall = QPointF(5, 0); // a pan in progress
    plot.xAxis->setTickLengthOut(QCP::PixelLength { 60 }); // outside ticks take margin: the rect moves
    waitUntilSettled(plot);
    const QRect after = plot.axisRect()->rect();
    QVERIFY2(after != before, "the margin change must move the axis rect");

    // The fill is drawn over exactly the axis rect, so its bounding box is the rect: anything else
    // means the layer was shifted by the pending pan.
    const QImage screen = screenOf(&plot);
    int minX = screen.width(), minY = screen.height(), maxX = -1, maxY = -1;
    for (int y = 0; y < screen.height(); ++y)
    {
        for (int x = 0; x < screen.width(); ++x)
        {
            const QColor c = screen.pixelColor(x, y);
            if (c.blue() > 200 && c.red() < 80 && c.green() < 80)
            {
                minX = qMin(minX, x);
                minY = qMin(minY, y);
                maxX = qMax(maxX, x);
                maxY = qMax(maxY, y);
            }
        }
    }
    QVERIFY(maxX >= minX);
    // The fill covers exactly the axis rect; one pixel of slack for the antialiased border. A layer
    // translated by the pending pan would be off by the stall, not by one pixel.
    const QRect drawn(QPoint(minX, minY), QPoint(maxX, maxY));
    QVERIFY2(qAbs(drawn.left() - after.left()) <= 1 && qAbs(drawn.top() - after.top()) <= 1
                 && qAbs(drawn.right() - after.right()) <= 1
                 && qAbs(drawn.bottom() - after.bottom()) <= 1,
             qPrintable(QStringLiteral("drawn %1,%2 %3x%4 vs rect %5,%6 %7x%8")
                            .arg(drawn.x())
                            .arg(drawn.y())
                            .arg(drawn.width())
                            .arg(drawn.height())
                            .arg(after.x())
                            .arg(after.y())
                            .arg(after.width())
                            .arg(after.height())));
}

void TestRepaint::multiGraphLineStyleResetsComponents()
{
    // A component may carry its own style; the global setter must still reset it, so comparing the
    // global member alone is not enough to decide "nothing changed".
    QCustomPlot plot;
    auto* mg = plot.add<QCPGraph>().get();
    auto source = std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
        std::vector<double> { 0.0, 1.0 }, std::vector<std::vector<double>> { { 0.0, 1.0 } });
    mg->setDataSource(source);
    QCOMPARE(mg->componentCount(), 1);

    mg->setComponentLineStyle(0, QCPGraph::lsStepLeft);
    QCOMPARE(mg->component(0).lineStyle, QCPGraph::lsStepLeft);

    mg->setLineStyle(QCPGraph::lsLine);
    QCOMPARE(mg->component(0).lineStyle, QCPGraph::lsLine);
}

void TestRepaint::barsGroupSpacingRepaints()
{
    // The bars group is a QObject, not a layerable: it has to mark its member bars, a plot-wide
    // request would dirty no layer and the bars would keep their old spacing.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto* group = new QCPBarsGroup(&plot);
    auto* first = plot.add<QCPBars>().get();
    auto* second = plot.add<QCPBars>().get();
    for (auto* bars : { first, second })
    {
        bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group));
        bars->setData({ 1.0, 2.0, 3.0 }, { 0.5, 1.0, 0.5 });
    }
    plot.xAxis->setRange(0.5, 3.5);
    plot.yAxis->setRange(0, 1.5);
    plot.replot();
    waitUntilSettled(plot);
    const QImage before = screenOf(&plot);

    group->setSpacing(0.3);
    waitUntilSettled(plot);
    QVERIFY2(before != screenOf(&plot), "the new spacing never reached the screen");
}

void TestRepaint::axisUnlistedHandsOffsetToSibling()
{
    // Removing the innermost axis of a side hands its offset to the next one, which now dirties
    // layers: that must not happen while the plot is being torn down (~QCPAxis -> unlistAxis).
    auto plot = settledPlot();
    QCPAxisRect* rect = plot->axisRect();
    const QCPHandle<QCPAxis> inner = rect->addAxis(QCPAxis::atRight);
    const QCPHandle<QCPAxis> outer = rect->addAxis(QCPAxis::atRight);
    inner->setOffset(QCP::PixelLength { 30 });
    waitUntilSettled(*plot);

    rect->removeAxis(inner); // outer inherits the offset, and the changed margins repaint
    QVERIFY(plot->isReplotQueued());

    waitUntilSettled(*plot);
    delete outer.get(); // the rect takes the axis out of its lists on the way out
    waitUntilSettled(*plot);
    plot->replot();
    QVERIFY(!plot->isReplotQueued());
}

void TestRepaint::equalValueDoesNotDirty_data()
{
    QTest::addColumn<QString>("setter");
    for (const AxisAppearanceCase& c : equalValueCases())
        QTest::newRow(c.name) << QString::fromLatin1(c.name);
}

void TestRepaint::equalValueDoesNotDirty()
{
    QFETCH(QString, setter);
    const auto& cases = equalValueCases();
    auto it = std::find_if(cases.cbegin(), cases.cend(), [&setter](const AxisAppearanceCase& c)
                           { return setter == QLatin1String(c.name); });
    QVERIFY(it != cases.cend());

    auto plot = settledPlot();
    waitUntilSettled(*plot);

    it->change(*plot);
    QVERIFY2(plot->isReplotQueued(), qPrintable(setter + QStringLiteral(" changed nothing")));
    waitUntilSettled(*plot);

    it->change(*plot); // same value: there is nothing new to draw
    QVERIFY2(!plot->isReplotQueued(),
             qPrintable(setter + QStringLiteral(" repainted an equal value")));
}

namespace
{
struct RemainingCase
{
    const char* name;
    std::function<QObject*(QCustomPlot&)> prepare;
    std::function<void(QObject*)> change;
};

const QVector<RemainingCase>& remainingCases()
{
    static const QVector<RemainingCase> cases {
        { "text.setColor",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemText>();
              item->position->set(QCP::Data { 1, 1 });
              return item;
          },
          [](QObject* o) { static_cast<QCPItemText*>(o)->setColor(Qt::green); } },
        { "text.setRotation",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemText>();
              item->position->set(QCP::Data { 1, 1 });
              return item;
          },
          [](QObject* o) { static_cast<QCPItemText*>(o)->setRotation(QCP::Degrees { 15 }); } },
        { "line.setPen",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemLine>();
              item->start->set(QCP::Data { 0, 0 });
              item->end->set(QCP::Data { 1, 1 });
              return item;
          },
          [](QObject* o) { static_cast<QCPItemLine*>(o)->setPen(QPen(Qt::darkGreen, 3)); } },
        { "ellipse.setBrush",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemEllipse>();
              item->topLeft->set(QCP::Data { 1, 1 });
              item->bottomRight->set(QCP::Data { 3, 3 });
              return item;
          },
          [](QObject* o) { static_cast<QCPItemEllipse*>(o)->setBrush(QBrush(Qt::cyan)); } },
        { "rect.setPen",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemRect>();
              item->topLeft->set(QCP::Data { 1, 1 });
              item->bottomRight->set(QCP::Data { 3, 3 });
              return item;
          },
          [](QObject* o) { static_cast<QCPItemRect*>(o)->setPen(QPen(Qt::magenta, 3)); } },
        { "span.setRange",
          [](QCustomPlot& plot) -> QObject*
          {
              auto span = plot.add<QCPItemSpan>(Qt::Horizontal);
              return span;
          },
          [](QObject* o) { static_cast<QCPItemSpan*>(o)->setRange(QCPRange(2.5, 7.5)); } },
        { "legend.setFont", [](QCustomPlot& plot) -> QObject* { return plot.legend; },
          [](QObject* o)
          { static_cast<QCPLegend*>(o)->setFont(QFont(QStringLiteral("Helvetica"), 17)); } },
        { "legend.setIconSize", [](QCustomPlot& plot) -> QObject* { return plot.legend; },
          [](QObject* o) { static_cast<QCPLegend*>(o)->setIconSize(QSize(37, 37)); } },
        { "groupLegend.setExpanded",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* legend = new QCPLegend();
              QCP_CHECK(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPLegend>(legend)),
                        "the plot cannot take a second legend");
              auto* multi = plot.add<QCPGraph>().get();
              auto* group = new QCPGroupLegendItem(legend, multi);
              QCP_CHECK(legend->addItem(std::unique_ptr<QCPLegendItem>(group)),
                        "the legend cannot take the group row");
              return group;
          },
          [](QObject* o) { static_cast<QCPGroupLegendItem*>(o)->setExpanded(true); } },
        { "polarAxis.setTickLabelMode",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* area = new QCPPolarArea(&plot);
              QCP_CHECK(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)),
                        "the plot cannot take a polar area");
              return area->angularAxis();
          },
          [](QObject* o)
          {
              static_cast<QCPPolarAxisAngular*>(o)->setTickLabelMode(
                  QCPPolarAxisAngular::lmRotated);
          } },
        { "polarAxis.setSelectedSubTickPen",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* area = new QCPPolarArea(&plot);
              QCP_CHECK(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)),
                        "the plot cannot take a polar area");
              return area->angularAxis();
          },
          [](QObject* o)
          { static_cast<QCPPolarAxisAngular*>(o)->setSelectedSubTickPen(QPen(Qt::magenta, 3)); } },
        { "polarGrid.setRadialZeroLinePen",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* area = new QCPPolarArea(&plot);
              QCP_CHECK(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)),
                        "the plot cannot take a polar area");
              return area->grid();
          },
          [](QObject* o)
          { static_cast<QCPPolarGrid*>(o)->setRadialZeroLinePen(QPen(Qt::magenta, 2)); } },
        { "layerable.setAntialiased", [](QCustomPlot& plot) -> QObject* { return plot.graph(0); },
          [](QObject* o) { static_cast<QCPLayerable*>(o)->setAntialiased(false); } },
        { "line.setHead",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemLine>();
              item->start->set(QCP::Data { 0, 0 });
              item->end->set(QCP::Data { 1, 1 });
              return item;
          },
          [](QObject* o)
          {
              static_cast<QCPItemLine*>(o)->setHead(QCPLineEnding(QCPLineEnding::esDisc,QCP::PixelLength { 12 },QCP::PixelLength { 12 }));
          } },
        { "richText.setHtml",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemRichText>();
              item->position->set(QCP::Data { 1, 1 });
              return item;
          },
          [](QObject* o)
          { static_cast<QCPItemRichText*>(o)->setHtml(QStringLiteral("<b>x</b>")); } },
        { "polarAxis.setAngle",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* area = new QCPPolarArea(&plot);
              QCP_CHECK(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)),
                        "the plot cannot take a polar area");
              return area->angularAxis();
          },
          [](QObject* o) { static_cast<QCPPolarAxisAngular*>(o)->setAngle(QCP::Degrees { 45 }); } },
        { "polarAxis.setNumberFormat",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* area = new QCPPolarArea(&plot);
              QCP_CHECK(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)),
                        "the plot cannot take a polar area");
              return area->angularAxis();
          },
          [](QObject* o)
          { static_cast<QCPPolarAxisAngular*>(o)->setNumberFormat(QCP::NumberFormat { 'f', false, false }); } },
        { "polarArea.setBackground",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* area = new QCPPolarArea(&plot);
              QCP_CHECK(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)),
                        "the plot cannot take a polar area");
              return area;
          },
          [](QObject* o)
          {
              static const QPixmap pixmap(8, 8); // one instance, so the cacheKey repeats
              static_cast<QCPPolarArea*>(o)->setBackground(pixmap);
          } },
        { "pixmap.setScaled",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemPixmap>();
              item->setPixmap(QPixmap(4, 4));
              item->topLeft->set(QCP::Data { 1, 1 });
              item->bottomRight->set(QCP::Data { 3, 3 });
              return item;
          },
          [](QObject* o) { static_cast<QCPItemPixmap*>(o)->setScaled(true); } },
        { "tracer.setSize",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemTracer>();
              item->follow(plot.graph(0));
              item->setKey(5);
              return item;
          },
          [](QObject* o) { static_cast<QCPItemTracer*>(o)->setSize(QCP::PixelLength { 12 }); } },
        { "tracer.setStyle",
          [](QCustomPlot& plot) -> QObject*
          {
              auto item = plot.add<QCPItemTracer>();
              item->follow(plot.graph(0));
              item->setKey(5);
              return item;
          },
          [](QObject* o) { static_cast<QCPItemTracer*>(o)->setStyle(QCPItemTracer::tsSquare); } },
        { "textElement.setText",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* el = new QCPTextElement(&plot, QStringLiteral("title"));
              plot.plotLayout()->insertRow(0);
              QCP_CHECK(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPTextElement>(el)),
                        "the plot cannot take the text element");
              return el;
          },
          [](QObject* o) { static_cast<QCPTextElement*>(o)->setText(QStringLiteral("changed")); } },
        { "textElement.setTextColor",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* el = new QCPTextElement(&plot, QStringLiteral("title"));
              plot.plotLayout()->insertRow(0);
              QCP_CHECK(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPTextElement>(el)),
                        "the plot cannot take the text element");
              return el;
          },
          [](QObject* o) { static_cast<QCPTextElement*>(o)->setTextColor(Qt::darkRed); } },
        { "colorScale.setBarWidth",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* scale = new QCPColorScale(&plot);
              QCP_CHECK(plot.plotLayout()->addElement(1, 1, std::unique_ptr<QCPColorScale>(scale)),
                        "the plot cannot take the colour scale");
              return scale;
          },
          [](QObject* o) { static_cast<QCPColorScale*>(o)->setBarWidth(QCP::PixelLength { 30 }); } },
        { "colorScale.setLabel",
          [](QCustomPlot& plot) -> QObject*
          {
              auto* scale = new QCPColorScale(&plot);
              QCP_CHECK(plot.plotLayout()->addElement(1, 1, std::unique_ptr<QCPColorScale>(scale)),
                        "the plot cannot take the colour scale");
              return scale;
          },
          [](QObject* o) { static_cast<QCPColorScale*>(o)->setLabel(QStringLiteral("z")); } },
        { "legend.setBorderPen", [](QCustomPlot& plot) -> QObject* { return plot.legend; },
          [](QObject* o) { static_cast<QCPLegend*>(o)->setBorderPen(QPen(Qt::darkBlue, 2)); } },
        { "polarAxis.setTickLabelColor", [](QCustomPlot& plot) -> QObject*
          { return (new QCPPolarArea(&plot))->angularAxis(); }, [](QObject* o)
          { static_cast<QCPPolarAxisAngular*>(o)->setTickLabelColor(Qt::darkBlue); } },
        { "polarAxis.setBasePen", [](QCustomPlot& plot) -> QObject*
          { return (new QCPPolarArea(&plot))->angularAxis(); }, [](QObject* o)
          { static_cast<QCPPolarAxisAngular*>(o)->setBasePen(QPen(Qt::darkBlue, 3)); } },
        { "polarGrid.setAngularPen",
          [](QCustomPlot& plot) -> QObject*
          {
              return (new QCPPolarArea(&plot))->grid().get();
          },
          [](QObject* o)
          { static_cast<QCPPolarGrid*>(o)->setAngularPen(QPen(Qt::darkGreen, 3)); } },
        { "layer.setVisible",
          [](QCustomPlot& plot) -> QObject* { return plot.layer(QStringLiteral("overlay")); },
          [](QObject* o) { static_cast<QCPLayer*>(o)->setVisible(false); } },
    };
    return cases;
}
} // namespace

void TestRepaint::remainingEqualValueDoesNotDirty_data()
{
    QTest::addColumn<QString>("setter");
    for (const RemainingCase& c : remainingCases())
        QTest::newRow(c.name) << QString::fromLatin1(c.name);
}

void TestRepaint::remainingEqualValueDoesNotDirty()
{
    QFETCH(QString, setter);
    const auto& cases = remainingCases();
    auto it = std::find_if(cases.cbegin(), cases.cend(), [&setter](const RemainingCase& c)
                           { return setter == QLatin1String(c.name); });
    QVERIFY(it != cases.cend());

    auto plot = settledPlot();
    QObject* object = it->prepare(*plot);
    waitUntilSettled(*plot);
    waitUntilSettled(*plot);

    it->change(object);
    QVERIFY2(plot->isReplotQueued(), qPrintable(setter + QStringLiteral(" changed nothing")));
    waitUntilSettled(*plot);

    it->change(object); // same value: nothing new to draw
    QVERIFY2(!plot->isReplotQueued(),
             qPrintable(setter + QStringLiteral(" repainted an equal value")));
}

void TestRepaint::remainingSettersScheduleRepaint_data()
{
    QTest::addColumn<QString>("setter");
    for (const RemainingCase& c : remainingCases())
        QTest::newRow(c.name) << QString::fromLatin1(c.name);
}

void TestRepaint::remainingSettersScheduleRepaint()
{
    QFETCH(QString, setter);
    const auto& cases = remainingCases();
    auto it = std::find_if(cases.cbegin(), cases.cend(), [&setter](const RemainingCase& c)
                           { return setter == QLatin1String(c.name); });
    QVERIFY(it != cases.cend());

    auto plot = settledPlot();
    QObject* object = it->prepare(*plot);
    waitUntilSettled(*plot);
    waitUntilSettled(*plot); // a prepare may queue twice
    QVERIFY(!plot->isReplotQueued());

    it->change(object);
    QVERIFY2(plot->isReplotQueued(), qPrintable(setter + QStringLiteral(" scheduled no repaint")));
}

void TestRepaint::orphanPlottableKeepsName()
{
    // A plottable built without axes is a valid detached object: it has no legend to mark, but its
    // name is still its own.
    QCPGraph graph;
    graph.setName(QStringLiteral("orphan"));
    QCOMPARE(graph.name(), QStringLiteral("orphan"));
}

void TestRepaint::axisRectMarginsMoveTheContent()
{
    // A margin change on the axis rect moves the inner rect, so the axes, grid and plottables must
    // be redrawn there: a pending pan translation must not keep them at the old pixels.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto* fill = plot.add<FillStub>().get();
    fill->setPen(QPen(kBlue));
    plot.replot();
    waitUntilSettled(plot);
    const QRect before = plot.axisRect()->rect();

    fill->stall = QPointF(5, 0); // a pan in progress
    plot.axisRect()->setMinimumMargins(QMargins(40, 30, 10, 10));
    waitUntilSettled(plot);
    const QRect after = plot.axisRect()->rect();
    QVERIFY2(after != before, "the margin change must move the axis rect");

    const QImage screen = screenOf(&plot);
    int minX = screen.width(), minY = screen.height(), maxX = -1, maxY = -1;
    for (int y = 0; y < screen.height(); ++y)
        for (int x = 0; x < screen.width(); ++x)
        {
            const QColor c = screen.pixelColor(x, y);
            if (c.blue() > 200 && c.red() < 80 && c.green() < 80)
            {
                minX = qMin(minX, x);
                minY = qMin(minY, y);
                maxX = qMax(maxX, x);
                maxY = qMax(maxY, y);
            }
        }
    QVERIFY(maxX >= minX);
    const QRect drawn(QPoint(minX, minY), QPoint(maxX, maxY));
    QVERIFY2(qAbs(drawn.left() - after.left()) <= 1 && qAbs(drawn.top() - after.top()) <= 1
                 && qAbs(drawn.right() - after.right()) <= 1
                 && qAbs(drawn.bottom() - after.bottom()) <= 1,
             qPrintable(QStringLiteral("drawn %1,%2 %3x%4 vs rect %5,%6 %7x%8")
                            .arg(drawn.x())
                            .arg(drawn.y())
                            .arg(drawn.width())
                            .arg(drawn.height())
                            .arg(after.x())
                            .arg(after.y())
                            .arg(after.width())
                            .arg(after.height())));
}

void TestRepaint::polarPlotSettles()
{
    // An unscaled background pixmap used to mark dirty from inside drawBackground(), so every draw
    // queued another repaint.
    auto plot = settledPlot();
    auto* area = new QCPPolarArea(plot.get());
    QVERIFY(plot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)));
    area->setBackground(QPixmap(8, 8));
    area->setBackgroundScaled(false);
    area->angularAxis()->setRange(0, 360);
    if (QCPPolarAxisRadial* radial = area->radialAxis())
        radial->setRange(0, 1);
    plot->replot();
    waitUntilSettled(*plot);
    waitUntilSettled(*plot);

    int replots = 0;
    QObject::connect(plot.get(), &QCustomPlot::afterReplot, [&replots] { ++replots; });
    QTest::qWait(200);
    QCOMPARE(replots, 0);
    QVERIFY(!plot->isReplotQueued());
}

void TestRepaint::rangeChangeRepaintsItsLayers_data()
{
    QTest::addColumn<QString>("kind");
    QTest::newRow("cartesian") << QStringLiteral("cartesian");
    QTest::newRow("polar") << QStringLiteral("polar");
}

void TestRepaint::rangeChangeRepaintsItsLayers()
{
    // A range change moves what every layer of the axis draws, so it must dirty those layers and
    // not only the axis itself (R19).
    QFETCH(QString, kind);
    QCustomPlot plot;
    plot.resize(400, 300);
    if (kind == QLatin1String("cartesian"))
    {
        QVERIFY(plot.addLayer(QStringLiteral("items")));
        auto line = plot.add<QCPItemLine>();
        line->setLayer(QStringLiteral("items"));
        line->setPen(QPen(kBlue, 3));
        line->start->set(QCP::Data { 5, 0 });
        line->end->set(QCP::Data { 5, 10 });
        plot.xAxis->setRange(0, 10);
        plot.yAxis->setRange(0, 10);
        plot.replot();
        waitUntilSettled(plot);
        QVERIFY(qAbs(blueColumn(screenOf(&plot)) - plot.xAxis->coordToPixel(5)) <= 2);
        plot.xAxis->setRange(0, 20);
        waitUntilSettled(plot);
        QVERIFY2(qAbs(blueColumn(screenOf(&plot)) - plot.xAxis->coordToPixel(5)) <= 2,
                 "the item's layer kept the pixels of the old range");
        return;
    }

    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1);
    auto graph = area->add<QCPPolarGraph>(QVector<double> { 0, 90, 180, 270, 360 },
                                          QVector<double> { 1, 1, 1, 1, 1 });
    QVERIFY(graph);
    graph->setPen(QPen(kBlue, 3));
    area->grid()->setVisible(false);
    area->angularAxis()->setTicks(false);
    area->angularAxis()->setTickLabels(false);
    area->radialAxis()->setTicks(false);
    area->radialAxis()->setTickLabels(false);
    plot.replot();
    waitUntilSettled(plot);
    const QImage before = screenOf(&plot);
    area->radialAxis()->setRange(0, 2);
    waitUntilSettled(plot);
    QVERIFY2(screenOf(&plot) != before,
             "a polar range change left the graph layer at its old pixels");
}

void TestRepaint::aPolarAxisChangeDirtiesItsPlottablesLayers()
{
    // The plottables of a polar area's systems draw in its disc: a rotation moves them, so their
    // layer must follow as the graphs' does.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1);
    QVERIFY(plot.addLayer(QStringLiteral("arc")));
    auto* plottable = area->add<SystemStub>().get();
    plottable->setLayer(QStringLiteral("arc"));
    QCPLayer* layer = plot.layer(QStringLiteral("arc"));
    QVERIFY(layer);
    waitUntilSettled(plot);
    QVERIFY(!layer->dirtiedAfterDraw());

    area->angularAxis()->setAngle(QCP::Degrees { 30 });

    QVERIFY2(layer->dirtiedAfterDraw(),
             "a rotation left the layer of the area's plottables at its old pixels");
    waitUntilSettled(plot);
    QVERIFY(!layer->dirtiedAfterDraw());
}

void TestRepaint::aPolarLookChangeDirtiesTheGraphLayers()
{
    // A rotation or a radial look change moves what the graphs draw, wherever their layer sits:
    // dirtying only the axis's own layer would leave them at their old pixels.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1);
    auto graph = area->add<QCPPolarGraph>(QVector<double> { 0, 180 }, QVector<double> { 0.5, 0.5 });
    QVERIFY(graph);
    QVERIFY(plot.addLayer(QStringLiteral("polar graph"), QCPHandle<QCPLayer>(plot.layer(QStringLiteral("main")))));
    QCPLayer* graphLayer = plot.layer(QStringLiteral("polar graph"));
    QVERIFY(graphLayer);
    graph->setLayer(QCPHandle<QCPLayer>(graphLayer));
    plot.replot();
    waitUntilSettled(plot);
    QVERIFY2(!graphLayer->dirtiedAfterDraw(), "a settled graph layer must not be dirty");

    area->angularAxis()->setAngle(QCP::Degrees { 30 });
    QVERIFY2(graphLayer->dirtiedAfterDraw(), "the rotation did not mark the graph layer");

    waitUntilSettled(plot);
    QVERIFY(!graphLayer->dirtiedAfterDraw());
    area->radialAxis()->setRangeReversed(true);
    QVERIFY2(graphLayer->dirtiedAfterDraw(), "the radial look change did not mark the graph layer");
}

void TestRepaint::polarBackgroundEdgeIsAntialiased()
{
    // The brush used to be filled through the disc's 1-bit region clip: the rim was either brush or
    // background, never the blend an antialiased ellipse leaves.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.setBackground(Qt::white);
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    area->setBackground(QBrush(Qt::red));
    area->grid()->setVisible(false);
    area->angularAxis()->setTicks(false);
    area->angularAxis()->setTickLabels(false);
    area->radialAxis()->setTicks(false);
    area->radialAxis()->setTickLabels(false);
    // The axes' own pens draw over the brush: the ring on the rim, the spoke through the centre.
    area->angularAxis()->setBasePen(Qt::NoPen);
    area->radialAxis()->setBasePen(Qt::NoPen);
    plot.replot();
    waitUntilSettled(plot);

    const QImage image = screenOf(&plot);
    const int y = qRound(area->center().y());
    const int rim = qRound(area->center().x() + area->radius());
    QCOMPARE(image.pixelColor(qRound(area->center().x()), y), QColor(Qt::red));
    int blended = 0;
    for (int x = rim - 2; x <= rim + 2; ++x)
    {
        const QColor pixel = image.pixelColor(x, y);
        if (pixel != QColor(Qt::red) && pixel != QColor(Qt::white))
            ++blended;
    }
    QVERIFY2(blended > 0, "the rim jumps from the brush to the background: no antialiased edge");
}

void TestRepaint::exportSettlesPendingTheme()
{
    auto plot = settledPlot();
    QCPTheme dark;
    dark.setBackground(Qt::black);
    plot->setTheme(QCPHandle<QCPTheme>(&dark));
    // Mutating the theme only queues a 0 ms timer; the export must not show the old colours.
    dark.setBackground(Qt::darkMagenta);
    const QImage image = plot->toPixmap(QCPExportOptions { .size = QSize(200, 150) }).toImage();
    const QColor corner = image.pixelColor(1, 1);
    QVERIFY2(qAbs(corner.hue() - QColor(Qt::darkMagenta).hue()) < 20, qPrintable(corner.name()));
}

void TestRepaint::layoutSettersIgnoreEqualValues()
{
    // The layout calls these on every replot with the values it just computed. A setter that marks
    // an unchanged value would dirty a layer on every frame, and nothing could ever translate.
    auto plot = settledPlot();
    waitUntilSettled(*plot);

    QCPAxisRect* rect = plot->axisRect();
    rect->setMargins(rect->margins());
    rect->setMinimumMargins(rect->minimumMargins());
    rect->setMinimumSize(rect->minimumSize());
    rect->setMaximumSize(rect->maximumSize());
    rect->setAutoMargins(rect->autoMargins());
    auto* grid = qobject_cast<QCPLayoutGrid*>(plot->plotLayout());
    QVERIFY(grid);
    grid->setRowSpacing(grid->rowSpacing());
    grid->setColumnSpacing(grid->columnSpacing());

    QVERIFY(!plot->isReplotQueued());
}

void TestRepaint::anEqualScatterStyleDoesNotRepaint()
{
    auto plot = settledPlot();
    auto graph = plot->graph(0);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    waitUntilSettled(*plot);

    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    QVERIFY2(!plot->isReplotQueued(), "an equal scatter style repainted");
}

void TestRepaint::anEqualComponentScatterStyleDoesNotRepaint()
{
    auto plot = settledPlot();
    auto graph = plot->graph(0);
    graph->setComponentScatterStyle(0, QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    waitUntilSettled(*plot);

    graph->setComponentScatterStyle(0, QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 6 }));
    QVERIFY2(!plot->isReplotQueued(), "an equal component scatter style repainted");
}

void TestRepaint::clearingTheColoursOfAnUncolouredGraphDoesNotRepaint()
{
    auto plot = settledPlot();
    auto graph = plot->graph(0);
    waitUntilSettled(*plot);

    graph->setColorValues(std::vector<double> {});
    QVERIFY2(!plot->isReplotQueued(), "clearing the colours of an uncoloured graph repainted");
}

void TestRepaint::restackingBarsToTheSamePlaceDoesNotRepaint()
{
    auto plot = settledPlot();
    auto lower = plot->add<QCPBars>();
    auto upper = plot->add<QCPBars>();
    upper->moveAbove(lower);
    waitUntilSettled(*plot);

    upper->moveAbove(lower);
    QVERIFY2(!plot->isReplotQueued(), "restacking to the same place repainted");
}

void TestRepaint::unstackingAnUnstackedBarDoesNotRepaint()
{
    auto plot = settledPlot();
    auto lone = plot->add<QCPBars>();
    waitUntilSettled(*plot);

    lone->moveAbove(nullptr);
    QVERIFY2(!plot->isReplotQueued(), "unstacking an unstacked bar repainted");
}

void TestRepaint::graphTracerSettles()
{
    // The tracer recomputes its position inside draw(); that must not dirty the layer again, or
    // every replot schedules the next one forever.
    auto plot = settledPlot();
    auto tracer = plot->add<QCPItemTracer>();
    tracer->follow(plot->graph(0));
    tracer->setKey(5);
    waitUntilSettled(*plot);

    int replots = 0;
    QObject::connect(plot.get(), &QCustomPlot::afterReplot, [&replots]() { ++replots; });
    QTest::qWait(200);
    QCOMPARE(replots, 0);
    QVERIFY(!plot->isReplotQueued());
}

namespace
{
//! A text that counts its recordings: an everyFrame one is rebuilt once per frame.
class CountingText : public QCPItemText
{
public:
    using QCPItemText::QCPItemText;
    using QCPItemText::draw;

    void draw(QCPDrawContext& context) const override
    {
        ++draws;
        QCPItemText::draw(context);
    }

    mutable int draws = 0;
};
} // namespace

void TestRepaint::layerReplotStartsAFrameForEveryFrameRecordings()
{
    // A crosshair overlay: a label anchored to a tracer's position. The anchor hands the label its
    // pixels, so its recording is rebuilt every frame instead of following the transform. A layer's
    // own replot must start a frame like QCustomPlot::replot() does, or the label keeps the pixels
    // of the ranges it recorded.
    auto plot = settledPlot();
    auto tracer = plot->add<QCPItemTracer>();
    tracer->follow(plot->graph(0));
    tracer->setInterpolating(true); // the marker follows a key between the graph's two samples
    tracer->setKey(5.0);
    auto label = plot->add<CountingText>();
    label->setText(QStringLiteral("W"));
    label->setColor(Qt::blue);
    QFont font = label->font();
    font.setPointSize(22);
    label->setFont(font);
    label->setPositionAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    // Anchored on one screen axis only: the other one stays in plot coordinates, and that
    // combination records the anchor's pixels, so the label's drawing is rebuilt every frame.
    label->position->set(QCP::Data { 5, 0 });
    label->position->setTypeY(QCPItemPosition::ptAbsolute);
    label->position->setParentAnchorY(tracer->position);
    plot->replot();
    waitUntilSettled(*plot);

    QCPLayer* overlay = plot->layer(QStringLiteral("annotations"));
    QVERIFY(overlay);
    QCOMPARE(overlay->mode(), QCPLayer::lmBuffered);

    const auto labelInk = [](const QImage& image)
    {
        QRect box;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
            {
                const QColor c = image.pixelColor(x, y);
                if (c.blue() > 150 && c.red() < 100 && c.green() < 100)
                    box = box.isNull() ? QRect(x, y, 1, 1) : box.united(QRect(x, y, 1, 1));
            }
        return box;
    };
    const QRect before = labelInk(screenOf(plot.get()));
    const int recorded = label->draws;
    QVERIFY2(!before.isNull(), "the label must be inked before the ranges change");
    QVERIFY2(recorded > 0, "the label must have recorded a drawing");
    QVERIFY2(qAbs(before.left() - plot->xAxis->coordToPixel(5.0)) <= 3.0,
             "the label must sit at the plot-coordinate key it was placed at");

    // A range change dirties the layers without invalidating their buffers: the layer's own
    // replot is the frame the label has to be rebuilt in.
    plot->xAxis->setRange(0, 20);
    QVERIFY2(!plot->hasInvalidatedPaintBuffers(),
             "a range change must leave the layer's own replot allowed");
    overlay->replot();

    const QRect after = labelInk(screenOf(plot.get()));
    const double expected = plot->xAxis->coordToPixel(5.0);
    QVERIFY2(qAbs(after.left() - expected) <= 3.0,
             qPrintable(QStringLiteral("the label starts at x %1, the tracer's key is at x %2 "
                                       "(it was at x %3, draws %4 then %5)")
                            .arg(after.left())
                            .arg(expected)
                            .arg(before.left())
                            .arg(recorded)
                            .arg(label->draws)));
    QVERIFY2(label->draws > recorded,
             "the layer's own replot must start a frame: an everyFrame recording is rebuilt in it");
}

void TestRepaint::secondLegendRowFollowsRename()
{
    // The default legend lives in an axis rect's inset layout: the rename walk has to descend
    // through axis rects, not just through QCPLayout children.
    auto plot = settledPlot();
    QVERIFY(plot->addLayer(QStringLiteral("legend2")));
    auto* legend = new QCPLegend();
    QVERIFY(plot->axisRect()->insetLayout()->addElement(std::unique_ptr<QCPLegend>(legend), Qt::AlignTop | Qt::AlignRight));
    // Only now does the legend know its plot, which setLayer() needs.
    legend->setLayer(QStringLiteral("legend2"));
    plot->graph(0)->addToLegend(QCPHandle<QCPLegend>(legend));
    QVERIFY(legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(plot->graph(0))));
    waitUntilSettled(*plot);
    waitUntilSettled(*plot);
    QCPPlottableLegendItem* row = legend->itemWithPlottable(plot->graph(0));
    QVERIFY(row);
    QVERIFY(!legend->outerRect().isEmpty());

    QCPLayer* layer = plot->layer(QStringLiteral("legend2"));
    QVERIFY(layer);
    QVERIFY2(!layer->dirtiedAfterDraw(), "a settled legend layer must not be dirty");

    plot->graph(0)->setName(QStringLiteral("renamed"));
    QCOMPARE(row->plottable()->name(), QStringLiteral("renamed"));
    QVERIFY2(layer->dirtiedAfterDraw(), "the rename did not mark the legend row");
}

QImage TestRepaint::screenOf(QCustomPlot* plot)
{
    if (plot->mRhi)
        return plot->grabFramebuffer();
    QImage image(plot->viewport().size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QCPPainter painter(&image);
    for (const auto& buffer : plot->mPaintBuffers)
        buffer->draw(&painter);
    painter.end();
    return image;
}

namespace
{
struct ColorMapDataCase
{
    const char* name;
    std::function<void(QCPColorMapData&)> change;
};

const QVector<ColorMapDataCase>& colorMapDataCases()
{
    static const QVector<ColorMapDataCase> cases {
        { "setCell", [](QCPColorMapData& data) { data.setCell(QCP::CellIndex { 5, 4 }, 1.0); } },
        { "setSize", [](QCPColorMapData& data) { data.setSize(QCP::GridSize { 12, 9 }); } },
        { "setRange",
          [](QCPColorMapData& data) { data.setRange(QCP::Extent { QCPRange(1, 3), QCPRange(2, 4) }); } },
        { "fill", [](QCPColorMapData& data) { data.fill(0.5); } },
    };
    return cases;
}
} // namespace

void TestRepaint::colorMapDataSettersRepaint_data()
{
    QTest::addColumn<QString>("setter");
    for (const auto& colorMapCase : colorMapDataCases())
        QTest::newRow(colorMapCase.name) << QString::fromLatin1(colorMapCase.name);
}

void TestRepaint::colorMapDataSettersRepaint()
{
    QFETCH(QString, setter);
    auto plot = settledPlot();
    auto map = plot->add<QCPColorMap>();
    map->data()->setSize(QCP::GridSize { 10, 8 });
    map->data()->setRange(QCP::Extent { QCPRange(0, 10), QCPRange(0, 10) });
    map->setDataRange(QCPRange(0, 1));
    waitUntilDrawn(*plot, *map);
    QVERIFY(!plot->isReplotQueued());

    const auto found = std::find_if(colorMapDataCases().cbegin(), colorMapDataCases().cend(),
                                    [&](const ColorMapDataCase& colorMapCase)
                                    { return setter == QLatin1String(colorMapCase.name); });
    QVERIFY(found != colorMapDataCases().cend());
    found->change(*map->data().get());
    QVERIFY2(plot->isReplotQueued(), qPrintable(setter + " scheduled no repaint"));
}

void TestRepaint::colorMapDataPixelFollowsSetCell()
{
    auto plot = settledPlot();
    auto map = plot->add<QCPColorMap>();
    map->data()->setSize(QCP::GridSize { 10, 8 });
    map->data()->setRange(QCP::Extent { QCPRange(0, 10), QCPRange(0, 10) });
    map->setDataRange(QCPRange(0, 1));
    for (int key = 0; key < 10; ++key)
        for (int value = 0; value < 8; ++value)
            map->data()->setCell(QCP::CellIndex { key, value }, 0.0);
    waitUntilDrawn(*plot, *map);
    const QImage before = screenOf(plot.get());

    map->data()->setCell(QCP::CellIndex { 5, 4 }, 1.0);
    waitUntilDrawn(*plot, *map);
    QVERIFY(before != screenOf(plot.get()));
}

namespace
{
// The mean x of the blue pixels: where a vertical blue line was drawn, or -1 if none was.
double blueColumn(const QImage& image)
{
    double sum = 0;
    int count = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor c = image.pixelColor(x, y);
            if (c.blue() > 200 && c.red() < 80 && c.green() < 80)
            {
                sum += x;
                ++count;
            }
        }
    return count ? sum / count : -1;
}
} // namespace

void TestRepaint::itemOnOwnLayerFollowsRangeChange()
{
    // An item on a layer that holds no plottable: a zoom and a pan must redraw it at its new
    // pixels.
    QCustomPlot plot;
    plot.resize(400, 300);
    QVERIFY(plot.addLayer("items"));
    auto line = plot.add<QCPItemLine>();
    line->setLayer("items");
    line->setPen(QPen(kBlue, 3));
    line->start->set(QCP::Data { 5, 0 });
    line->end->set(QCP::Data { 5, 10 });
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.replot();
    waitUntilSettled(plot);
    QVERIFY(qAbs(blueColumn(screenOf(&plot)) - plot.xAxis->coordToPixel(5)) <= 2);

    plot.xAxis->setRange(0, 20); // a zoom
    waitUntilSettled(plot);
    QVERIFY2(qAbs(blueColumn(screenOf(&plot)) - plot.xAxis->coordToPixel(5)) <= 2,
             qPrintable(QStringLiteral("zoom: drawn at %1, expected %2")
                            .arg(blueColumn(screenOf(&plot)))
                            .arg(plot.xAxis->coordToPixel(5))));

    plot.xAxis->setRange(2, 22); // a pan
    waitUntilSettled(plot);
    QVERIFY2(qAbs(blueColumn(screenOf(&plot)) - plot.xAxis->coordToPixel(5)) <= 2,
             qPrintable(QStringLiteral("pan: drawn at %1, expected %2")
                            .arg(blueColumn(screenOf(&plot)))
                            .arg(plot.xAxis->coordToPixel(5))));
}

void TestRepaint::anchoredChildOnOtherLayerFollowsRange()
{
    // A position that follows an anchor of another item moves when that item's axis moves, so the
    // follower's layer has to be marked too, or it keeps last frame's pixels.
    QCustomPlot plot;
    plot.resize(400, 300);
    QCP_CHECK(plot.addLayer(QStringLiteral("labels")), "the plot cannot make the labels layer");
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.xAxis2->setRange(100, 200);
    plot.yAxis2->setRange(0, 10);
    auto parent = plot.add<QCPItemLine>();
    parent->start->setAxes(plot.xAxis2, plot.yAxis2);
    parent->end->setAxes(plot.xAxis2, plot.yAxis2);
    parent->start->set(QCP::Data { 120, 2 });
    parent->end->set(QCP::Data { 120, 8 });
    auto child = plot.add<QCPItemText>();
    child->setLayer(QStringLiteral("labels"));
    child->position->setParentAnchor(parent->end);
    child->setText(QStringLiteral("follower"));
    plot.replot();
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    QCPLayer* labels = plot.layer(QStringLiteral("labels"));
    QCPLayer* parentLayer = parent->layer();
    QVERIFY(labels && parentLayer);
    QVERIFY2(!labels->dirtiedAfterDraw(), "a settled labels layer must not be dirty");
    QVERIFY2(!parentLayer->dirtiedAfterDraw(), "a settled parent layer must not be dirty");

    plot.xAxis2->setRange(150, 250); // moves the parent, and with it the follower
    QVERIFY2(parentLayer->dirtiedAfterDraw(), "the parent's layer was not marked");
    QVERIFY2(labels->dirtiedAfterDraw(), "the layer of the anchored follower was not marked");
}

namespace
{
// A line on the main layer and a text on "labels" whose position follows the line's end.
struct AnchoredPair
{
    QCPItemLine* parent;
    QCPLayer* labels;
};

AnchoredPair makeAnchoredPair(QCustomPlot& plot)
{
    plot.resize(400, 300);
    QCP_CHECK(plot.addLayer(QStringLiteral("labels")), "the plot cannot make the labels layer");
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.xAxis2->setRange(100, 200);
    plot.yAxis2->setRange(0, 10);
    auto parent = plot.add<QCPItemLine>();
    parent->start->set(QCP::Data { 2, 2 });
    parent->end->set(QCP::Data { 2, 8 });
    auto child = plot.add<QCPItemText>();
    child->setLayer(QStringLiteral("labels"));
    child->position->setParentAnchor(parent->end);
    child->setText(QStringLiteral("follower"));
    return { parent, plot.layer(QStringLiteral("labels")) };
}
} // namespace

void TestRepaint::movedParentRepaintsAnchoredChild()
{
    QCustomPlot plot;
    const AnchoredPair pair = makeAnchoredPair(plot);
    plot.replot();
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    QVERIFY2(!pair.labels->dirtiedAfterDraw(), "a settled labels layer must not be dirty");

    pair.parent->end->set(QCP::Data { 5, 8 }); // the follower moves with it
    QVERIFY2(pair.labels->dirtiedAfterDraw(), "the layer of the anchored follower was not marked");
}

void TestRepaint::parentOnNewAxesStillMovesAnchoredChild()
{
    QCustomPlot plot;
    const AnchoredPair pair = makeAnchoredPair(plot);
    plot.replot();
    waitUntilSettled(plot);
    plot.yAxis->setRange(0, 11); // the labels layer now knows the axes its follower uses
    plot.replot();
    waitUntilSettled(plot);

    pair.parent->start->setAxes(plot.xAxis2, plot.yAxis2);
    pair.parent->end->setAxes(plot.xAxis2, plot.yAxis2);
    plot.replot();
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    QVERIFY2(!pair.labels->dirtiedAfterDraw(), "a settled labels layer must not be dirty");

    plot.xAxis2->setRange(150, 250); // moves the parent, and with it the follower
    QVERIFY2(pair.labels->dirtiedAfterDraw(),
             "the follower's layer missed the axes its parent moved to");
}

void TestRepaint::rangeChangeMarksOnlyLayersUsingTheAxis()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QVERIFY(plot.addLayer(QStringLiteral("a")));
    QVERIFY(plot.addLayer(QStringLiteral("b")));
    for (QCPAxis* axis : { plot.xAxis, plot.yAxis, plot.xAxis2, plot.yAxis2 })
        axis->setRange(0, 10);
    auto onFirst = plot.add<QCPItemLine>();
    onFirst->setLayer(QStringLiteral("a"));
    onFirst->start->set(QCP::Data { 1, 1 });
    onFirst->end->set(QCP::Data { 2, 2 });
    auto onSecond = plot.add<QCPItemLine>();
    onSecond->setLayer(QStringLiteral("b"));
    onSecond->start->setAxes(plot.xAxis2, plot.yAxis2);
    onSecond->end->setAxes(plot.xAxis2, plot.yAxis2);
    onSecond->start->set(QCP::Data { 1, 1 });
    onSecond->end->set(QCP::Data { 2, 2 });
    plot.replot();
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    QCPLayer* a = plot.layer(QStringLiteral("a"));
    QCPLayer* b = plot.layer(QStringLiteral("b"));
    QVERIFY(a && b);
    QVERIFY2(!a->dirtiedAfterDraw() && !b->dirtiedAfterDraw(), "both item layers are settled");

    plot.xAxis2->setRange(2, 12);
    QVERIFY2(b->dirtiedAfterDraw(), "the layer whose item uses xAxis2 was not marked");
    QVERIFY2(!a->dirtiedAfterDraw(), "the layer on the untouched axis was marked");
}

void TestRepaint::setAxesMovesTheLayerToTheNewAxis()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QVERIFY(plot.addLayer(QStringLiteral("b")));
    for (QCPAxis* axis : { plot.xAxis, plot.yAxis, plot.xAxis2, plot.yAxis2 })
        axis->setRange(0, 10);
    auto line = plot.add<QCPItemLine>();
    line->setLayer(QStringLiteral("b"));
    line->start->set(QCP::Data { 1, 1 });
    line->end->set(QCP::Data { 2, 2 });
    plot.replot();
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    QCPLayer* b = plot.layer(QStringLiteral("b"));
    QVERIFY(b);
    QVERIFY2(!b->dirtiedAfterDraw(), "a settled item layer must not be dirty");

    line->start->setAxes(plot.xAxis2, plot.yAxis2);
    line->end->setAxes(plot.xAxis2, plot.yAxis2);
    waitUntilSettled(plot);
    waitUntilSettled(plot);

    plot.xAxis2->setRange(3, 13);
    QVERIFY2(b->dirtiedAfterDraw(), "the layer did not follow its item onto xAxis2");
}

void TestRepaint::itemTakenAndAddedKeepsAxes()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QVERIFY(plot.addLayer(QStringLiteral("b")));
    for (QCPAxis* axis : { plot.xAxis, plot.yAxis, plot.xAxis2, plot.yAxis2 })
        axis->setRange(0, 10);
    auto line = plot.add<QCPItemLine>();
    line->start->setAxes(plot.xAxis2, plot.yAxis2);
    line->end->setAxes(plot.xAxis2, plot.yAxis2);
    line->start->set(QCP::Data { 1, 1 });
    line->end->set(QCP::Data { 2, 2 });
    plot.replot();
    waitUntilSettled(plot);
    waitUntilSettled(plot);

    QCPItem* item = line;
    auto handle = qcp::makeHandle<QCPHandle<QCPItem>>(item);
    auto taken = plot.take(handle);
    QVERIFY(taken);
    auto added = plot.add(std::move(taken));
    QVERIFY(added);
    added.get()->setLayer(QStringLiteral("b"));
    // adopt() puts a re-added item back on the plot's default axes, as for a new item.
    auto* readded = qobject_cast<QCPItemLine*>(added.get());
    QVERIFY(readded);
    readded->start->setAxes(plot.xAxis2, plot.yAxis2);
    readded->end->setAxes(plot.xAxis2, plot.yAxis2);
    plot.replot();
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    QCPLayer* b = plot.layer(QStringLiteral("b"));
    QVERIFY(b);
    QVERIFY2(!b->dirtiedAfterDraw(), "a settled item layer must not be dirty");

    plot.xAxis2->setRange(4, 14);
    QVERIFY2(b->dirtiedAfterDraw(), "a taken and re-added item left its layer without axes");
}

namespace
{
//! An item that only says what it draws, in data: it has no position to read an axis from.
class DataBox : public QCPItem
{
public:
    void draw(QCPDrawContext& context) const override
    {
        context.rect(QCP::Data { 2, 2 }, QCP::Data { 4, 4 }, QPen(Qt::black));
    }
};

QCPHandle<QCPItem> itemWithoutPositions(const QString& kind, QCPAxisRect& rect)
{
    if (kind == QLatin1String("own draw"))
        return rect.add<DataBox>();
    if (kind == QLatin1String("crosshair"))
        return rect.crosshair();
    const auto inset = rect.addInset(QCP::AxisRatio { 0.5, 0.05 }, QCP::AxisRatio { 0.95, 0.5 });
    return rect.zoomIndicator(inset);
}

//! The layer of \a item, its own and painted: only what \a item follows may mark it.
QCPLayer* settledLayerOf(QCustomPlot& plot, const QCPHandle<QCPItem>& item)
{
    if (!plot.layer(QStringLiteral("own")))
        plot.addLayer(QStringLiteral("own"));
    if (!item)
        return nullptr;
    item->setLayer(QStringLiteral("own"));
    plot.replot();
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    return plot.layer(QStringLiteral("own")).get();
}
}

void TestRepaint::itemWithoutPositionsFollowsItsRect_data()
{
    QTest::addColumn<QString>("kind");
    for (const char* kind : { "own draw", "crosshair", "zoom indicator" })
        QTest::newRow(kind) << QString::fromLatin1(kind);
}

void TestRepaint::itemWithoutPositionsFollowsItsRect()
{
    QFETCH(QString, kind);
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPLayer* layer = settledLayerOf(plot, itemWithoutPositions(kind, *plot.axisRect()));
    QVERIFY(layer && !layer->dirtiedAfterDraw());

    plot.xAxis->setRange(1, 6);
    QVERIFY2(layer->dirtiedAfterDraw(), "a pan along x left the item where it was");
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    QVERIFY(!layer->dirtiedAfterDraw());
    plot.yAxis->setRange(1, 6);
    QVERIFY2(layer->dirtiedAfterDraw(), "a pan along y left the item where it was");
}

void TestRepaint::itemWithoutPositionsFollowsItsDisc()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)));
    const auto item = plot.add<DataBox>();
    item->setClipArea(QCPHandle<QCPArea>(area));
    QCPLayer* layer = settledLayerOf(plot, item);
    QVERIFY(layer && !layer->dirtiedAfterDraw());

    area->radialAxis()->setRange(0, 9);
    QVERIFY2(layer->dirtiedAfterDraw(), "a radial pan left the item where it was");
}

void TestRepaint::itemWithoutPositionsFollowsItsNewRect()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.setAxisRectGrid(2, 1);
    const auto first = plot.axisRect(0, 0), second = plot.axisRect(1, 0);
    const auto item = first->add<DataBox>();
    item->setClipAxisRect(second);
    QCPLayer* layer = settledLayerOf(plot, item);
    QVERIFY(layer && !layer->dirtiedAfterDraw());

    first->xAxis()->setRange(1, 6);
    QVERIFY2(!layer->dirtiedAfterDraw(), "the rect the item left still repaints it");
    second->xAxis()->setRange(1, 6);
    QVERIFY2(layer->dirtiedAfterDraw(), "the item does not follow the rect it moved to");
}

void TestRepaint::itemWithoutPositionsFollowsANewAxis()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    const auto rect = plot.axisRect();
    const auto item = rect->add<DataBox>();
    QVERIFY(settledLayerOf(plot, item));
    rect->removeAxis(rect->xAxis());
    const auto axis = rect->addAxis(QCPAxis::atBottom);
    QVERIFY(axis);
    QCPLayer* layer = settledLayerOf(plot, item);
    QVERIFY(layer && !layer->dirtiedAfterDraw());

    axis->setRange(1, 6);
    QVERIFY2(layer->dirtiedAfterDraw(), "the item does not follow the axis that replaced its first one");
}

void TestRepaint::antialiasingFlagsRepaintEveryLayer()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QCPLayer* layer = settledLayerOf(plot, plot.axisRect()->add<DataBox>());
    QVERIFY(layer && !layer->dirtiedAfterDraw());
    plot.setNotAntialiasedElements(QCP::aeAll);
    QVERIFY(layer->dirtiedAfterDraw());
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    plot.setNotAntialiasedElements(QCP::aeAll); // no change
    QVERIFY(!layer->dirtiedAfterDraw());
    plot.setNotAntialiasedElements(QCP::aeNone);
    QVERIFY(layer->dirtiedAfterDraw());
}

void TestRepaint::anInsetsGridFollowsItsRange()
{
    // An inset paints its grid itself, on its own background layer, also where the GPU draws the others.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto inset = plot.axisRect()->addInset(QCP::AxisRatio { 0.4, 0.1 }, QCP::AxisRatio { 0.9, 0.6 });
    inset->xAxis()->setRange(0, 10);
    plot.show();
    QVERIFY(QTest::qWaitForWindowExposed(&plot));
    plot.replot();
    waitUntilSettled(plot);
    waitUntilSettled(plot);
    QCPLayer* const layer = inset->xAxis()->grid()->layer();
    QVERIFY(layer && !layer->dirtiedAfterDraw());
    inset->xAxis()->setRange(1.3, 11.3);
    QVERIFY2(layer->dirtiedAfterDraw(), "the inset's grid stays at the old range");
}

void TestRepaint::aDragLeavesNoLayerJagged()
{
    // The item is drawn again during the drag, without antialiasing, and hangs from no axis: after
    // the release nothing but the antialiasing says it has to be drawn once more.
    QCustomPlot plot;
    plot.resize(400, 300);
    const auto item = plot.add<QCPItemEllipse>();
    item->topLeft->set(QCP::Pixels { 120, 80 });
    item->bottomRight->set(QCP::Pixels { 260, 190 });
    QCPLayer* layer = settledLayerOf(plot, item);
    QVERIFY(layer);
    const QImage before = screenOf(&plot);
    const QPoint from(200, 150);
    QTest::mousePress(&plot, Qt::LeftButton, { }, from);
    for (int i = 1; i <= 4; ++i)
    {
        QMouseEvent move(QEvent::MouseMove, from + QPoint(10 * i, 0), plot.mapToGlobal(from + QPoint(10 * i, 0)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&plot, &move);
        item->update();
        waitUntilSettled(plot);
    }
    QTest::mouseRelease(&plot, Qt::LeftButton, { }, from + QPoint(40, 0));
    waitUntilSettled(plot);
    plot.xAxis->setRange(0, 5);
    plot.yAxis->setRange(0, 5);
    waitUntilSettled(plot);
    QCOMPARE(screenOf(&plot), before);
}

namespace
{
class CountingLine : public QCPItemLine
{
public:
    using QCPItemLine::QCPItemLine;

    double selectTest(const QPointF& pos, bool onlySelectable,
                      QVariant* details = nullptr) const override
    {
        ++mSelectCalls;
        return QCPItemLine::selectTest(pos, onlySelectable, details);
    }

    mutable int mSelectCalls = 0;
};

// An item that deliberately does not override pixelBounds(): it must never be culled.
class PlainItem : public QCPItem
{
public:
    PlainItem() : QCPItem()
    {
        // A recording needs the axes: they come from a position, even one this item never reads.
        mAnchor = createPosition(QStringLiteral("anchor"));
    }

    void draw(QCPDrawContext& context) const override
    {
        ++mDrawCalls;
        const auto at = [this](double dx, double dy)
        { return QCP::Pixels { mCentre.x() + dx, mCentre.y() + dy }; };
        const QPen pen(Qt::darkMagenta, 2);
        context.polyline(std::array<QCP::Position, 2> { at(-4, 0), at(4, 0) }, pen);
        context.polyline(std::array<QCP::Position, 2> { at(0, -4), at(0, 4) }, pen);
    }

    double selectTest(const QPointF& pos, bool onlySelectable, QVariant*) const override
    {
        ++mSelectCalls;
        Q_UNUSED(onlySelectable)
        return QCPVector2D(pos - mCentre).length();
    }

    QPointF mCentre;
    QCPItemPositionOps mAnchor;
    mutable int mDrawCalls = 0;
    mutable int mSelectCalls = 0;
};

// The item's data extent mapped to pixels: exactly what the old pixelBounds() returned.
QRectF extentPixelRect(const QCPItemExtent& extent)
{
    const QPointF a(extent.keyAxis->coordToPixel(extent.box.keyLower),
                    extent.valueAxis->coordToPixel(extent.box.valueLower));
    const QPointF b(extent.keyAxis->coordToPixel(extent.box.keyUpper),
                    extent.valueAxis->coordToPixel(extent.box.valueUpper));
    const double pad = extent.pixelPad;
    return QRectF(a, b).normalized().adjusted(-pad, -pad, pad, pad);
}

QCPItem* makeBoundedItem(const QString& kind, QCustomPlot* plot)
{
    if (kind == QLatin1String("line"))
    {
        auto item = plot->add<QCPItemLine>();
        item->setPen(QPen(Qt::darkRed, 6));
        item->setHead(QCPLineEnding(QCPLineEnding::esSpikeArrow,QCP::PixelLength { 14 },QCP::PixelLength { 9 }));
        item->setTail(QCPLineEnding(QCPLineEnding::esDisc,QCP::PixelLength { 12 }));
        item->start->set(QCP::Data { 2, 2 });
        item->end->set(QCP::Data { 8, 7 });
        return item.get();
    }
    if (kind == QLatin1String("rect"))
    {
        auto item = plot->add<QCPItemRect>();
        item->setPen(QPen(Qt::darkRed, 6));
        item->topLeft->set(QCP::Data { 2, 2 });
        item->bottomRight->set(QCP::Data { 8, 7 });
        return item.get();
    }
    if (kind == QLatin1String("ellipse"))
    {
        auto item = plot->add<QCPItemEllipse>();
        item->setPen(QPen(Qt::darkRed, 6));
        item->topLeft->set(QCP::Data { 2, 2 });
        item->bottomRight->set(QCP::Data { 8, 7 });
        return item.get();
    }
    if (kind == QLatin1String("curve"))
    {
        auto item = plot->add<QCPItemCurve>();
        item->setPen(QPen(Qt::darkRed, 5));
        item->setHead(QCPLineEnding(QCPLineEnding::esSpikeArrow,QCP::PixelLength { 14 },QCP::PixelLength { 9 }));
        item->start->set(QCP::Data { 2, 2 });
        item->startDir->set(QCP::Data { 7, 9 });
        item->endDir->set(QCP::Data { 3, 9 });
        item->end->set(QCP::Data { 8, 3 });
        return item.get();
    }
    if (kind == QLatin1String("bracket"))
    {
        auto item = plot->add<QCPItemBracket>();
        item->setPen(QPen(Qt::darkRed, 5));
        item->setLength(QCP::PixelLength { 90 });
        item->left->set(QCP::Data { 2, 5 });
        item->right->set(QCP::Data { 8, 5 });
        return item.get();
    }
    return nullptr;
}
} // namespace

void TestRepaint::itemExtentContainsDrawing_data()
{
    QTest::addColumn<QString>("item");
    QTest::newRow("line") << QStringLiteral("line");
    QTest::newRow("rect") << QStringLiteral("rect");
    QTest::newRow("ellipse") << QStringLiteral("ellipse");
    QTest::newRow("curve") << QStringLiteral("curve");
    QTest::newRow("bracket") << QStringLiteral("bracket");
}

void TestRepaint::itemExtentContainsDrawing()
{
    QFETCH(QString, item);
    auto plot = settledPlot();
    QCPItem* subject = makeBoundedItem(item, plot.get());
    QVERIFY(subject);

    // Returns the number of painted pixels, or -1 with a message when one is outside the bounds.
    int paintedPixels = 0;
    QString mistake;
    const auto paintedOutside = [&](const QImage& drawn, const QImage& hidden, const QRectF& bounds)
    {
        paintedPixels = 0;
        for (int y = 0; y < drawn.height(); ++y)
        {
            for (int x = 0; x < drawn.width(); ++x)
            {
                if (drawn.pixel(x, y) == hidden.pixel(x, y))
                    continue;
                ++paintedPixels;
                if (!bounds.contains(QPointF(x + 0.5, y + 0.5)))
                    mistake = QStringLiteral("%1: pixel %2,%3 is painted outside %4,%5 %6x%7")
                                  .arg(item)
                                  .arg(x)
                                  .arg(y)
                                  .arg(bounds.x())
                                  .arg(bounds.y())
                                  .arg(bounds.width())
                                  .arg(bounds.height());
            }
        }
        return paintedPixels;
    };

    waitUntilSettled(*plot);
    const std::optional<QCPItemExtent> extent = static_cast<const QCPItem*>(subject)->indexExtent();
    QVERIFY2(extent.has_value(), "the item reports no data extent");
    const QRectF bounds = extentPixelRect(*extent);
    const QImage painted = screenOf(plot.get());
    subject->setVisible(false);
    waitUntilSettled(*plot);
    const QImage hidden = screenOf(plot.get());
    QVERIFY2(paintedOutside(painted, hidden, bounds) > 0, "the item painted nothing");
    QVERIFY2(mistake.isEmpty(), qPrintable(mistake));

    // A selected item draws with its selected pen, which may be much wider.
    const QPen wideSelected(Qt::darkBlue, 13);
    if (auto* line = qobject_cast<QCPItemLine*>(subject))
        line->setSelectedPen(wideSelected);
    else if (auto* rect = qobject_cast<QCPItemRect*>(subject))
        rect->setSelectedPen(wideSelected);
    else if (auto* ellipse = qobject_cast<QCPItemEllipse*>(subject))
        ellipse->setSelectedPen(wideSelected);
    else if (auto* curve = qobject_cast<QCPItemCurve*>(subject))
        curve->setSelectedPen(wideSelected);
    else if (auto* bracket = qobject_cast<QCPItemBracket*>(subject))
        bracket->setSelectedPen(wideSelected);
    subject->setVisible(true);
    subject->setSelected(true);
    waitUntilSettled(*plot);
    const std::optional<QCPItemExtent> selectedExtent = static_cast<const QCPItem*>(subject)->indexExtent();
    QVERIFY2(selectedExtent.has_value(), "the selected item reports no data extent");
    const QRectF selectedBounds = extentPixelRect(*selectedExtent);
    const QImage selected = screenOf(plot.get());
    subject->setVisible(false);
    waitUntilSettled(*plot);
    const QImage selectedHidden = screenOf(plot.get());
    mistake.clear();
    QVERIFY2(paintedOutside(selected, selectedHidden, selectedBounds) > 0,
             "the selected item painted nothing");
    QVERIFY2(mistake.isEmpty(), qPrintable(mistake));
}

void TestRepaint::itemScrolledIntoViewIsDrawn()
{
    auto plot = settledPlot();
    auto line = plot->add<QCPItemLine>();
    line->setPen(QPen(Qt::darkGreen, 5));
    line->start->set(QCP::Data { 100, 2 });
    line->end->set(QCP::Data { 100, 8 });
    waitUntilSettled(*plot);
    QCOMPARE(pixelsOfColor(screenOf(plot.get()), Qt::darkGreen), 0);
    plot->xAxis->setRange(95, 105);
    waitUntilSettled(*plot);
    QVERIFY2(pixelsOfColor(screenOf(plot.get()), Qt::darkGreen) > 0,
             "the item stayed culled after the range brought it into view");
}

void TestRepaint::culledItemIsNotHitTested()
{
    auto plot = settledPlot();
    auto near = plot->add<CountingLine>();
    near->start->set(QCP::Data { 4, 4 });
    near->end->set(QCP::Data { 6, 6 });
    auto far = plot->add<CountingLine>();
    far->start->set(QCP::Data { 1000, 4 });
    far->end->set(QCP::Data { 1000, 6 });
    waitUntilSettled(*plot);

    const QPointF pos(plot->xAxis->coordToPixel(5), plot->yAxis->coordToPixel(5));
    const QList<QCPLayerable*> hits = plot->layerableListAt(pos, true);
    QVERIFY(hits.contains(near));
    QCOMPARE(far->mSelectCalls, 0);
}

void TestRepaint::takenItemUsesNoBoundsOfItsOldPlot()
{
    // Each plot counts its paint generations from zero, so the stamp an item got in one plot can
    // equal another plot's generation. Every offset is tried: the first draw in the new plot must
    // not be needed for the hit test to use the item's new place.
    for (int offset = 0; offset < 60; ++offset)
    {
        auto from = settledPlot();
        auto to = settledPlot();
        to->xAxis->setRange(0, 100);
        waitUntilSettled(*to);
        auto line = from->add<QCPItemLine>();
        line->start->set(QCP::Data { 5, 4 });
        line->end->set(QCP::Data { 5, 6 });
        for (int i = 0; i < 30; ++i) // the old stamp ends above the new plot's generation
            from->layer(QStringLiteral("main"))->markDirty();
        waitUntilSettled(*from); // cached bounds: the middle of the old plot
        std::unique_ptr<QCPItemLine> taken = from->take(line);
        QVERIFY(taken);
        for (int i = 0; i < offset; ++i)
            to->layer(QStringLiteral("main"))->markDirty();
        auto* moved = to->add(std::move(taken)).get();
        moved->start->set(QCP::Data { 5, 4 });
        moved->end->set(QCP::Data { 5, 6 });
        const QPointF pos(to->xAxis->coordToPixel(5), to->yAxis->coordToPixel(5));
        QVERIFY2(
            to->layerableListAt(pos, true).contains(moved),
            qPrintable(QStringLiteral("offset %1: culled by its old plot's bounds").arg(offset)));
    }
}

void TestRepaint::staleBoundsFallBack()
{
    auto plot = settledPlot();
    auto far = plot->add<CountingLine>();
    far->start->set(QCP::Data { 1000, 4 });
    far->end->set(QCP::Data { 1000, 6 });
    waitUntilSettled(*plot); // its cached bounds now say "far outside"

    const QPointF pos(plot->xAxis->coordToPixel(5), plot->yAxis->coordToPixel(5));
    far->start->set(QCP::Data { 4, 4 }); // moved under the cursor, no replot in between
    far->end->set(QCP::Data { 6, 6 });
    QVERIFY2(plot->layerableListAt(pos, true).contains(far),
             "a moved item was culled by bounds from before the move");

    // Same through a range change: the item enters the view without a replot.
    auto plot2 = settledPlot();
    auto line = plot2->add<CountingLine>();
    line->start->set(QCP::Data { 100, 4 });
    line->end->set(QCP::Data { 100, 6 });
    waitUntilSettled(*plot2);
    plot2->xAxis->setRange(95, 105);
    QVERIFY2(plot2->layerableListAt(pos, true).contains(line),
             "an item scrolled into view was culled by bounds from before the range change");
}

void TestRepaint::exportUsesTheIndex()
{
    auto plot = settledPlot();
    auto line = plot->add<QCPItemLine>();
    line->setPen(QPen(Qt::darkRed, 5));
    line->start->set(QCP::Data { 3, 5 });
    line->end->set(QCP::Data { 7, 5 });
    waitUntilSettled(*plot);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(plot->savePng(dir.filePath(QStringLiteral("export.png")), QCPExportOptions { .size = QSize(800, 600), .scale = 2.0 }));

    // The export leaves its own layout in place until the next screen frame (pre-existing), so the
    // screen redraws once before the user can click: the export must not have poisoned the cache.
    plot->replot();
    waitUntilSettled(*plot);
    const QPointF onItem(plot->xAxis->coordToPixel(5), plot->yAxis->coordToPixel(5));
    const QPointF elsewhere(plot->xAxis->coordToPixel(9), plot->yAxis->coordToPixel(9));

    QVERIFY2(plot->layerableListAt(onItem, true).contains(line.get()),
             "an export at another size culled the item on the screen");
    QVERIFY(!plot->layerableListAt(elsewhere, true).contains(line.get()));
}

void TestRepaint::positionFollowingItsOwnItemDoesNotRecurse()
{
    auto plot = settledPlot();
    auto line = plot->add<QCPItemLine>();
    line->start->set(QCP::Data { 1, 2 });
    line->end->set(QCP::Data { 3, 4 });
    // A position may follow another position of its own item: the marking walk has to terminate.
    line->end->setParentAnchor(line->start);
    line->start->set(QCP::Data { 5, 6 });
    plot->replot();
    waitUntilSettled(*plot);
    QCOMPARE(line->end->pixelPosition(), line->start->pixelPosition());
}

void TestRepaint::crossItemAnchorCycleIsRefused()
{
    auto plot = settledPlot();
    auto first = plot->add<QCPItemRect>();
    auto second = plot->add<QCPItemRect>();
    first->topLeft->set(QCP::Data { 1, 2 });
    first->bottomRight->set(QCP::Data { 3, 4 });
    second->topLeft->set(QCP::Data { 5, 6 });
    second->bottomRight->set(QCP::Data { 7, 8 });
    first->topLeft->setParentAnchor(second->bottom);
    // second's bottom anchor is computed from second's positions, first's bottom from first's: each
    // following the other is a cycle, and pixelPosition() would recurse until the stack runs out.
    test_misuse::calls.clear();
    const auto previous = qcp::setMisuseHandler(test_misuse::record);
    second->topLeft->setParentAnchor(first->bottom);
    qcp::setMisuseHandler(previous);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY(!second->topLeft->parentAnchor().get()); // the cycle was refused
    QVERIFY(std::isfinite(first->topLeft->pixelPosition().x()));
    plot->replot();
    waitUntilSettled(*plot);
}

void TestRepaint::userItemWithoutBoundsIsNeverCulled()
{
    auto plot = settledPlot();
    auto plain = plot->add<PlainItem>();
    plain->mCentre = QPointF(plot->xAxis->coordToPixel(4), plot->yAxis->coordToPixel(4));
    waitUntilSettled(*plot);
    QVERIFY2(plain->mDrawCalls > 0, "the item was never drawn");
    QVERIFY(!static_cast<const QCPItem*>(plain)->indexExtent().has_value());

    QVERIFY(!plot->layerableListAt(plain->mCentre, true).isEmpty());
    QVERIFY2(plain->mSelectCalls > 0, "an item without a data extent was culled from hit testing");
}

void TestRepaint::crossAxisAnchorCycleIsRefused()
{
    // pixelPosition() asks a parent for its whole position, so a cycle may switch axes on the way:
    // a's x follows b, and b's y would follow a.
    QCustomPlot plot;
    plot.resize(400, 300);
    auto a = plot.add<QCPItemLine>();
    auto b = plot.add<QCPItemLine>();
    a->start->setParentAnchorX(b->start);
    test_misuse::calls.clear();
    const auto previous = qcp::setMisuseHandler(test_misuse::record);
    b->start->setParentAnchorY(a->start);
    qcp::setMisuseHandler(previous);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY2(!b->start->parentAnchorY().get(), "a cycle through the other axis was accepted");
    QVERIFY(std::isfinite(a->start->pixelPosition().x()));
    plot.replot();
}

void TestRepaint::layoutDescribesTheScreenAfterAnExport()
{
    // An export at another size lays the plot out at that size. Once it returns, coordinates, axis
    // rects and hit tests must describe the widget again, not the image.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.replot();
    const QRect screenRect = plot.axisRect()->rect();
    const double screenX = plot.xAxis->coordToPixel(5);

    const QPixmap image = plot.toPixmap(QCPExportOptions { .size = QSize(800, 600) });
    QCOMPARE(image.size(), QSize(800, 600));
    QCOMPARE(plot.axisRect()->rect(), screenRect);
    QCOMPARE(plot.xAxis->coordToPixel(5), screenX);

    QCPPainter painter;
    QPixmap target(900, 700);
    QVERIFY(painter.begin(&target));
    plot.toPainter(&painter, 900, 700);
    painter.end();
    QCOMPARE(plot.axisRect()->rect(), screenRect);
}

void TestRepaint::itemsDefaultToAnnotations()
{
    // Items are annotations: they belong above the data whatever the current layer is, so a label
    // is not hidden by a GPU line drawn after it.
    QCustomPlot plot;
    auto text = plot.add<QCPItemText>();
    auto line = plot.add<QCPItemLine>();
    auto span = plot.add<QCPItemSpan>(Qt::Vertical);

    QCPLayer* annotations = plot.layer(QStringLiteral("annotations"));
    QVERIFY(annotations);
    QCOMPARE(annotations->mode(), QCPLayer::lmBuffered);
    QVERIFY(plot.layer(QStringLiteral("main"))->index() < annotations->index());
    QVERIFY(annotations->index() < plot.layer(QStringLiteral("axes"))->index());
    QCOMPARE(text->layer(), annotations);
    QCOMPARE(line->layer(), annotations);
    QCOMPARE(span->layer(), annotations);

    plot.setCurrentLayer(QStringLiteral("grid"));
    QCPGraph* graph = plot.addGraph();
    QCOMPARE(graph->layer(), plot.layer(QStringLiteral("grid")));
    auto other = plot.add<QCPItemText>();
    QCOMPARE(other->layer(), annotations);
}

void TestRepaint::setLayerStillWins()
{
    QCustomPlot plot;
    auto item = plot.add<QCPItemLine>();
    item->setLayer(QStringLiteral("main"));
    QCOMPARE(item->layer(), plot.layer(QStringLiteral("main")));

    // Without the layer, an item falls back to the current layer like any other layerable.
    plot.setCurrentLayer(QStringLiteral("legend"));
    plot.removeLayer(QCPHandle<QCPLayer>(plot.layer(QStringLiteral("annotations"))));
    auto fallback = plot.add<QCPItemLine>();
    QCOMPARE(fallback->layer(), plot.currentLayer());
}

void TestRepaint::hiddenPlotLaysOutAtItsSize()
{
    // Qt sends a hidden widget no resize event until it is shown. The plot must still lay out at
    // the size it was given, or coordToPixel() disagrees with width() and with its own exports.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.replot();
    QCOMPARE(plot.viewport(), QRect(0, 0, 400, 300));
    QVERIFY(plot.axisRect()->outerRect().right() < 400);
    QVERIFY(plot.axisRect()->outerRect().bottom() < 300);
}

namespace
{
// A shown plot that owns a QRhi, or nullptr offscreen: the GPU cases skip there.
QCustomPlot* shownGpuPlot(QWidget& host)
{
    host.resize(400, 300);
    auto* plot = new QCustomPlot(&host);
    plot->setGeometry(0, 0, 400, 300);
    host.show();
    if (!QTest::qWaitForWindowExposed(&host))
        return nullptr;
    return waitForRhi(*plot) ? plot : nullptr;
}

// The columns where the middle row of the plot is inked.
QColor pixelAt(QCustomPlot*, const QImage& image, int x, int y);

QVector<int> inkedColumns(QCustomPlot* plot, const QImage& image)
{
    const double dpr = image.devicePixelRatio(); // a framebuffer is in device pixels, an export not
    const int y = qBound(0, int(plot->yAxis->coordToPixel(0.5) * dpr), image.height() - 1);
    const QRect rect = plot->axisRect()->rect();
    const int first = qBound(0, int(rect.left() * dpr) + 2, image.width() - 1);
    const int last = qBound(0, int(rect.right() * dpr) - 2, image.width() - 1);
    QVector<int> columns;
    for (int x = first; x <= last; ++x)
        if (qGray(image.pixel(x, y)) < 110)
            columns.append(x);
    return columns;
}
} // namespace

void TestRepaint::textAboveGraphLine()
{
    // The text is created first; the graph comes later with a thick solid pen crossing it. Items
    // are annotations, so the text's opaque background stays on top of the GPU line.
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    plot->xAxis->setRange(0, 1);
    plot->yAxis->setRange(0, 1);
    const QColor background(40, 160, 90);
    auto text = plot->add<QCPItemText>();
    text->position->set(QCP::Data { 0.5, 0.5 });
    text->setText(QString());
    text->setPositionAlignment(Qt::AlignCenter);
    text->setBrush(background);
    text->setPadding(QMargins(10, 10, 10, 10));

    QCPGraph* graph = plot->addGraph();
    graph->setData(QVector<double> { 0, 1 }, QVector<double> { 0.5, 0.5 });
    graph->setPen(QPen(Qt::black, 8));
    plot->replot();
    waitUntilSettled(*plot);

    const QImage image = screenOf(plot);
    const double dpr = plot->bufferDevicePixelRatio();
    const QColor atCrossing = image.pixelColor(qRound(plot->xAxis->coordToPixel(0.5) * dpr),
                                               qRound(plot->yAxis->coordToPixel(0.5) * dpr));
    QVERIFY2(qAbs(atCrossing.red() - background.red()) < 40
                 && qAbs(atCrossing.green() - background.green()) < 40
                 && qAbs(atCrossing.blue() - background.blue()) < 40,
             qPrintable("the line is over the text: " + atCrossing.name()));
}

void TestRepaint::barsStackWithTextAbove()
{
    // A filled bar on the GPU pass, an item above it: the text's opaque background is what the
    // crossing pixel shows, and the bar is still drawn beside it.
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    plot->xAxis->setRange(0, 2);
    plot->yAxis->setRange(0, 2);
    const QColor barColor(30, 90, 200);
    auto* bars = plot->add<QCPBars>().get();
    bars->setData(QVector<double> { 1.0 }, QVector<double> { 1.6 });
    bars->setWidth(0.8);
    bars->setPen(Qt::NoPen);
    bars->setBrush(barColor);
    const QColor background(240, 200, 60);
    auto text = plot->add<QCPItemText>();
    text->position->set(QCP::Data { 1.0, 1.0 });
    text->setText(QString());
    text->setPositionAlignment(Qt::AlignCenter);
    text->setBrush(background);
    text->setPadding(QMargins(8, 8, 8, 8));
    plot->replot();
    waitUntilSettled(*plot);

    const QImage image = screenOf(plot);
    const double dpr = plot->bufferDevicePixelRatio();
    const auto pixelAt = [&](double key, double value)
    {
        return image.pixelColor(qRound(plot->xAxis->coordToPixel(key) * dpr),
                                qRound(plot->yAxis->coordToPixel(value) * dpr));
    };
    const auto near = [](const QColor& a, const QColor& b)
    {
        return qAbs(a.red() - b.red()) < 40 && qAbs(a.green() - b.green()) < 40
            && qAbs(a.blue() - b.blue()) < 40;
    };
    QVERIFY2(near(pixelAt(1.0, 1.0), background),
             qPrintable("the bar is over the text: " + pixelAt(1.0, 1.0).name()));
    QVERIFY2(near(pixelAt(0.72, 1.0), barColor),
             qPrintable("the bar is not drawn beside the text: " + pixelAt(0.72, 1.0).name()));
}

void TestRepaint::textBorderAndBackgroundMatchTheOldLook()
{
    // The item records one text command now; the picture must be the one its QPainter draw made:
    // measured through the label renderer, padded, rotated about the position, border, background,
    // glyphs on top. Drawn here by hand on the same layer, so the same painter state, and compared.
    auto plot = std::make_unique<QCustomPlot>();
    plot->resize(300, 200);
    plot->xAxis->setRange(0, 1);
    plot->yAxis->setRange(0, 1);
    const QColor border(200, 40, 40);
    const QColor background(240, 220, 90);
    const QMargins padding(7, 5, 7, 5);
    const QString words = QStringLiteral("Rotated");
    const Qt::Alignment textAlignment = Qt::AlignTop | Qt::AlignHCenter;
    auto item = plot->add<QCPItemText>();
    item->position->set(QCP::Data { 0.4, 0.5 });
    item->setText(words);
    item->setPositionAlignment(Qt::AlignCenter);
    item->setTextAlignment(textAlignment);
    item->setPen(QPen(border, 3));
    item->setBrush(background);
    item->setPadding(padding);
    item->setRotation(QCP::Degrees { 30 });
    plot->replot();
    const QImage painted = plot->toPixmap(QCPExportOptions { .size = QSize(300, 200) }).toImage();

    const QPointF position = item->position->pixelPosition();
    const QFont font = item->font();
    item->setVisible(false);
    auto* hook = new DrawHook(plot.get(), QStringLiteral("annotations"));
    hook->onPaint = [&](QCPPainter* painter)
    {
        painter->setAntialiasing(true);
        painter->translate(position);
        painter->rotate(30);
        const QRect glyphs = QCPLabelRenderer::measureRectWith(QCPLabelRenderer::defaultRenderer().get(),
                                                               font, words,
                                                               int(Qt::TextDontClip | textAlignment));
        QRectF box = QRectF(glyphs).adjusted(-padding.left(), -padding.top(), padding.right(),
                                             padding.bottom());
        const QPointF drawPoint(-box.width() / 2.0, -box.height() / 2.0); // Qt::AlignCenter
        QRect glyphRect(glyphs);
        glyphRect.moveTopLeft(drawPoint.toPoint() + QPoint(padding.left(), padding.top()));
        box.moveTopLeft(drawPoint.toPoint());
        painter->setPen(QPen(border, 3));
        painter->setBrush(background);
        painter->drawRect(box);
        painter->setBrush(Qt::NoBrush);
        QCPLabelRenderer::drawWith(QCPLabelRenderer::defaultRenderer().get(), painter, glyphRect, font,
                                   Qt::black, words, int(Qt::TextDontClip | textAlignment));
    };
    plot->replot();
    const QImage expected = plot->toPixmap(QCPExportOptions { .size = QSize(300, 200) }).toImage();

    const auto near = [](const QColor& a, const QColor& b)
    {
        return qAbs(a.red() - b.red()) <= 16 && qAbs(a.green() - b.green()) <= 16
            && qAbs(a.blue() - b.blue()) <= 16;
    };
    // About 1000 with the 9 pt test font: half of it still proves the box is filled.
    QVERIFY2(pixelsOfColor(expected, background) > 500, "the reference picture has no background");
    QVERIFY2(pixelsOfColor(expected, border) > 50, "the reference picture has no border");
    int differing = 0;
    for (int y = 0; y < painted.height(); ++y)
        for (int x = 0; x < painted.width(); ++x)
            if (!near(painted.pixelColor(x, y), expected.pixelColor(x, y)))
                ++differing;
    QVERIFY2(differing == 0, qPrintable(QStringLiteral("%1 pixels differ").arg(differing)));
}

void TestRepaint::dashedLineStacksLikeSolid()
{
    // A pen style must not decide stacking: the graph and the rect are both GPU content, and the
    // layer's child order puts the graph (created after the rect) above it.
    const auto darkPixelsOverTheRect = [](Qt::PenStyle style)
    {
        QWidget host;
        QCustomPlot* plot = shownGpuPlot(host);
        if (!plot)
            return -1;
        auto rect = plot->add<QCPItemRect>();
        rect->setLayer(QStringLiteral("main")); // under the graph, same layer
        rect->topLeft->set(QCP::Data { 0.2, 0.7 });
        rect->bottomRight->set(QCP::Data { 0.8, 0.3 });
        rect->setPen(Qt::NoPen);
        rect->setBrush(QColor(210, 40, 40));
        QCPGraph* graph = plot->addGraph();
        QVector<double> keys, values;
        for (int i = 0; i <= 400; ++i)
        {
            keys << i / 400.0;
            values << 0.5;
        }
        graph->setData(keys, values);
        graph->setPen(QPen(Qt::black, 5, style));
        plot->xAxis->setRange(0, 1);
        plot->yAxis->setRange(0, 1);
        plot->replot();
        waitUntilSettled(*plot);
        const QImage image = screenOf(plot);
        const double dpr = plot->bufferDevicePixelRatio();
        const QRect box(QPoint(int(plot->xAxis->coordToPixel(0.25) * dpr),
                               int(plot->yAxis->coordToPixel(0.7) * dpr)),
                        QPoint(int(plot->xAxis->coordToPixel(0.75) * dpr),
                               int(plot->yAxis->coordToPixel(0.3) * dpr)));
        int dark = 0;
        int red = 0;
        for (int y = box.top(); y <= box.bottom(); ++y)
            for (int x = box.left(); x <= box.right(); ++x)
            {
                const int gray = qGray(image.pixel(x, y));
                if (gray < 60) // the black line; the brush's red sits at 97
                    ++dark;
                else if (gray > 90 && gray < 150)
                    ++red;
            }
        return red > 1000 ? dark : -1; // the rect was not drawn: the case proves nothing
    };

    const int solid = darkPixelsOverTheRect(Qt::SolidLine);
    if (solid < 0)
        QSKIP("no QRhi on this platform");
    const int dashed = darkPixelsOverTheRect(Qt::DashLine);
    QVERIFY2(solid > 0, "the solid line is not over the rect");
    // Both are drawn on the GPU pass, above the rect created before them; the dashes only cover
    // part of the line, so fewer dark pixels - but never none, which is what a QPainter line under
    // the rect would give.
    QVERIFY2(dashed > 0, "the dashed line is under the rect: a pen style changed stacking");
    QVERIFY(dashed < solid);
}

void TestRepaint::dashPhaseSurvivesPan()
{
    // The dash phase is measured along the drawn line, so a pan restarts it where the visible line
    // starts - exactly what the QPainter export does. Pinning that: after a pan the GPU pattern and
    // the export agree, and the pattern is still a dashed one.
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    QCPGraph* graph = plot->addGraph();
    QVector<double> keys, values;
    for (int i = 0; i <= 400; ++i)
    {
        keys << i / 400.0;
        values << 0.5;
    }
    graph->setData(keys, values);
    graph->setPen(QPen(Qt::black, 4, Qt::DashLine));
    plot->xAxis->setRange(0, 1);
    plot->yAxis->setRange(0, 1);
    plot->replot();
    waitUntilSettled(*plot);

    const auto runs = [](const QVector<int>& columns)
    {
        int count = 0;
        for (int i = 1; i < columns.size(); ++i)
            if (columns[i] != columns[i - 1] + 1)
                ++count;
        return count;
    };
    const double step = 7.0 / plot->axisRect()->width();
    plot->xAxis->setRange(step, 1 + step);
    waitUntilSettled(*plot);

    const QVector<int> screenColumns = inkedColumns(plot, screenOf(plot));
    QVERIFY2(screenColumns.size() > 20, "the pan drew no dashed line at all");
    const int screenRuns = runs(screenColumns);
    const int exportRuns = runs(inkedColumns(plot, plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage()));
    QVERIFY(screenRuns > 3);
    QVERIFY2(qAbs(screenRuns - exportRuns) <= 1,
             qPrintable(QStringLiteral("after the pan: screen %1 dashes, export %2")
                            .arg(screenRuns)
                            .arg(exportRuns)));
}

void TestRepaint::dashedLineMatchesExportDashes()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    QCPGraph* graph = plot->addGraph();
    QVector<double> keys, values;
    for (int i = 0; i <= 400; ++i)
    {
        keys << i / 400.0;
        values << 0.5;
    }
    graph->setData(keys, values);
    graph->setPen(QPen(Qt::black, 4, Qt::DashLine));
    plot->xAxis->setRange(0, 1);
    plot->yAxis->setRange(0, 1);
    plot->replot();
    waitUntilSettled(*plot);

    const auto runs = [](const QVector<int>& columns)
    {
        int count = 0;
        for (int i = 1; i < columns.size(); ++i)
            if (columns[i] != columns[i - 1] + 1)
                ++count;
        return count;
    };
    const int screenRuns = runs(inkedColumns(plot, screenOf(plot)));
    const QImage exported = plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const int exportRuns = runs(inkedColumns(plot, exported));
    QVERIFY(screenRuns > 3);
    // The GPU pattern and the QPainter one start at the same place; allow one dash of slack.
    QVERIFY2(
        qAbs(screenRuns - exportRuns) <= 1,
        qPrintable(QStringLiteral("screen %1 dashes, export %2").arg(screenRuns).arg(exportRuns)));
}

void TestRepaint::solidLinesKeepTheirVertexFormat()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    QCPGraph* graph = plot->addGraph();
    QVector<double> keys, values;
    for (int i = 0; i <= 100; ++i)
    {
        keys << i / 100.0;
        values << qSin(i / 12.0);
    }
    graph->setData(keys, values);
    graph->setPen(QPen(Qt::black, 3, Qt::SolidLine));
    plot->replot();
    waitUntilSettled(*plot);

    auto* layer = Internals::plottableRhiLayer(*plot, graph->layer());
    QVERIFY(layer);
    // A solid line never reaches the dashed pipeline, and its vertices keep the 6-float format.
    QVERIFY(layer->dashedDrawEntries().isEmpty());

    QVERIFY(!layer->drawEntries().isEmpty());
    QCOMPARE(layer->drawEntries().first().fillVertexCount, 0); // a line has no fill
    QVERIFY(layer->drawEntries().first().vertexCount > 0);
}

// A pen style must not move a plottable up or down its layer: the GPU pass has to draw the
// submissions in the order they were added, whatever pipelines they need.
void TestRepaint::mergeStopsAtAnUnlikeNeighbour()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    plot->xAxis->setRange(0, 100);
    plot->yAxis->setRange(0, 50);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    const QBrush brush(QColor(40, 160, 90));
    context.rect(QCP::Data { 10, 10 }, QCP::Data { 40, 40 }, QPen(Qt::black, 2.0), brush);
    context.rect(QCP::Data { 45, 10 }, QCP::Data { 70, 40 }, QPen(Qt::black, 2.0, Qt::DashLine),
                 QBrush(Qt::NoBrush));
    context.rect(QCP::Data { 75, 10 }, QCP::Data { 100, 40 }, QPen(Qt::black, 2.0), brush);

    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());
    // The dashed submission sits between the two solid ones. Folding the second solid rect into
    // the first would draw it below that dash, so the merge must stop at an unlike neighbour.
    QCOMPARE(int(layer->drawEntries().size()), 2);
    QCOMPARE(int(layer->dashedDrawEntries().size()), 1);
}

void TestRepaint::dashesMergeOnlyWithEqualPhase()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    plot->xAxis->setRange(0, 10);
    plot->yAxis->setRange(0, 10);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    const auto first = std::make_shared<const std::vector<QPointF>>(
        std::initializer_list<QPointF> { { 1, 1 }, { 2, 2 }, { 3, 1 } });
    const auto second = std::make_shared<const std::vector<QPointF>>(
        std::initializer_list<QPointF> { { 1, 3 }, { 2, 4 }, { 3, 3 } });
    const auto third = std::make_shared<const std::vector<QPointF>>(
        std::initializer_list<QPointF> { { 1, 5 }, { 2, 6 }, { 3, 5 } });
    const QPen dash(Qt::black, 2.0, Qt::DashLine);
    context.polyline(first, dash);
    context.polyline(second, dash);
    QPen shifted = dash;
    shifted.setDashOffset(3.0);
    context.polyline(third, shifted);

    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());
    // The first two dashes share pattern, width and phase: one run. The shifted one restarts the
    // pattern elsewhere, so it cannot join them without changing which pixels are inked.
    QCOMPARE(int(layer->dashedDrawEntries().size()), 2);
    QVERIFY(layer->drawEntries().isEmpty());
}

void TestRepaint::dashedUnderSolidStaysUnder()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform (qoffscreen)");
    plot->resize(400, 300);
    plot->xAxis->setRange(0, 1);
    plot->yAxis->setRange(0, 1);

    // Dashed first, solid second: the solid line crosses the dashed one and must be on top.
    QCPGraph* dashed = plot->addGraph();
    QPen alwaysOnDash(Qt::red, 6, Qt::CustomDashLine);
    alwaysOnDash.setDashPattern({ 1000.0, 1.0 }); // on for 6000 px: the crossing is mid-dash
    dashed->setPen(alwaysOnDash);
    dashed->setData(QVector<double> { 0, 1 }, QVector<double> { 0.5, 0.5 });
    QCPGraph* solid = plot->addGraph();
    solid->setPen(QPen(Qt::blue, 6, Qt::SolidLine));
    solid->setData(QVector<double> { 0.5, 0.5 }, QVector<double> { 0, 1 });
    waitUntilSettled(*plot);
    const QPoint centre(int(plot->xAxis->coordToPixel(0.5)), int(plot->yAxis->coordToPixel(0.5)));
    const QColor crossing = pixelAt(plot, screenOf(plot), centre.x(), centre.y());
    QVERIFY2(crossing.blue() > 120 && crossing.red() < 90,
             "a solid line added after a dashed one must stay above it");

    // The other way round: a dash that is on at the crossing stays above the solid line, so the
    // fix is submission order, not "dashed always below solid".
    QWidget host2;
    QCustomPlot* plot2 = shownGpuPlot(host2);
    if (!plot2)
        QSKIP("no QRhi on this platform (qoffscreen)");
    plot2->resize(400, 300);
    plot2->xAxis->setRange(0, 1);
    plot2->yAxis->setRange(0, 1);
    QCPGraph* solid2 = plot2->addGraph();
    solid2->setPen(QPen(Qt::blue, 6, Qt::SolidLine));
    solid2->setData(QVector<double> { 0.5, 0.5 }, QVector<double> { 0, 1 });
    QCPGraph* dashed2 = plot2->addGraph();
    QPen longDash(Qt::red, 6, Qt::CustomDashLine);
    longDash.setDashPattern({ 1000.0, 1.0 }); // on for 6000 px: the crossing is mid-dash
    dashed2->setPen(longDash);
    dashed2->setData(QVector<double> { 0, 1 }, QVector<double> { 0.5, 0.5 });
    waitUntilSettled(*plot2);
    const QPoint centre2(int(plot2->xAxis->coordToPixel(0.5)),
                         int(plot2->yAxis->coordToPixel(0.5)));
    const QColor crossing2 = pixelAt(plot2, screenOf(plot2), centre2.x(), centre2.y());
    QVERIFY2(crossing2.red() > 120 && crossing2.blue() < 90,
             "a dash that is on must stay above a solid line added before it");
}

void TestRepaint::panDoesNotMarkTheLayerDirty()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    QCPGraph* graph = plot->addGraph();
    QVector<double> keys, values;
    for (int i = 0; i <= 100; ++i)
    {
        keys << i / 100.0;
        values << qSin(i / 12.0);
    }
    graph->setData(keys, values);
    plot->rescaleAxes();
    plot->replot();
    QTRY_VERIFY_WITH_TIMEOUT(!plot->isReplotQueued(), 5000);
    auto* layer = Internals::plottableRhiLayer(*plot, graph->layer());
    QVERIFY(layer);
    // The upload happens in the compositor's frame, not in replot(): wait for it.
    QTRY_VERIFY_WITH_TIMEOUT(layer->solidVertexUploads() > 0, 5000);

    // A pan moves the per-draw offsets only: the vertices are already on the GPU, and
    // uploadResources re-uploads them exactly when isDirty() is set.
    QVERIFY(!layer->isDirty());
    const int uploads = layer->solidVertexUploads();
    QVERIFY(uploads > 0);
    layer->setAllOffsets(7.0f, 0.0f);
    QVERIFY(!layer->isDirty());
}

namespace
{
//! Whether \a actual is \a expected to the reference pictures' rule: at most \a tolerance.pixels
//! differ, by more than \a tolerance.channel in any channel.
bool framesMatch(const QImage& actual, const QImage& expected, qcp::test::Tolerance tolerance)
{
    if (actual.size() != expected.size())
        return false;
    int bad = 0;
    for (int y = 0; y < actual.height(); ++y)
        for (int x = 0; x < actual.width(); ++x)
        {
            const QRgb a = actual.pixel(x, y), b = expected.pixel(x, y);
            if (qAbs(qRed(a) - qRed(b)) > tolerance.channel
                || qAbs(qGreen(a) - qGreen(b)) > tolerance.channel
                || qAbs(qBlue(a) - qBlue(b)) > tolerance.channel
                || qAbs(qAlpha(a) - qAlpha(b)) > tolerance.channel)
                if (++bad > tolerance.pixels)
                    return false;
        }
    return true;
}

void sendMouse(QCustomPlot* plot, QEvent::Type type, QPoint pos, Qt::MouseButtons buttons)
{
    QMouseEvent e(type, pos, plot->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(plot, &e);
}

void dragFromTo(QCustomPlot* plot, QPoint from, QPoint to)
{
    sendMouse(plot, QEvent::MouseButtonPress, from, Qt::LeftButton);
    sendMouse(plot, QEvent::MouseMove, to, Qt::LeftButton);
    sendMouse(plot, QEvent::MouseButtonRelease, to, Qt::NoButton);
}

//! The keys of \a count samples across the view, half on each side of zero when the range does.
QVector<double> sampledKeys(const QCPScale& scale, const QCPRange& range, int count)
{
    QVector<double> keys;
    const double lower = scale.toScale(range.lower), upper = scale.toScale(range.upper);
    for (int i = 0; i <= count; ++i)
        keys << scale.fromScale(lower + (upper - lower) * double(i) / count);
    return keys;
}
} // namespace

// A pan of a GPU line on a non-linear key axis keeps the recorded geometry and the frame it draws
// is the frame a fresh plot at the same range draws.
void TestRepaint::aPanReusesGeometryAndMatchesAFreshReplot_data()
{
    QTest::addColumn<QString>("kind");
    QTest::newRow("symlog") << QStringLiteral("symlog");
    QTest::newRow("log") << QStringLiteral("log");
}

void TestRepaint::aPanReusesGeometryAndMatchesAFreshReplot()
{
    QFETCH(QString, kind);
    const QCPScale scale = kind == QLatin1String("symlog") ? QCPScale::symlog(2) : QCPScale::log();
    const QCPRange range = scale.isSymlog() ? QCPRange(-100, 100) : QCPRange(0.1, 100);
    const QVector<double> keys = sampledKeys(scale, range, 400);
    QVector<double> values;
    values.reserve(keys.size());
    for (qsizetype i = 0; i < keys.size(); ++i)
        values << qSin(6.0 * double(i) / (keys.size() - 1));

    const auto build = [&](QWidget& host, const QCPRange& keyRange)
    {
        QCustomPlot* plot = shownGpuPlot(host);
        if (!plot)
            return static_cast<QCustomPlot*>(nullptr);
        plot->xAxis->setScale(scale);
        plot->xAxis->setRange(keyRange);
        plot->yAxis->setRange(-1.5, 1.5);
        QCPGraph* graph = plot->addGraph();
        graph->setData(keys, values);
        graph->setPen(QPen(Qt::black, 3));
        plot->replot();
        return plot;
    };

    QWidget host;
    QCustomPlot* plot = build(host, range);
    if (!plot)
        QSKIP("no QRhi on this platform");
    waitUntilSettled(*plot);
    QCPGraph* graph = plot->graph(0);
    auto* layer = Internals::plottableRhiLayer(*plot, graph->layer());
    QVERIFY(layer);
    QTRY_VERIFY_WITH_TIMEOUT(layer->solidVertexUploads() > 0, 5000);

    const int recordings = graph->mCore.recordingCount();
    QVERIFY(recordings > 0);

    // A drag of seven pixels of the key axis, in scale space.
    plot->setInteractions(QCP::iRangeDrag);
    const QPoint from(qRound(plot->xAxis->coordToPixel(scale.fromScale(0.0))),
                      plot->axisRect()->rect().center().y());
    dragFromTo(plot, from, from + QPoint(7, 0));
    waitUntilSettled(*plot);

    QVERIFY2(plot->xAxis->range() != range, "the drag did not move the key axis");
    QCOMPARE(graph->mCore.recordingCount(), recordings);

    QWidget freshHost;
    QCustomPlot* fresh = build(freshHost, plot->xAxis->range());
    QVERIFY(fresh);
    waitUntilSettled(*fresh);

    const QImage panned = screenOf(plot);
    const QImage replotted = screenOf(fresh);
    if (!framesMatch(panned, replotted, qcp::test::Tolerance {}))
    {
        keepImagesForCi(QStringLiteral("aPanReusesGeometryAndMatchesAFreshReplot-") + kind, panned,
                        replotted);
        QFAIL(qPrintable(QStringLiteral("the kept geometry no longer draws what a fresh plot "
                                        "draws (%1)")
                             .arg(kind)));
    }
}

// Data that crosses zero on a symlog axis is one continuous line, on screen and in an export: every
// column of its extent is inked, and x = 2 sits where coordToPixel says (a linear fallback would
// put it elsewhere).
void TestRepaint::aLineCrossingZeroIsContinuous()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    plot->xAxis->setScale(QCPScale::symlog(2));
    plot->xAxis->setRange(-50, 50);
    plot->yAxis->setRange(-1.5, 1.5);
    plot->xAxis->grid()->setVisible(false);
    plot->yAxis->grid()->setVisible(false);

    QVector<double> keys, values;
    for (int i = 0; i <= 1000; ++i)
    {
        const double key = -50.0 + 0.1 * i;
        keys << key;
        values << qSin(key / 10.0);
    }
    plot->addGraph()->setData(keys, values);
    plot->graph(0)->setPen(QPen(Qt::black, 4));

    // One marker beside the line at x = 2: its column is the pixel the mapping gives for 2.
    QCPGraph* marker = plot->addGraph();
    marker->setData(QVector<double> { 2.0 }, QVector<double> { 1.2 });
    marker->setLineStyle(QCPGraph::lsNone);
    marker->setScatterStyle(
        QCPScatterStyle(QCPScatterStyle::ssDisc, QColor(200, 0, 0), QColor(200, 0, 0),QCP::PixelLength { 11 }));

    plot->replot();
    waitUntilSettled(*plot);

    const auto check = [plot](const QImage& image, const QString& surface)
    {
        // The picture's pixel size over the widget's logical width: the buffer ratio on screen, the
        // requested raster ratio for an export.
        const double dpr = double(image.width()) / double(plot->width());
        const int first = qRound(plot->xAxis->coordToPixel(-50) * dpr) + 2;
        const int last = qRound(plot->xAxis->coordToPixel(50) * dpr) - 2;
        const int top = qRound(plot->yAxis->coordToPixel(1.45) * dpr);
        const int bottom = qRound(plot->yAxis->coordToPixel(-1.45) * dpr);
        QVERIFY2(last > first, qPrintable(surface + QStringLiteral(": the line has no extent")));
        int missing = 0;
        for (int x = first; x <= last; ++x)
        {
            bool inked = false;
            for (int y = qMax(0, top); y <= qMin(image.height() - 1, bottom) && !inked; ++y)
                inked = qGray(image.pixel(x, y)) < 110;
            missing += !inked;
        }
        QVERIFY2(missing == 0, qPrintable(QStringLiteral("%1: %2 columns of the line are blank")
                                              .arg(surface)
                                              .arg(missing)));

        // The marker's disc: its column is the pixel of x = 2.
        const int column = qRound(plot->xAxis->coordToPixel(2.0) * dpr);
        const int row = qRound(plot->yAxis->coordToPixel(1.2) * dpr);
        bool found = false;
        for (int dx = -2; dx <= 2 && !found; ++dx)
        {
            const QColor colour = image.pixelColor(column + dx, row);
            found = colour.red() > 150 && colour.green() < 90 && colour.blue() < 90;
        }
        QVERIFY2(found, qPrintable(QStringLiteral("%1: x = 2 is not at its coordToPixel column")
                                       .arg(surface)));
    };

    check(screenOf(plot), QStringLiteral("the screen"));
    // The painter export, the path a PDF export takes, at two raster sizes.
    check(plot->toPixmap(QCPExportOptions { .size = QSize(400, 300), .scale = plot->bufferDevicePixelRatio() }).toImage(),
          QStringLiteral("the export"));
    check(plot->toPixmap(QCPExportOptions { .size = QSize(400, 300), .scale = 3 }).toImage(), QStringLiteral("the print-sized raster"));
}

// A wheel zoom on a log axis changes the log-space slope: the recorded geometry must be built
// again, not shifted as a pan of the pixels it was recorded at. A plottable's line and an item (a
// recording with no key window) take the same path.
void TestRepaint::aLogZoomIsNotReplayedAsAPan_data()
{
    QTest::addColumn<QString>("subject");
    QTest::addColumn<QString>("axis");
    QTest::newRow("line, log key axis") << QStringLiteral("line") << QStringLiteral("key");
    QTest::newRow("line, log value axis") << QStringLiteral("line") << QStringLiteral("value");
    QTest::newRow("item, log key axis") << QStringLiteral("item") << QStringLiteral("key");
    QTest::newRow("item, log value axis") << QStringLiteral("item") << QStringLiteral("value");
}

void TestRepaint::aLogZoomIsNotReplayedAsAPan()
{
    QFETCH(QString, subject);
    QFETCH(QString, axis);
    const bool logKey = axis == QLatin1String("key");
    const QCPRange range(1.0, 1000.0);

    const auto build = [&](QWidget& host)
    {
        QCustomPlot* plot = shownGpuPlot(host);
        if (!plot)
            return static_cast<QCustomPlot*>(nullptr);
        plot->xAxis->setRange(range);
        plot->yAxis->setRange(range);
        (logKey ? plot->xAxis : plot->yAxis)->setScale(QCPScale::log());
        plot->axisRect()->setRangeZoom(logKey ? Qt::Horizontal : Qt::Vertical);
        // Fix the rect: a wider tick label would otherwise re-lay the margins out and move the
        // pixels for a reason that is not the axis mapping. The test is about the mapping.
        plot->axisRect()->setAutoMargins(QCP::msNone);
        if (subject == QLatin1String("line"))
        {
            QVector<double> keys, values;
            for (int i = 0; i <= 200; ++i)
            {
                const double t = double(i) / 200.0;
                keys << qPow(1000.0, t);
                values << qPow(1000.0, 0.5 + 0.4 * qSin(6.0 * t));
            }
            plot->addGraph()->setData(keys, values);
            plot->graph(0)->setPen(QPen(Qt::black, 3));
        }
        else
        {
            QCPItemLine* item = plot->add<QCPItemLine>();
            item->start->set(QCP::Data { 2.0, 3.0 });
            item->end->set(QCP::Data { 300.0, 400.0 });
            item->setPen(QPen(Qt::black, 3));
        }
        plot->replot();
        return plot;
    };

    QWidget host;
    QCustomPlot* plot = build(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    waitUntilSettled(*plot);

    const quint64 strokes = QCPLineExtruder::extruderCallCount();
    plot->setInteractions(QCP::iRangeZoom);
    const QPoint at = plot->axisRect()->rect().center();
    QWheelEvent wheel(at, plot->mapToGlobal(at), QPoint(), QPoint(0, 120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(plot, &wheel);
    waitUntilSettled(*plot);

    QVERIFY2(plot->xAxis->range() != range || plot->yAxis->range() != range,
             "the wheel did not zoom the log axis");
    QVERIFY2(QCPLineExtruder::extruderCallCount() > strokes,
             "the zoom shifted the pixels it had instead of building at the new log scale");

    // A wheel turns antialiasing off while it zooms and restores it 300 ms later, with a replot:
    // wait the restoring replot out, or the two frames differ in text antialiasing rather than in
    // the drawing the test is about.
    QTest::qWait(350);
    waitUntilSettled(*plot);

    QWidget freshHost;
    QCustomPlot* fresh = build(freshHost);
    QVERIFY(fresh);
    fresh->xAxis->setRange(plot->xAxis->range());
    fresh->yAxis->setRange(plot->yAxis->range());
    waitUntilSettled(*fresh);

    const QImage zoomed = screenOf(plot);
    const QImage replotted = screenOf(fresh);
    if (!framesMatch(zoomed, replotted, qcp::test::Tolerance {}))
    {
        keepImagesForCi(QStringLiteral("aLogZoomIsNotReplayedAsAPan-") + subject + axis, zoomed,
                        replotted);
        QFAIL(qPrintable(QStringLiteral("the zoomed frame is not the frame a fresh plot at the "
                                        "same range draws (%1, log %2 axis)")
                             .arg(subject, axis)));
    }
}

void TestRepaint::gpuRectFillsBeforeStroking()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    const QBrush brush(QColor(40, 160, 90));
    context.rect(QCP::Data { 10, 10 }, QCP::Data { 80, 60 }, QPen(Qt::black, 2.0), brush);

    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());
    const auto& entries = layer->drawEntries();
    // One rect is one entry: its fill vertices, then its outline, are one contiguous range that
    // the GPU draws with a single call.
    QCOMPARE(int(entries.size()), 1);
    QVERIFY2(entries.first().fillVertexCount > 0, "the fill must be submitted first");
    QVERIFY(entries.first().vertexCount > entries.first().fillVertexCount);
}

void TestRepaint::unequalFillBetweenBecomesAnImage()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    const auto upper = std::make_shared<const std::vector<QPointF>>(
        std::vector<QPointF> { { 0, 10 }, { 10, 12 }, { 20, 14 } });
    const auto lower = std::make_shared<const std::vector<QPointF>>(
        std::vector<QPointF> { { 0, 0 }, { 10, 1 } });
    context.fillBetween(upper, lower, QBrush(QColor(60, 60, 200)));

    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());
    // Pairing two series of different lengths is not a ribbon: the fill is rasterised instead, and
    // it still stacks where the command was recorded.
    QVERIFY2(layer->drawEntries().isEmpty(), "a mismatched ribbon was filled on the GPU");
    QCOMPARE(int(layer->imageDrawEntries().size()), 1);
}

namespace
{
// Data units are widget pixels and the axis rect is the whole widget, so a test can name the pixel
// it samples.
void usePixelRanges(QCustomPlot* plot)
{
    plot->xAxis->setVisible(false);
    plot->xAxis2->setVisible(false);
    plot->yAxis->setVisible(false);
    plot->yAxis2->setVisible(false);
    plot->axisRect()->setAutoMargins(QCP::msNone);
    plot->axisRect()->setMargins(QMargins(0, 0, 0, 0));
    plot->xAxis->setRange(0, 400);
    plot->yAxis->setRange(0, 300);
    plot->replot();
    waitUntilSettled(*plot);
}

// The colour at data \a point in \a image.
QColor sampleAt(QCustomPlot* plot, const QImage& image, double x, double y)
{
    const double dpr = image.devicePixelRatio(); // a framebuffer is in device pixels, an export not
    return image.pixelColor(int(plot->xAxis->coordToPixel(x) * dpr),
                            int(plot->yAxis->coordToPixel(y) * dpr));
}

// The colour at widget pixel (\a x, \a y) in \a image, whatever the ranges are now.
//! The pixel at the logical point (\a x, \a y): a framebuffer is in device pixels, an export not.
QColor pixelAt(QCustomPlot*, const QImage& image, int x, int y)
{
    const double dpr = image.devicePixelRatio();
    return image.pixelColor(int(x * dpr), int(y * dpr));
}

QImage flatTexture(const QColor& colour)
{
    QImage texture(4, 4, QImage::Format_ARGB32_Premultiplied);
    texture.fill(colour);
    return texture;
}
} // namespace

// A brush style must not decide stacking: a texture rect and a polyline keep their submission
// order, exactly as two solid commands do.
void TestRepaint::textureBrushStacksLikeSolid()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    const QImage texture = flatTexture(QColor(240, 140, 20));
    const auto crossingColour = [&](bool rectLast)
    {
        QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
        const auto line = std::make_shared<const std::vector<QPointF>>(
            std::vector<QPointF> { { 60, 150 }, { 340, 150 } });
        const auto addRect = [&context, &texture]
        {
            context.rect(QCP::Data { 60, 60 }, QCP::Data { 340, 240 }, QPen(Qt::NoPen),
                         QBrush(texture));
        };
        if (rectLast)
        {
            context.polyline(line, QPen(Qt::blue, 8));
            addRect();
        }
        else
        {
            addRect();
            context.polyline(line, QPen(Qt::blue, 8));
        }
        layer->clear();
        QCPResolveCache cache;
        qcp::QCPRasterFallback fallback;
        qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                         context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                         plot->rhiOutputSize());
        return sampleAt(plot, screenOf(plot), 200, 150);
    };

    const QColor lineOnTop = crossingColour(false);
    QVERIFY2(
        lineOnTop.blue() > 120 && lineOnTop.red() < 90,
        qPrintable(
            QStringLiteral("the polyline lost to the texture rect: %1").arg(lineOnTop.name())));
    const QColor rectOnTop = crossingColour(true);
    QVERIFY2(rectOnTop.red() > 180 && rectOnTop.green() > 90 && rectOnTop.blue() < 70,
             qPrintable(QStringLiteral("a rect added last did not cover the polyline: %1")
                            .arg(rectOnTop.name())));
}

// A free-form fill has no fan centre, so the GPU used to leave it to the painter pass, which put it
// under everything. It keeps its place now, and its stroke still paints over it.
void TestRepaint::freePolygonFillKeepsItsPlace()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    const std::vector<QCP::Position> points { QCP::Data { 50, 50 },   QCP::Data { 250, 50 },
                                              QCP::Data { 250, 250 }, QCP::Data { 200, 250 },
                                              QCP::Data { 200, 100 }, QCP::Data { 100, 100 },
                                              QCP::Data { 100, 250 }, QCP::Data { 50, 250 } };
    context.polygon(points, QPen(Qt::NoPen), QBrush(QColor(20, 160, 80)));
    const auto line = std::make_shared<const std::vector<QPointF>>(
        std::vector<QPointF> { { 30, 175 }, { 110, 175 } });
    context.polyline(line, QPen(Qt::blue, 8));

    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());
    const QImage image = screenOf(plot);

    const QColor inside = sampleAt(plot, image, 75, 120);
    QVERIFY2(inside.green() > 120 && inside.red() < 90,
             qPrintable(
                 QStringLiteral("the fill is missing inside the polygon: %1").arg(inside.name())));
    const QColor crossing = sampleAt(plot, image, 75, 175);
    QVERIFY2(
        crossing.blue() > 120 && crossing.red() < 90,
        qPrintable(
            QStringLiteral("the stroke did not paint over the fill: %1").arg(crossing.name())));
    const QColor concavity = sampleAt(plot, image, 150, 175);
    QVERIFY2(concavity.red() > 200 && concavity.green() > 200 && concavity.blue() > 200,
             qPrintable(QStringLiteral("the concavity was filled: %1").arg(concavity.name())));
}

namespace
{
// Three overlapping "bars" as one recording: their fills and outlines are six commands, so the
// merge has to keep the order the painter would have used.
class OverlappingBars : public QCPItem
{
public:
    OverlappingBars() : QCPItem()
    {
        // An item with no position reports no extent, and the index then never asks it to draw.
        createPosition(QStringLiteral("anchor"))->set(QCP::Data { 45, 100 });
    }


    void draw(QCPDrawContext& context) const override
    {
        const QColor fills[] = { QColor(210, 40, 40), QColor(40, 170, 70), QColor(210, 40, 40) };
        for (int i = 0; i < 3; ++i)
        {
            const double left = 45.0 + 100.0 * i;
            context.rect(QCP::Data { left, 100.0 }, QCP::Data { left + 150.0, 250.0 },
                         QPen(QColor(20, 20, 20), 6), QBrush(fills[i]));
        }
    }
};
} // namespace

// Three overlapping bars merge into one vertex range: the range still keeps the painter's order, so
// a later bar's fill covers the earlier bar's outline and its own outline paints over that fill.
void TestRepaint::overlappingMergedBarsKeepPaintersOrder()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot); // data units are widget pixels, so the samples below name their pixel

    const QColor firstFill(210, 40, 40);
    const QColor secondFill(40, 170, 70);
    const QColor outline(20, 20, 20);
    auto bars = plot->add<OverlappingBars>(); // widget x 45..195, 145..295, 245..395
    plot->replot();
    waitUntilSettled(*plot);

    auto* layer = Internals::plottableRhiLayer(*plot, bars->layer());
    QVERIFY(layer);
    // Six solid commands with the same clip, offset and alpha, their vertices one after the other:
    // the whole stack is one submission, which is what makes its vertex order decide the pixels.
    QCOMPARE(int(layer->drawEntries().size()), 1);
    QVERIFY(layer->dashedDrawEntries().isEmpty());

    const QImage screen = screenOf(plot);
    const QImage exported = plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const auto near = [](const QColor& a, const QColor& b)
    {
        return qAbs(a.red() - b.red()) <= 40 && qAbs(a.green() - b.green()) <= 40
            && qAbs(a.blue() - b.blue()) <= 40;
    };
    const auto disagreement = [&](int x, int y, const QColor& expected)
    {
        const QColor onScreen = pixelAt(plot, screen, x, y);
        const QColor painted = pixelAt(plot, exported, x, y);
        if (!near(onScreen, expected) || !near(onScreen, painted))
            return QStringLiteral("screen %1, export %2, expected %3")
                .arg(onScreen.name(), painted.name(), expected.name());
        return QString();
    };

    const struct
    {
        int x;
        int y;
        QColor colour;
        const char* what;
    } samples[] = {
        { 195, 175, secondFill, "the second bar's fill over the first bar's outline" },
        { 295, 175, firstFill, "the third bar's fill over the second bar's outline" },
        { 145, 175, outline, "the second bar's outline over the first bar's fill" },
        { 245, 175, outline, "the third bar's outline over the second bar's fill" },
    };

    for (const auto& sample : samples)
    {
        const QString failure = disagreement(sample.x, sample.y, sample.colour);
        QVERIFY2(failure.isEmpty(),
                 qPrintable(QStringLiteral("%1 at %2,%3: %4")
                                .arg(QLatin1String(sample.what))
                                .arg(sample.x)
                                .arg(sample.y)
                                .arg(failure)));
    }
}

namespace
{
// A gradient the GPU cannot draw: it is rasterised once and reused.
QBrush gradientBrush()
{
    QLinearGradient gradient(0, 0, 1, 0);
    gradient.setCoordinateMode(QGradient::ObjectBoundingMode);
    gradient.setColorAt(0.0, QColor(220, 40, 40));
    gradient.setColorAt(1.0, QColor(40, 40, 220));
    return QBrush(gradient);
}

// A brush the GPU cannot fill in one colour, painting flat: the style makes it a raster, the stops
// decide what the pixels are.
QBrush flatGradientBrush(const QColor& colour)
{
    QLinearGradient gradient(0, 0, 1, 0);
    gradient.setCoordinateMode(QGradient::ObjectBoundingMode);
    gradient.setColorAt(0.0, colour);
    gradient.setColorAt(1.0, colour);
    return QBrush(gradient);
}
} // namespace

// The image lives in the layer's cache: a pan moves the quad, it does not rasterise or upload
// again.
void TestRepaint::pannedFallbackDoesNotReupload()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    context.rect(QCP::Data { 60, 60 }, QCP::Data { 340, 240 }, QPen(Qt::NoPen), gradientBrush());

    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    const auto replay = [&]
    {
        qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                         context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                         plot->rhiOutputSize());
    };

    layer->clear();
    replay();
    QCOMPARE(int(layer->imageDrawEntries().size()), 1);
    QCOMPARE(fallback.rasterCount(), 1);
    QImage frame = screenOf(plot);
    QCOMPARE(layer->imageUploads(), 1);

    // Pan: the recording is replayed with a new offset, the image is the same one.
    layer->clear();
    layer->setAllOffsets(7.0f, 0.0f);
    replay();
    QCOMPARE(int(layer->imageDrawEntries().size()), 1);
    QCOMPARE(fallback.rasterCount(), 1);
    frame = screenOf(plot);
    QCOMPARE(layer->imageUploads(), 1);
    const QColor shifted = sampleAt(plot, frame, 200, 150);
    QVERIFY2(shifted.red() > 80 && shifted.blue() > 80,
             qPrintable(QStringLiteral("the panned image left the frame: %1").arg(shifted.name())));
}

// The GPU image of a gradient matches what the painter produces for the same recording.
void TestRepaint::gradientFillMatchesExport()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    context.rect(QCP::Data { 60, 60 }, QCP::Data { 340, 240 }, QPen(Qt::NoPen), gradientBrush());

    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());
    const QImage screen = screenOf(plot);

    // The export paints the same recording through QPainter, which is what a non-GPU target does.
    auto* hook = new DrawHook(plot, QStringLiteral("overlay"));
    hook->onPaint = [&](QCPPainter* painter)
    { qcpReplayWithPainter(context.drawList(), *painter, context.frame()); };
    const QImage exported = plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    delete hook;

    const double dpr = plot->bufferDevicePixelRatio();
    const double ratio = exported.height() / 300.0;
    for (int x : { 100, 200, 300 })
    {
        const QColor gpu = sampleAt(plot, screen, x, 150);
        const QColor painter = exported.pixelColor(int(x * ratio), int(150 * ratio));
        const bool close = qAbs(gpu.red() - painter.red()) <= 12
            && qAbs(gpu.green() - painter.green()) <= 12 && qAbs(gpu.blue() - painter.blue()) <= 12;
        QVERIFY2(close,
                 qPrintable(QStringLiteral("x=%1: GPU %2, export %3 (dpr %4)")
                                .arg(x)
                                .arg(gpu.name(), painter.name())
                                .arg(dpr)));
    }
}

// An image is never bigger than the viewport, and a layer keeps at most four of them: a recording
// that needs more is painted whole by the layer's QPainter pass, with one warning per plot.
void TestRepaint::rasterFallbackIsCapped()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    const QSize viewport = plot->rhiOutputSize();
    const auto replayWith
        = [&](QCPDrawContext& context, QCPResolveCache& cache, qcp::QCPRasterFallback& fallback)
    {
        qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                         context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                         viewport);
    };

    // A command far bigger than the viewport is clipped to it before it is rasterised.
    QCPDrawContext oversized(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    oversized.rect(QCP::Data { -900, -900 }, QCP::Data { 1200, 1100 }, QPen(Qt::NoPen),
                   gradientBrush());
    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    replayWith(oversized, cache, fallback);
    QCOMPARE(int(layer->imageDrawEntries().size()), 1);
    const QSize device = layer->imageDrawEntries().first().deviceSize;
    QVERIFY2(device.width() <= viewport.width() && device.height() <= viewport.height(),
             qPrintable(QStringLiteral("the image is %1x%2, the viewport %3x%4")
                            .arg(device.width())
                            .arg(device.height())
                            .arg(viewport.width())
                            .arg(viewport.height())));

    // Six fallback commands in one layer: four images, two painter draws.
    QCPDrawContext many(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    const std::array<QRectF, 6> boxes { QRectF(10, 20, 110, 110),   QRectF(145, 20, 110, 110),
                                        QRectF(280, 20, 110, 110),  QRectF(10, 170, 110, 110),
                                        QRectF(145, 170, 110, 110), QRectF(280, 170, 110, 110) };
    for (const QRectF& box : boxes)
        many.rect(QCP::Data { box.left(), box.top() }, QCP::Data { box.right(), box.bottom() },
                  QPen(Qt::NoPen), gradientBrush());

    layer->clear();
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("rasterised styles")));
    replayWith(many, cache, fallback);
    // Six images do not fit: the recording is not split at the cap, the painter draws all of it.
    QVERIFY2(layer->imageDrawEntries().isEmpty(),
             "a recording that does not fit was split between the stacking levels");
    QVERIFY2(fallback.painterDrawsAll(many.drawList().id), "the painter did not get the recording");
    int painterDrawn = 0;
    for (std::size_t i = 0; i < many.drawList().commands.size(); ++i)
        if (fallback.painterHandled(many.drawList().id, quint64(i)))
            ++painterDrawn;
    QCOMPARE(painterDrawn, 6);

    // The painter pass draws every command of it, in the buffer the layer's GPU content draws over.
    QImage painted(viewport, QImage::Format_ARGB32_Premultiplied);
    painted.fill(Qt::white);
    painted.setDevicePixelRatio(plot->bufferDevicePixelRatio()); // the layer's buffer: device size
    {
        QCPPainter painter(&painted);
        painter.setAntialiasing(true);
        qcpReplayWithPainter(many.drawList(), painter, many.frame(), QCPReplayKinds::PainterOnly,
                             &fallback);
    }
    // White is (255, 255, 255): anything darker is paint, at the box's place in the frame.
    const auto inked = [&](const QRectF& box)
    {
        const QColor colour = sampleAt(plot, painted, box.center().x(), box.center().y());
        return colour.red() + colour.green() + colour.blue() < 720;
    };
    for (const QRectF& box : boxes)
        QVERIFY2(inked(box), "the painter skipped a command of the recording it took whole");

    // One warning per plot, not per fallback: the next frame gets a fresh fallback and is silent.
    static int warnings = 0;
    warnings = 0;
    const QtMessageHandler previous = qInstallMessageHandler(
        +[](QtMsgType type, const QMessageLogContext&, const QString& message)
        {
            if (type == QtWarningMsg && message.contains(QStringLiteral("rasterised styles")))
                ++warnings;
        });
    layer->clear();
    qcp::QCPRasterFallback fresh;
    replayWith(many, cache, fresh);
    qInstallMessageHandler(previous);
    QCOMPARE(warnings, 0);
}

// A layer's images are a shared cap: the frame that takes one for a re-recorded plottable must
// leave the ones the kept recordings hold, and a kept recording that no longer fits is painted
// whole, like one that does not fit when it is built.
void TestRepaint::reusedRecordingKeepsItsImagesAtTheCap()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    plot->xAxis->setRange(0, 6);
    plot->yAxis->setRange(0, 2);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);

    const QColor solid(200, 60, 60);
    const QColor changed(20, 20, 20);
    const std::array<QColor, 4> colours { QColor(60, 180, 60), QColor(60, 60, 200),
                                          QColor(190, 170, 40), QColor(150, 60, 180) };
    QVector<QCPBars*> bars;
    for (int i = 0; i < 5; ++i)
    {
        auto* bar = plot->add<QCPBars>().get();
        bar->setPen(Qt::NoPen);
        // The first bar starts solid: four images fit, the fifth one comes from its re-record.
        bar->setBrush(i == 0 ? QBrush(solid)
                             : flatGradientBrush(colours[std::size_t(i - 1)]));
        bar->setWidth(0.8);
        bar->setData(QVector<double> { i + 0.5 }, QVector<double> { 1.0 });
        bars.append(bar);
    }

    const auto sampled = [&](const QImage& frame, int index)
    {
        return pixelAt(plot, frame, qRound(plot->xAxis->coordToPixel(index + 0.5)),
                       qRound(plot->yAxis->coordToPixel(0.5)));
    };
    const auto failure = [&](const QColor& found, const QColor& expected, int index)
    {
        if (qAbs(found.red() - expected.red()) <= 40
            && qAbs(found.green() - expected.green()) <= 40
            && qAbs(found.blue() - expected.blue()) <= 40)
            return QString();
        return QStringLiteral("bar %1: found %2, expected %3")
            .arg(index + 1)
            .arg(found.name(), expected.name());
    };
    plot->replot();
    waitUntilSettled(*plot);
    QCOMPARE(int(layer->imageDrawEntries().size()), 4);
    const int uploads = layer->imageUploads();
    QImage frame = screenOf(plot);
    for (int i = 1; i < 5; ++i)
        QVERIFY2(failure(sampled(frame, i), colours[std::size_t(i - 1)], i).isEmpty(),
                 qPrintable(QStringLiteral("the first frame must draw every bar: ")
                            + failure(sampled(frame, i), colours[std::size_t(i - 1)], i)));

    // The solid bar takes an image now: the four kept ones stay in their slots, re-uploading
    // nothing; the fifth has nowhere left to go and is painted whole.
    bars[0]->setBrush(flatGradientBrush(changed));
    plot->replot();
    waitUntilSettled(*plot);
    frame = screenOf(plot);
    QVERIFY2(failure(sampled(frame, 0), changed, 0).isEmpty(), "the re-recorded bar is missing");
    for (int i = 1; i < 5; ++i)
    {
        const QString why = failure(sampled(frame, i), colours[std::size_t(i - 1)], i);
        QVERIFY2(why.isEmpty(),
                 qPrintable(QStringLiteral("the kept recording of bar %1 was lost at the cap: %2")
                                .arg(i + 1)
                                .arg(why)));
    }
    QCOMPARE(layer->imageUploads() - uploads, 1);
}

// A zoom changes the transform, not the recording: the image covers the viewport either way, but
// its pixels are the fill of the new range.
void TestRepaint::zoomedFallbackIsRepainted()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPDrawContext recording(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    // Far wider than the viewport: any range crops it to the same device rect.
    recording.rect(QCP::Data { 0, 60 }, QCP::Data { 400, 240 }, QPen(Qt::NoPen), gradientBrush());

    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    const auto replayThrough = [&](const QCPDrawFrame& frame)
    {
        layer->clear();
        qcpReplayWithRhi(recording.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                         frame, cache, fallback, plot->bufferDevicePixelRatio(),
                         plot->rhiOutputSize());
        return pixelAt(plot, screenOf(plot), 100, 150);
    };

    const QColor wide = replayThrough(recording.frame());
    QCOMPARE(fallback.rasterCount(), 1);

    // Twice the resolution over the same pixels: the fill's gradient is squeezed, so the pixel's
    // colour changes while the cropped bounds keep their rect.
    plot->xAxis->setRange(0, 200);
    plot->replot();
    waitUntilSettled(*plot);
    QCPDrawContext zoomed(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    const QColor squeezed = replayThrough(zoomed.frame());
    QCOMPARE(fallback.rasterCount(), 2);
    QVERIFY2(squeezed != wide,
             qPrintable(QStringLiteral("the zoom re-used the old bitmap: %1 then %2")
                            .arg(wide.name(), squeezed.name())));
}

// A shape clipped by the viewport keeps its image across a pan: the image is drawn shifted by the
// pan delta, so the pixels still say where the shape moved.
void TestRepaint::clippedFallbackFollowsTheShape()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPDrawContext recording(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    // A U wider than the viewport, with its concavity at widget x 150..250.
    const std::vector<QCP::Position> points { QCP::Data { -200, 50 }, QCP::Data { 600, 50 },
                                              QCP::Data { 600, 250 }, QCP::Data { 250, 250 },
                                              QCP::Data { 250, 100 }, QCP::Data { 150, 100 },
                                              QCP::Data { 150, 250 }, QCP::Data { -200, 250 } };
    recording.polygon(points, QPen(Qt::NoPen), QBrush(QColor(20, 160, 80)));

    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    const auto replayThrough = [&](const QCPDrawFrame& frame)
    {
        layer->clear();
        qcpReplayWithRhi(recording.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                         frame, cache, fallback, plot->bufferDevicePixelRatio(),
                         plot->rhiOutputSize());
        return screenOf(plot);
    };

    const QColor before = pixelAt(plot, replayThrough(recording.frame()), 100, 150);
    QVERIFY2(before.green() > 120 && before.red() < 90,
             qPrintable(QStringLiteral("the fill is missing at pixel 100: %1").arg(before.name())));

    // The same width, moved right: the shape slides 80 pixels left, so pixel 100 enters the
    // concavity. The image is kept and drawn shifted, not rasterised again.
    plot->xAxis->setRange(80, 480);
    plot->replot();
    waitUntilSettled(*plot);
    QCPDrawContext moved(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    const QColor after = pixelAt(plot, replayThrough(moved.frame()), 100, 150);
    QVERIFY2(fallback.rasterCount() == 1, "the pan re-rasterised the image instead of shifting it");
    QVERIFY2(
        after.red() > 200 && after.green() > 200 && after.blue() > 200,
        qPrintable(
            QStringLiteral("pixel 100 left the shape but is still filled: %1").arg(after.name())));
}

// The command a recording destroyed had the address its successor now holds: the second image must
// be its own, not the first's.
void TestRepaint::twoRecordingsDoNotShareAnImage()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    // The context is created and destroyed inside the call: the next one gets its freed memory.
    const auto replayInNewRecording = [&](const QColor& colour)
    {
        QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
        context.rect(QCP::Data { 60, 60 }, QCP::Data { 340, 240 }, QPen(Qt::NoPen),
                     flatGradientBrush(colour));
        layer->clear();
        qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                         context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                         plot->rhiOutputSize());
        return pixelAt(plot, screenOf(plot), 200, 150);
    };

    const QColor first = replayInNewRecording(Qt::red);
    QCOMPARE(fallback.rasterCount(), 1);
    QVERIFY2(first.red() > 180 && first.green() < 80,
             qPrintable(QStringLiteral("the first recording is not red: %1").arg(first.name())));

    const QColor second = replayInNewRecording(Qt::green);
    QCOMPARE(fallback.rasterCount(), 2);
    QVERIFY2(second.green() > 120 && second.red() < 80,
             qPrintable(QStringLiteral("the second recording shows the first one's image: %1")
                            .arg(second.name())));
}

// Every image of a layer carries its own rect in a uniform slot: two of them in one recording do
// not land on top of each other.
void TestRepaint::eachRasterisedCommandDrawsAtItsPlace()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    context.rect(QCP::Data { 60, 60 }, QCP::Data { 160, 240 }, QPen(Qt::NoPen),
                 flatGradientBrush(QColor(220, 40, 40)));
    context.rect(QCP::Data { 240, 60 }, QCP::Data { 340, 240 }, QPen(Qt::NoPen),
                 flatGradientBrush(QColor(40, 160, 40)));

    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());
    QCOMPARE(int(layer->imageDrawEntries().size()), 2);

    const QImage frame = screenOf(plot);
    const QColor left = pixelAt(plot, frame, 110, 150);
    const QColor right = pixelAt(plot, frame, 290, 150);
    QVERIFY2(left.red() > 150 && left.green() < 90,
             qPrintable(QStringLiteral("the first image is not in its box: %1").arg(left.name())));
    QVERIFY2(right.green() > 120 && right.red() < 90,
             qPrintable(QStringLiteral("the second image left its box: %1").arg(right.name())));
}

// A layer whose image pipeline failed to build cannot take one more image: the one predicate the
// replay asks must say so, and the painter pass paints the command.
void TestRepaint::brokenImagePipelineFallsBackToThePainter()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    context.rect(QCP::Data { 60, 60 }, QCP::Data { 340, 240 }, QPen(Qt::NoPen), gradientBrush());

    layer->clear();
    layer->breakImagePipelineForTest();
    QVERIFY2(!layer->canAddImage(), "a broken image pipeline still takes an image");

    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());
    QVERIFY2(layer->imageDrawEntries().isEmpty(), "the layer took an image it cannot draw");
    QVERIFY2(fallback.painterHandled(context.drawList().id, 0),
             "the painter did not get the command the layer refused");

    QImage painted(plot->rhiOutputSize(), QImage::Format_ARGB32_Premultiplied);
    painted.fill(Qt::white);
    painted.setDevicePixelRatio(plot->bufferDevicePixelRatio()); // the layer's buffer: device size
    {
        QCPPainter painter(&painted);
        qcpReplayWithPainter(context.drawList(), painter, context.frame(),
                             QCPReplayKinds::PainterOnly, &fallback);
    }
    const QColor colour = pixelAt(plot, painted, 200, 150);
    QVERIFY2(
        colour.red() + colour.green() + colour.blue() < 720,
        qPrintable(
            QStringLiteral("the painter pass skipped the refused command: %1").arg(colour.name())));
}

// The image left the layer: its texture must not sit on the GPU for the rest of the plot's life,
// and the frame that draws no image at all is the one that has to notice.
void TestRepaint::unusedFallbackTexturesAreReleased()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPDrawContext withImage(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    withImage.rect(QCP::Data { 60, 60 }, QCP::Data { 340, 240 }, QPen(Qt::NoPen), gradientBrush());
    const auto line = std::make_shared<const std::vector<QPointF>>(
        std::vector<QPointF> { { 60, 150 }, { 340, 150 } });
    QCPDrawContext withoutImage(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    withoutImage.polyline(line, QPen(Qt::blue, 4));

    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    const auto replay = [&](const QCPDrawContext& context)
    {
        layer->clear();
        qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                         context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                         plot->rhiOutputSize());
        return screenOf(plot);
    };

    QVERIFY(!replay(withImage).isNull());
    QCOMPARE(layer->imageTextureCount(), 1);

    // A frame with no image at all: the sweep is not behind the image path.
    QVERIFY(!replay(withoutImage).isNull());
    QCOMPARE(layer->imageTextureCount(), 0);
}

namespace
{
//! A 2x1 image: the left texel red, the right one blue.
QImage redBlueImage()
{
    QImage image(2, 1, QImage::Format_ARGB32_Premultiplied);
    image.setPixelColor(0, 0, QColor(220, 30, 30));
    image.setPixelColor(1, 0, QColor(30, 60, 220));
    return image;
}

bool pureRed(const QColor& colour)
{
    return colour.red() > 150 && colour.blue() < 100;
}

bool pureBlue(const QColor& colour)
{
    return colour.blue() > 150 && colour.red() < 100;
}

//! An item whose whole recording is one image command: the plot's own replays then carry it, on
//! screen and in an export, exactly as a plottable's recording would.
class ImageItem : public QCPItem
{
public:
    ImageItem(const QCP::Position& a, const QCP::Position& b, const QImage& image,
              const QRectF& source = { }, bool smooth = false)
            : QCPItem()
            , m_a(a)
            , m_b(b)
            , m_image(image)
            , m_source(source)
            , m_smooth(smooth)
    {
        // An item with no position reports no extent, and the index then never asks it to draw.
        createPosition(QStringLiteral("anchor"))->set(QCP::Data { 45, 100 });
    }


    void draw(QCPDrawContext& context) const override
    {
        context.image(m_a, m_b, m_image, m_source, m_smooth);
    }

private:
    QCP::Position m_a;
    QCP::Position m_b;
    QImage m_image;
    QRectF m_source;
    bool m_smooth;
};
} // namespace

// An image whose two corners are data is the layer's own textured quad: one image entry, and
// nothing left for the painter pass to draw.
void TestRepaint::anImageIsAGpuCommand()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot); // data units are widget pixels
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    context.image(QCP::Data { 100, 100 }, QCP::Data { 300, 200 }, redBlueImage());

    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());

    QCOMPARE(int(layer->imageDrawEntries().size()), 1);
    QVERIFY(layer->drawEntries().isEmpty());
    QVERIFY2(!fallback.painterHandled(context.drawList().id, 0),
             "a data image is a GPU command, not a rasterised one");
    // The corners are kept as recorded: a is where the top-left texel lands, even below b.
    const double dpr = plot->bufferDevicePixelRatio();
    const QRectF rect = layer->imageDrawEntries().first().pixelRect;
    const QPointF topLeft
        = qcpResolvePosition(context.frame(), QCP::Data { 100, 100 }); // data y 100
    const QPointF bottomRight
        = qcpResolvePosition(context.frame(), QCP::Data { 300, 200 }); // data y 200
    QCOMPARE(rect.top(), topLeft.y() * dpr);
    QCOMPARE(rect.left(), topLeft.x() * dpr);
    QCOMPARE(rect.bottom(), bottomRight.y() * dpr);
    QCOMPARE(rect.right(), bottomRight.x() * dpr);
    QVERIFY2(rect.height() < 0.0, "a is above b, and the quad keeps that order");
}

// A pan shifts the quad: the texture stays, and nothing is uploaded a second time.
void TestRepaint::aPannedImageIsNotUploadedAgain()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto item = plot->add<ImageItem>(QCP::Data { 100, 100 }, QCP::Data { 300, 200 }, redBlueImage());
    plot->replot();
    waitUntilSettled(*plot);
    auto* layer = Internals::plottableRhiLayer(*plot, item->layer());
    QVERIFY(layer);
    QCOMPARE(int(layer->imageDrawEntries().size()), 1);
    const int uploads = layer->imageUploads();
    QVERIFY2(uploads >= 1, "the first frame must upload the texture");
    const QRectF rect = layer->imageDrawEntries().first().pixelRect;
    const float offset = layer->imageDrawEntries().first().offsetX;

    plot->xAxis->setRange(10, 410);
    plot->replot();
    waitUntilSettled(*plot);

    QCOMPARE(int(layer->imageDrawEntries().size()), 1);
    QCOMPARE(layer->imageUploads(), uploads);
    QCOMPARE(layer->imageDrawEntries().first().pixelRect, rect);
    QVERIFY2(qAbs((layer->imageDrawEntries().first().offsetX - offset) + 10.0f) < 0.01f,
             "the quad must move with the data, by the pan");
    // And it is where the pan put it: data 110 is pixel 100 now, inside the red half.
    const QImage screen = screenOf(plot);
    QVERIFY(pureRed(pixelAt(plot, screen, 150, 150)));
}

// The corners keep their meaning on a reversed axis: a is the top-left texel, so the image mirrors
// instead of flipping back.
void TestRepaint::imageFollowsReversedAxes()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    plot->xAxis->setRangeReversed(true);
    plot->replot();
    waitUntilSettled(*plot);
    plot->add<ImageItem>(QCP::Data { 100, 100 }, QCP::Data { 400, 200 }, redBlueImage());
    plot->replot();
    waitUntilSettled(*plot);

    // a lands at widget x 300 and b at 0: the red texel is on the right half of the quad.
    const QImage screen = screenOf(plot);
    QVERIFY(pureRed(pixelAt(plot, screen, 250, 150)));
    QVERIFY(pureBlue(pixelAt(plot, screen, 50, 150)));

    const QImage exported = plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QVERIFY(pureRed(pixelAt(plot, exported, 250, 150)));
    QVERIFY(pureBlue(pixelAt(plot, exported, 50, 150)));
}

// The source rect names the texels to draw: a crop shows only them, stretched over the corners.
void TestRepaint::sourceRectCropsTheImage()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    QImage stripes(4, 1, QImage::Format_ARGB32_Premultiplied);
    stripes.setPixelColor(0, 0, QColor(220, 30, 30)); // red
    stripes.setPixelColor(1, 0, QColor(40, 180, 60)); // green
    stripes.setPixelColor(2, 0, QColor(40, 60, 220)); // blue
    stripes.setPixelColor(3, 0, QColor(20, 20, 20)); // black
    plot->add<ImageItem>(QCP::Data { 100, 100 }, QCP::Data { 300, 200 }, stripes, QRectF(1, 0, 2, 1));
    plot->replot();
    waitUntilSettled(*plot);

    // Green then blue across the whole quad, and neither the red nor the black texel in it.
    const QImage screen = screenOf(plot);
    QVERIFY(pixelAt(plot, screen, 150, 150).green() > 150);
    QVERIFY(pixelAt(plot, screen, 150, 150).red() < 100);
    QVERIFY(pureBlue(pixelAt(plot, screen, 250, 150)));
    QVERIFY(pixelAt(plot, screen, 105, 150).red() < 100);
}

// A smooth image interpolates between its texels, a non-smooth one does not.
void TestRepaint::smoothImageIsInterpolated()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    plot->add<ImageItem>(QCP::Data { 100, 200 }, QCP::Data { 300, 250 }, redBlueImage(), QRectF(),
                         true);
    plot->add<ImageItem>(QCP::Data { 100, 100 }, QCP::Data { 300, 150 }, redBlueImage());
    plot->replot();
    waitUntilSettled(*plot);

    const QImage screen = screenOf(plot);
    // Smooth, widget y 75 (data 225): the middle of the quad is a mix of both texels.
    const QColor mixed = pixelAt(plot, screen, 200, 75);
    QVERIFY2(mixed.red() > 80 && mixed.blue() > 80,
             qPrintable(QStringLiteral("the linear sampler did not mix: %1").arg(mixed.name())));
    QVERIFY2(!pureRed(mixed) && !pureBlue(mixed), "a smooth image must not pick one texel");
    // Nearest, widget y 175 (data 125): the texel either side of the middle boundary is pure.
    QVERIFY(pureRed(pixelAt(plot, screen, 190, 175)));
    QVERIFY(pureBlue(pixelAt(plot, screen, 210, 175)));
}

// An image the GPU cannot hold as a texture stays with the painter, whole and in place.
void TestRepaint::anImageTooBigForATextureIsPainted()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    const int limit = plot->rhi()->resourceLimit(QRhi::TextureSizeMax);
    QImage huge(limit + 1, 1, QImage::Format_ARGB32_Premultiplied);
    huge.fill(QColor(40, 180, 60));

    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    context.image(QCP::Data { 100, 100 }, QCP::Data { 300, 200 }, huge);
    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());

    QVERIFY(layer->imageDrawEntries().isEmpty());
    QVERIFY(fallback.painterHandled(context.drawList().id, 0));
}

namespace
{
//! The widths, in texels, of the images \a plot embeds in a PDF export.
QVector<int> embeddedImageWidths(const QByteArray& pdf)
{
    QVector<int> widths;
    for (int at = pdf.indexOf("/Subtype /Image"); at >= 0;
         at = pdf.indexOf("/Subtype /Image", at + 1))
    {
        const int start = pdf.indexOf("/Width ", at);
        if (start < 0)
            continue;
        int end = start + 7;
        while (end < pdf.size() && pdf.at(end) >= '0' && pdf.at(end) <= '9')
            ++end;
        widths.append(pdf.mid(start + 7, end - start - 7).toInt());
    }
    return widths;
}
} // namespace

// The upscale reaches three times the target rect's resolution, and stops there: a source already
// finer than that is not blown up needlessly.
void TestRepaint::vectorExportUpscaleFollowsTheTarget()
{
    QCOMPARE(qcp::vectorExportUpscaleFactor(QSizeF(900, 600), QSizeF(2, 1)), 3);
    QCOMPARE(qcp::vectorExportUpscaleFactor(QSizeF(200, 200), QSizeF(300, 300)), 2);
    QCOMPARE(qcp::vectorExportUpscaleFactor(QSizeF(200, 160), QSizeF(1000, 800)), 1);
    QCOMPARE(qcp::vectorExportUpscaleFactor(QSizeF(1000, 10), QSizeF(300, 300)), 3);
}

// A non-smooth image on a vectorised painter is upscaled three times first, as a colour map is, so
// a viewer resamples it without blurring a texel: the PDF carries a 6-wide raster, not a 2-wide.
void TestRepaint::vectorExportKeepsSharpCells()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    plot->add<ImageItem>(QCP::Data { 100, 100 }, QCP::Data { 300, 200 }, redBlueImage());
    plot->replot();
    waitUntilSettled(*plot);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/plot.pdf");
    QVERIFY(plot->savePdf(path, QCPExportOptions { .size = QSize(400, 300) }));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(embeddedImageWidths(file.readAll()), QVector<int> { 6 });
}

// Five images fit the command budget of one layer, though four is all a rasterised command gets.
void TestRepaint::fiveImagesOnOneLayerStayOnTheGpu()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    usePixelRanges(plot);
    auto* layer = Internals::plottableRhiLayer(*plot, plot->currentLayer());
    QVERIFY(layer);
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    for (int i = 0; i < 5; ++i)
    {
        QImage image(2, 1, QImage::Format_ARGB32_Premultiplied);
        image.setPixelColor(0, 0, QColor(20 + 40 * i, 200, 40));
        image.setPixelColor(1, 0, QColor(20 + 40 * i, 40, 200));
        context.image(QCP::Data { 10.0 + 70 * i, 40 }, QCP::Data { 60.0 + 70 * i, 90 }, image);
    }

    layer->clear();
    QCPResolveCache cache;
    qcp::QCPRasterFallback fallback;
    qcpReplayWithRhi(context.drawList(), *layer, *Internals::scatterRhiLayer(*plot, plot->currentLayer()),
                     context.frame(), cache, fallback, plot->bufferDevicePixelRatio(),
                     plot->rhiOutputSize());

    QCOMPARE(int(layer->imageDrawEntries().size()), 5);
    QCOMPARE(layer->imageTextureCount(), 5);
    for (int i = 0; i < 5; ++i)
        QVERIFY(!fallback.painterHandled(context.drawList().id, quint64(i)));
}

// The busy fade is a painter opacity the layer sets around a plottable's draw: the export's inline
// replay paints the GPU commands inside that save/restore, so it carries the fade too.
void TestRepaint::busyFadeCoversTheGpuCommandsInAnExport()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    // Bars record their rects: those are GPU commands, replayed inline with the painter ones.
    auto* bars = plot.add<QCPBars>().get();
    bars->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 0.5, 0.7, 0.4 });
    bars->setPen(QPen(Qt::black, 2));
    bars->setBrush(QColor(20, 40, 160));
    plot.xAxis->setRange(0, 4);
    plot.yAxis->setRange(0, 1);
    plot.layer(QStringLiteral("main"))->setMode(QCPLayer::lmLogical);
    plot.replot();

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto exportImage = [&](const QString& name)
    {
        const QString file = dir.filePath(name);
        return plot.savePng(file, QCPExportOptions { .size = QSize(400, 300) }) ? QImage(file) : QImage();
    };
    const QImage solid = exportImage(QStringLiteral("solid.png"));

    bars->setBusyShowDelay(std::chrono::milliseconds { 0 });
    bars->setBusy(true);
    QTest::qWait(5); // the busy state settles through the plottable's debounce timer
    plot.replot();
    QVERIFY2(bars->visuallyBusy(), "the bars are not in their busy state");
    const QImage faded = exportImage(QStringLiteral("faded.png"));

    const QPoint at(int(plot.xAxis->coordToPixel(2.0)), int(plot.yAxis->coordToPixel(0.3)));
    const int solidInk = solid.pixelColor(at).lightness();
    const int fadedInk = faded.pixelColor(at).lightness();
    QVERIFY2(solidInk < 120, "the bar is not drawn where the test looks");
    QVERIFY2(fadedInk > solidInk, "the busy fade does not cover the exported GPU commands");
}

namespace
{
//! What a CallOrderItem records, and in which order.
enum class CallOrderParts
{
    RectThenText,
    TextThenRect,
    Rect,
    Text,
    LineThenPainter,
    NineAlternations,
    TextWithABrushedBoxInTheMiddle,
    Fill,
    RectThenFill
};

void recordCallOrderRect(QCPDrawContext& context)
{
    context.rect(QCP::Data { 2.0, 0.15 }, QCP::Data { 8.0, 0.85 }, QPen(Qt::NoPen),
                 QBrush(QColor(220, 30, 30)));
}

void recordCallOrderText(QCPDrawContext& context)
{
    QCPTextStyle style;
    style.font = qcp::test::referenceFont(20);
    style.color = QColor(20, 20, 20);
    context.text(QCP::Data { 3.0, 0.72 }, QStringLiteral("MMMM"), style);
}

//! A painter callback filling everything its clip allows: the pixels at the clip's own edges tell
//! whether the slice clips it like the buffer does.
void recordCallOrderFill(QCPDrawContext& context)
{
    context.painter(
        [](QCPPainter& painter, const QCPTransform&)
        { painter.fillRect(QRectF(-100, -100, 1000, 1000), QColor(20, 160, 40)); });
}

//! A brushed text box centred on its anchor: a painter-only command that hides what lies under it,
//! where the glyphs alone would leave a sample point between two of them.
void recordCallOrderTextBox(QCPDrawContext& context)
{
    QCPTextStyle style;
    style.font = qcp::test::referenceFont(20);
    style.color = QColor(20, 20, 20);
    style.alignment = Qt::AlignCenter;
    style.brush = QBrush(QColor(20, 160, 40));
    context.text(QCP::Data { 5.0, 0.5 }, QStringLiteral("MMMM"), style);
}

//! Records what \a parts names: the rect and the text in one or the other order, alone, or pairs
//! of them enough to pass the slice cap.
void recordCallOrder(QCPDrawContext& context, CallOrderParts parts)
{
    switch (parts)
    {
        case CallOrderParts::RectThenText:
            recordCallOrderRect(context);
            recordCallOrderText(context);
            break;
        case CallOrderParts::TextThenRect:
            recordCallOrderText(context);
            recordCallOrderRect(context);
            break;
        case CallOrderParts::Rect:
            recordCallOrderRect(context);
            break;
        case CallOrderParts::Text:
            recordCallOrderText(context);
            break;
        case CallOrderParts::LineThenPainter:
            context.line(QCP::Data { 2.0, 0.5 }, QCP::Data { 8.0, 0.5 },
                         QPen(QColor(20, 40, 160), 6.0));
            context.painter([](QCPPainter& painter, const QCPTransform&)
                            { painter.fillRect(QRectF(150, 100, 80, 80), QColor(20, 160, 40)); });
            break;
        case CallOrderParts::NineAlternations:
            for (int pair = 0; pair < 9; ++pair)
            {
                recordCallOrderRect(context);
                recordCallOrderText(context);
            }
            break;
        case CallOrderParts::TextWithABrushedBoxInTheMiddle:
            recordCallOrderTextBox(context);
            break;
        case CallOrderParts::Fill:
            recordCallOrderFill(context);
            break;
        case CallOrderParts::RectThenFill:
            recordCallOrderRect(context);
            recordCallOrderFill(context);
            break;
    }
}

//! One recording whose call order decides what a replay paints last: a filled rect, a text over it,
//! or a line a painter callback covers.
class CallOrderItem : public QCPItemRect
{
public:
    using QCPItemRect::QCPItemRect;

    CallOrderParts parts = CallOrderParts::RectThenText;

protected:
    void draw(QCPDrawContext& context) const override { recordCallOrder(context, parts); }
};

//! The same recording on a plottable, which a layer may translate instead of repainting.
class CallOrderPlottable : public PendingStub
{
public:
    using PendingStub::PendingStub;

    CallOrderParts parts = CallOrderParts::RectThenText;

    bool hasPendingData() const override { return false; }

    void draw(QCPDrawContext& context) const override { recordCallOrder(context, parts); }
};

//! A plottable whose recording moves with the data, so its layer may translate it instead of
//! painting it again on a pan.
class DataRectPlottable : public PendingStub
{
public:
    using PendingStub::PendingStub;

    bool hasPendingData() const override { return false; }

    void draw(QCPDrawContext& context) const override
    {
        context.rect(QCP::Data { 2.0, 0.2 }, QCP::Data { 8.0, 0.8 }, QPen(Qt::NoPen),
                     QBrush(QColor(220, 30, 30)));
    }
};

//! A plain layerable clipped to a rect of its own, as a layerable inside an axis rect is.
class ClippedHook : public QCPLayerable
{
public:
    using QCPLayerable::QCPLayerable;

    QRect clip;

protected:
    QRect clipRect() const override { return clip; }

    void applyDefaultAntialiasingHint(QCPPainter*) const override { }

    void draw(QCPPainter* painter) override
    {
        painter->fillRect(QRectF(clip).adjusted(20, 20, -20, -20), QColor(20, 160, 40));
    }
};

//! The pixels darker than any red on the whole frame: one count per copy of the text, wherever it is.
int darkPixels(const QImage& image)
{
    int ink = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y).lightness() < 120)
                ++ink;
    return ink;
}

//! The bounding box of the pixels a green fill painted, whichever pass painted them.
QRect greenExtent(const QImage& image)
{
    QRect extent;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor pixel = image.pixelColor(x, y);
            if (pixel.green() > 120 && pixel.red() < 100)
                extent = extent.isNull() ? QRect(x, y, 1, 1) : extent.united(QRect(x, y, 1, 1));
        }
    return extent;
}

void prepareCallOrderPlot(QCustomPlot& plot)
{
    plot.resize(400, 300);
    QFont font = qcp::test::referenceFont();
    font.setPixelSize(10);
    plot.setFont(font);
    for (QCPAxis* axis : plot.axisRect()->axes())
    {
        axis->setTickLabelFont(font);
        axis->setLabelFont(font);
    }
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 1);
}

//! The pixels inside the rect that are darker than any red: the text's ink, when it is over it.
int textInkInsideTheRect(const QCustomPlot& plot, const QImage& image)
{
    const QPointF corner(plot.xAxis->coordToPixel(2.2), plot.yAxis->coordToPixel(0.8));
    const QPointF opposite(plot.xAxis->coordToPixel(7.8), plot.yAxis->coordToPixel(0.2));
    const QRect area = QRectF(corner, opposite).normalized().toRect();
    int ink = 0;
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
            if (image.rect().contains(x, y) && image.pixelColor(x, y).lightness() < 120)
                ++ink;
    return ink;
}
} // namespace

// C-4: a recording replays in call order, so a text recorded after a rect paints over it, and a
// text recorded before the rect is covered by it. Both are exports: the GPU side is checked by the
// repaint tests.
void TestRepaint::anExportStacksACallOrderInsideOneRecording()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto inkOf = [&dir](CallOrderParts parts)
    {
        QCustomPlot plot;
        prepareCallOrderPlot(plot);
        auto item = plot.add<CallOrderItem>();
        item->parts = parts;
        plot.replot();
        const QImage image = exportWith(plot, QStringLiteral("toPixmap"), dir.path());
        return textInkInsideTheRect(plot, image);
    };

    QVERIFY2(inkOf(CallOrderParts::RectThenText) > 20,
             "the text recorded after the rect is not drawn over it");
    QCOMPARE(inkOf(CallOrderParts::TextThenRect), 0);
}

// Two items on one layer stack in the order they were added, each recording in call order.
void TestRepaint::anExportStacksTwoItemsInAddOrder()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto inkOf = [&dir](bool textAddedLast)
    {
        QCustomPlot plot;
        prepareCallOrderPlot(plot);
        auto first = plot.add<CallOrderItem>();
        auto second = plot.add<CallOrderItem>();
        first->parts = textAddedLast ? CallOrderParts::Rect : CallOrderParts::Text;
        second->parts = textAddedLast ? CallOrderParts::Text : CallOrderParts::Rect;
        plot.replot();
        const QImage image = exportWith(plot, QStringLiteral("toPixmap"), dir.path());
        return textInkInsideTheRect(plot, image);
    };

    QVERIFY2(inkOf(true) > 20, "the text item added last is not drawn over the rect item");
    QCOMPARE(inkOf(false), 0);
}

// A painter() callback recorded after a line covers it, in an export as on screen.
void TestRepaint::anExportDrawsAPainterCallbackOverAPolyline()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QCustomPlot plot;
    prepareCallOrderPlot(plot);
    auto item = plot.add<CallOrderItem>();
    item->parts = CallOrderParts::LineThenPainter;
    plot.replot();

    const QImage image = exportWith(plot, QStringLiteral("toPixmap"), dir.path());
    const QPoint onTheLine(190, qRound(plot.yAxis->coordToPixel(0.5)));
    const QColor covered = image.pixelColor(onTheLine);
    QVERIFY2(covered.green() > 120 && covered.red() < 100,
             qPrintable(QStringLiteral("the painter callback did not cover the line: %1,%2,%3")
                            .arg(covered.red())
                            .arg(covered.green())
                            .arg(covered.blue())));
}

// The same three scenes on the screen: a frame read back from the QRhi buffer must stack them like
// an export does.
void TestRepaint::aScreenStacksACallOrderInsideOneRecording()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto item = plot->add<CallOrderItem>();
    item->parts = CallOrderParts::RectThenText;
    plot->replot();
    QVERIFY2(textInkInsideTheRect(*plot, screenOf(plot)) > 20,
             "the text recorded after the rect is not drawn over it on the screen");
    item->parts = CallOrderParts::TextThenRect;
    // A recording is what the library keeps: the member it reads changed behind its back.
    item->update();
    plot->replot();
    QCOMPARE(textInkInsideTheRect(*plot, screenOf(plot)), 0);
}

void TestRepaint::aScreenStacksTwoItemsInAddOrder()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto rect = plot->add<CallOrderItem>();
    rect->parts = CallOrderParts::Rect;
    auto text = plot->add<CallOrderItem>();
    text->parts = CallOrderParts::Text;
    plot->replot();
    QVERIFY2(textInkInsideTheRect(*plot, screenOf(plot)) > 20,
             "the text item added last is not drawn over the rect item on the screen");
    plot->removeItem( rect );
    plot->replot();
    auto over = plot->add<CallOrderItem>();
    over->parts = CallOrderParts::Rect;
    plot->replot();
    QCOMPARE(textInkInsideTheRect(*plot, screenOf(plot)), 0);
}

void TestRepaint::aScreenDrawsAPainterCallbackOverAPolyline()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto item = plot->add<CallOrderItem>();
    item->parts = CallOrderParts::LineThenPainter;
    plot->replot();
    const QImage image = screenOf(plot);
    const QColor covered = image.pixelColor(190, int(plot->yAxis->coordToPixel(0.5)));
    QVERIFY2(covered.green() > 120 && covered.red() < 100,
             qPrintable(QStringLiteral(
                            "the painter callback did not cover the line on the screen: %1,%2,%3")
                            .arg(covered.red())
                            .arg(covered.green())
                            .arg(covered.blue())));
}

// A recording with no painter-only command keeps today's path: no slice, no extra image.
void TestRepaint::aRecordingWithoutPainterCommandsTakesNoImageSlot()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto item = plot->add<CallOrderItem>();
    item->parts = CallOrderParts::Rect;
    plot->replot();
    // The item's own layer, not the one a new object would join: items default to "annotations".
    QCPPlottableRhiLayer* layer = qcp::gpuLayer(plot, item->layer(), false);
    QVERIFY(layer);
    const int plain = layer->imageDrawEntries().size();
    // A rect alone is GPU geometry: no image, and no slice to hold one.
    QCOMPARE(plain, 0);
    QCOMPARE(layer->sliceImageCount(), 0);
    item->parts = CallOrderParts::RectThenText;
    // A recording is what the library keeps: the member it reads changed behind its back.
    item->update();
    plot->replot();
    QVERIFY2(layer->imageDrawEntries().size() > plain,
             "the text after the rect must go to a slice of its own");
}

// C-5: a plain layerable paints in its layer's call order too. Added after a GPU rect, it covers it.
void TestRepaint::aScreenDrawsAPlainLayerableOverGpuContent()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto rect = plot->add<CallOrderItem>();
    rect->parts = CallOrderParts::Rect;
    const QPointF centre(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.5));
    const QColor green(20, 160, 40);
    auto* hook = new DrawHook(plot, rect->layer()->name());
    hook->onPaint = [centre, green](QCPPainter* painter)
    { painter->fillRect(QRectF(centre - QPointF(20, 20), QSizeF(40, 40)), green); };
    plot->replot();
    const QColor drawn = screenOf(plot).pixelColor(centre.toPoint());
    QVERIFY2(drawn.green() > 120 && drawn.red() < 100,
             qPrintable(QStringLiteral("the plain layerable is not over the GPU rect: %1,%2,%3")
                            .arg(drawn.red())
                            .arg(drawn.green())
                            .arg(drawn.blue())));
}

// Review Focus 1: a pan of a recording that holds a slice keeps the text over the rect, and leaves
// no copy of the previous frame behind.
void TestRepaint::aPanKeepsTheSliceOverItsContent()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto item = plot->add<CallOrderPlottable>();
    item->parts = CallOrderParts::RectThenText;
    plot->replot();
    waitUntilSettled(*plot);
    const QImage before = screenOf(plot);
    QVERIFY2(textInkInsideTheRect(*plot, before) > 20,
             "the text recorded after the rect is not drawn over it before the pan");
    const int inkBefore = darkPixels(before);
    // One unit of pan: the frame moves a tenth of the axis rect, which a layer may express by
    // translating its buffer. The slice holds viewport pixels, so it has to be painted again.
    plot->xAxis->setRange(1.0, 11.0);
    plot->replot();
    waitUntilSettled(*plot);
    const QImage after = screenOf(plot);
    QVERIFY2(textInkInsideTheRect(*plot, after) > 20,
             "the text is no longer over the rect after the pan");
    QVERIFY2(darkPixels(after) <= inkBefore * 3 / 2,
             "the pan left a copy of the previous frame behind");
}

// A recording that interleaves more painter runs than a layer has slices left is not split across
// stacking levels: it goes whole, one submission then all its painter content in one slice, so its
// last label still shows over its own rect.
void TestRepaint::anInterleavedRecordingPastTheCapIsNotSplit()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto item = plot->add<CallOrderItem>();
    item->parts = CallOrderParts::NineAlternations;
    static int warnings = 0;
    warnings = 0;
    const QtMessageHandler previous = qInstallMessageHandler(
        +[](QtMsgType type, const QMessageLogContext&, const QString& message)
        {
            if (type == QtDebugMsg && message.contains(QStringLiteral("painter slices in one layer")))
                ++warnings;
        });
    plot->replot();
    plot->replot();
    qInstallMessageHandler(previous);
    // One slice holds all nine labels, so the cap is not reached at all.
    QCOMPARE(warnings, 0);
    const QImage frame = screenOf(plot);
    QVERIFY2(textInkInsideTheRect(*plot, frame) > 20,
             "the labels past the cap went under the rects of their own recording");
    const QPointF centre(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.5));
    QVERIFY2(frame.pixelColor(centre.toPoint()).red() > 120, "the rects are lost past the cap");
}

// The cap spent by other drawables first: a recording that finds no slice left at all is painted
// whole into the buffer, under the GPU content, with one warning per layer.
void TestRepaint::aSpentSliceCapPaintsTheWholeRecordingIntoTheBuffer()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    for (int earlier = 0; earlier < QCPPlottableRhiLayer::kMaxSlices; ++earlier)
    {
        auto item = plot->add<CallOrderItem>();
        item->parts = CallOrderParts::RectThenText;
    }
    auto item = plot->add<CallOrderItem>();
    item->parts = CallOrderParts::NineAlternations;
    static int warnings = 0;
    warnings = 0;
    const QtMessageHandler previous = qInstallMessageHandler(
        +[](QtMsgType type, const QMessageLogContext&, const QString& message)
        {
            if (type == QtDebugMsg && message.contains(QStringLiteral("painter slices in one layer")))
                ++warnings;
        });
    plot->replot();
    plot->replot();
    qInstallMessageHandler(previous);
    QCOMPARE(warnings, 1);
    // Everything is still drawn: the rects of the recording are on the frame.
    const QImage frame = screenOf(plot);
    const QPointF centre(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.5));
    QVERIFY2(frame.pixelColor(centre.toPoint()).red() > 120,
             "the rects are lost when the layer has no slice left");
}

// A pass that needs fewer slices gives back the images of the ones it no longer opens: a layer keeps
// what its last frame used, not the high-water mark of every frame before it.
void TestRepaint::aPassReleasesTheSlicesItNoLongerNeeds()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto first = plot->add<CallOrderItem>();
    first->parts = CallOrderParts::RectThenText;
    auto second = plot->add<CallOrderItem>();
    second->parts = CallOrderParts::RectThenText;
    plot->replot();
    QCPLayer* layer = first->layer();
    QVERIFY(layer);
    QCOMPARE(int(layer->mSliceImages.size()), 2);
    first->parts = CallOrderParts::Rect;
    second->parts = CallOrderParts::Rect;
    // A recording is what the library keeps: the member it reads changed behind its back.
    first->update();
    second->update();
    plot->replot();
    QCOMPARE(int(layer->mSliceImages.size()), 0);
}

// P-5: markers live on the scatter layer, one pass above their plottable's layer, so they stay over
// its buffer, its GPU quads and its painter slices alike.
void TestRepaint::aMarkerStaysOverTheSliceOfItsLayer()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    QCPGraph* graph = plot->addGraph();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, QColor(20, 40, 160),QCP::PixelLength { 20 }));
    graph->setData(QVector<double> { 5.0 }, QVector<double> { 0.5 });
    auto rect = plot->add<CallOrderItem>();
    rect->parts = CallOrderParts::Rect;
    rect->setLayer(graph->layer()); // the rect is recorded after the marker, on the same layer
    plot->replot();
    const QPointF centre(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.5));
    const QColor drawn = screenOf(plot).pixelColor(centre.toPoint());
    QVERIFY2(drawn.blue() > 120 && drawn.red() < 100,
             qPrintable(QStringLiteral("the marker is under the rect recorded after it: %1,%2,%3")
                            .arg(drawn.red())
                            .arg(drawn.green())
                            .arg(drawn.blue())));
}

// M1: an export keeps a layer's markers above its painter content, as the screen does: one pass
// over the layer's content without them, then the markers on top.
void TestRepaint::anExportKeepsTheMarkersOverThePainterContent()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    QCPGraph* graph = plot->addGraph();
    graph->setLineStyle(QCPGraph::lsNone);
    graph->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, QColor(20, 40, 160),QCP::PixelLength { 20 }));
    graph->setData(QVector<double> { 5.0 }, QVector<double> { 0.5 });
    auto text = plot->add<CallOrderItem>();
    text->parts = CallOrderParts::TextWithABrushedBoxInTheMiddle;
    text->setLayer(graph->layer()); // recorded after the marker, on the same layer
    plot->replot();
    const QPointF centre(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.5));
    const QColor onScreen = screenOf(plot).pixelColor(centre.toPoint());
    QVERIFY2(onScreen.blue() > 120 && onScreen.red() < 100,
             "the marker is not over the text on the screen");
    const QColor exported = plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().pixelColor(centre.toPoint());
    QVERIFY2(exported.blue() > 120 && exported.red() < 100,
             qPrintable(QStringLiteral("the export puts the text over the marker: %1,%2,%3")
                            .arg(exported.red())
                            .arg(exported.green())
                            .arg(exported.blue())));
}

// C1: an export of a shown plot stacks like the screen. On screen a plain layerable is pixels of a
// slice; the export has to paint it into its own painter, and leave the screen's frame alone.
void TestRepaint::anExportKeepsAPlainLayerableOfAShownPlot()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto rect = plot->add<CallOrderItem>();
    rect->parts = CallOrderParts::Rect;
    const QPointF centre(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.5));
    const QColor green(20, 160, 40);
    auto* hook = new DrawHook(plot, rect->layer()->name());
    hook->onPaint = [centre, green](QCPPainter* painter)
    { painter->fillRect(QRectF(centre - QPointF(20, 20), QSizeF(40, 40)), green); };
    plot->replot();
    const QColor onScreen = screenOf(plot).pixelColor(centre.toPoint());
    QVERIFY2(onScreen.green() > 120 && onScreen.red() < 100,
             "the plain layerable is not over the GPU rect on the screen");
    QCPPlottableRhiLayer* layer = qcp::gpuLayer(plot, rect->layer(), false);
    QVERIFY(layer);
    const int slices = layer->sliceImageCount();
    const QImage exported = plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const QColor inExport = exported.pixelColor(centre.toPoint());
    QVERIFY2(inExport.green() > 120 && inExport.red() < 100,
             qPrintable(QStringLiteral("the export lost the plain layerable: %1,%2,%3")
                            .arg(inExport.red())
                            .arg(inExport.green())
                            .arg(inExport.blue())));
    QCOMPARE(layer->sliceImageCount(), slices);
}

// C2: a child that paints into a slice another child opened takes its own state, not the opener's:
// the text recorded after the plain layerable is not clipped away by it.
void TestRepaint::aSliceTakesTheStateOfEachChild()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto rect = plot->add<CallOrderItem>();
    rect->parts = CallOrderParts::Rect;
    auto* hook = new DrawHook(plot, rect->layer()->name());
    hook->onPaint = [](QCPPainter* painter)
    { painter->fillRect(QRectF(2, 2, 6, 6), QColor(20, 160, 40)); };
    auto text = plot->add<CallOrderItem>();
    text->parts = CallOrderParts::Text;
    plot->replot();
    QVERIFY2(textInkInsideTheRect(*plot, screenOf(plot)) > 20,
             "the text after the plain layerable is clipped away in its slice");
}

// C2: consecutive plain layerables with a clip rect each: the second is not clipped to the first's.
void TestRepaint::aSliceClipsEachChildToItsOwnRect()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto rect = plot->add<CallOrderItem>();
    rect->parts = CallOrderParts::Rect;
    const QRect viewport = plot->viewport();
    const QRect top(viewport.left(), viewport.top(), viewport.width(), viewport.height() / 2);
    const QRect bottom(viewport.left(), viewport.top() + viewport.height() / 2,
                       viewport.width(), viewport.height() / 2);
    auto* first = new ClippedHook(plot, rect->layer()->name());
    first->clip = top;
    auto* second = new ClippedHook(plot, rect->layer()->name());
    second->clip = bottom;
    plot->replot();
    const QImage screen = screenOf(plot);
    const QColor inTop = screen.pixelColor(top.center());
    QVERIFY2(inTop.green() > 120 && inTop.red() < 100,
             "the first plain layerable is not over the GPU rect in its half");
    const QColor inBottom = screen.pixelColor(bottom.center());
    QVERIFY2(inBottom.green() > 120 && inBottom.red() < 100,
             "the second plain layerable is clipped to the first one's rect");
}

// C2: the busy fade of a plottable fades its own painter content in the slice, and stops at the
// next child: a layerable after it paints at full strength.
void TestRepaint::aSliceFadesOnlyItsOwnChild()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto busy = plot->add<CallOrderPlottable>();
    busy->parts = CallOrderParts::RectThenText;
    busy->setBusyShowDelay(std::chrono::milliseconds { 0 });
    busy->setBusy(true);
    QTest::qWait(5); // the busy state settles through the plottable's debounce timer
    const QPointF spot(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.05));
    const QColor ink(20, 20, 20);
    auto* hook = new DrawHook(plot, busy->layer()->name());
    hook->onPaint = [spot, ink](QCPPainter* painter)
    { painter->fillRect(QRectF(spot - QPointF(4, 4), QSizeF(8, 8)), ink); };
    plot->replot();
    QVERIFY2(busy->visuallyBusy(), "the plottable is not in its busy state");
    const int lightness = screenOf(plot).pixelColor(spot.toPoint()).lightness();
    QVERIFY2(lightness < 60,
             qPrintable(QStringLiteral("the next child inherits the busy fade: lightness %1")
                            .arg(lightness)));
}

// B6: a slice is a picture of the viewport, so a layer holding one is painted again on a pan, not
// translated - even when the content under it moves with the data.
void TestRepaint::aSliceIsNotTranslatedOnAPan()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto data = plot->add<DataRectPlottable>();
    const QColor green(20, 160, 40);
    auto* hook = new DrawHook(plot, data->layer()->name());
    // A layerable that paints where the data is: its pixels depend on the frame's transform.
    hook->onPaint = [plot, green](QCPPainter* painter)
    {
        const QPointF at(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.5));
        painter->fillRect(QRectF(at - QPointF(5, 5), QSizeF(10, 10)), green);
    };
    plot->replot();
    waitUntilSettled(*plot);
    const QPointF before(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.5));
    QVERIFY2(screenOf(plot).pixelColor(before.toPoint()).green() > 120,
             "the plain layerable is not over the data point on the screen");
    plot->xAxis->setRange(1.0, 11.0);
    plot->replot();
    waitUntilSettled(*plot);
    const QImage after = screenOf(plot);
    const QPointF moved(plot->xAxis->coordToPixel(5.0), plot->yAxis->coordToPixel(0.5));
    QVERIFY2(after.pixelColor(moved.toPoint()).green() > 120,
             "the slice is no longer over its data point after the pan");
    QVERIFY2(!(after.pixelColor(before.toPoint()).green() > 120),
             "the pan left the slice where the old frame put it");
}

// I-N1: a drawable paints into a slice with the clip it has in the buffer. The slice takes the
// caller's transform before its clip, or the clip lands a pixel up-left of the buffer's.
void TestRepaint::aSliceClipsADrawableLikeTheBuffer()
{
    QWidget host;
    QCustomPlot* plot = shownGpuPlot(host);
    if (!plot)
        QSKIP("no QRhi on this platform");
    prepareCallOrderPlot(*plot);
    auto item = plot->add<CallOrderItem>();
    item->parts = CallOrderParts::Fill;
    plot->replot();
    // No GPU content before the callback: it paints into the buffer, under nothing.
    const QRect inBuffer = greenExtent(screenOf(plot));
    QVERIFY2(!inBuffer.isNull(), "the painter callback filled nothing on the screen");
    item->parts = CallOrderParts::RectThenFill;
    // A recording is what the library keeps: the member it reads changed behind its back.
    item->update();
    plot->replot();
    // The rect is under the opaque fill: the two frames differ only in the clip of the slice.
    const QRect inSlice = greenExtent(screenOf(plot));
    QVERIFY2(inSlice == inBuffer,
             qPrintable(QStringLiteral("the slice clips its drawable away from the buffer: %1,%2 "
                                       "%3x%4 instead of %5,%6 %7x%8")
                            .arg(inSlice.x())
                            .arg(inSlice.y())
                            .arg(inSlice.width())
                            .arg(inSlice.height())
                            .arg(inBuffer.x())
                            .arg(inBuffer.y())
                            .arg(inBuffer.width())
                            .arg(inBuffer.height())));
}
