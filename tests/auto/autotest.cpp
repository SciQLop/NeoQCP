#include "test-alignment-group/test-alignment-group.h"
#include "test-axis-base/test-axis-base.h"
#include "test-autoscale/test-autoscale.h"
#include "test-color-cycle/test-color-cycle.h"
#include "test-axis-ticker/test-axis-ticker.h"
#include "test-axis-ticker-log/test-axis-ticker-log.h"
#include "test-axis-ticker-symlog/test-axis-ticker-symlog.h"
#include "test-axisrect-grid/test-axisrect-grid.h"
#include "test-builder/test-builder.h"
#include "test-busy-indicator/test-busy-indicator.h"
#include "test-color-by-scalar/test-color-by-scalar.h"
#include "test-colormap/test-colormap.h"
#include "test-colormap-data/test-colormap-data.h"
#include "test-colorscale/test-colorscale.h"
#include "test-annotation/test-annotation.h"
#include "test-connector/test-connector.h"
#include "test-coordinate-system/test-coordinate-system.h"
#include "test-coords/test-coords.h"
#include "test-data-adapters/test-data-adapters.h"
#include "test-data-feed/test-data-feed.h"
#include "test-data-locator/test-data-locator.h"
#include "test-data-swap/test-data-swap.h"
#include "test-rows/test-rows.h"
#include "test-rows-feed/test-rows-feed.h"
#include "test-datasource/test-datasource.h"
#include "test-datasource2d/test-datasource2d.h"
#include "test-draw-context/test-draw-context.h"
#include "test-drawable/test-drawable.h"
#include "test-errorbar-geometry/test-errorbar-geometry.h"
#include "test-fill-between/test-fill-between.h"
#include "test-fill-geometry/test-fill-geometry.h"
#include "test-gestures/test-gestures.h"
#include "test-gradient-presets/test-gradient-presets.h"
#include "test-grid-rhi/test-grid-rhi.h"
#include "test-handle/test-handle.h"
#include "test-hidden-replot/test-hidden-replot.h"
#include "test-histogram1d/test-histogram-plottable.h"
#include "test-histogram1d/test-histogram1d.h"
#include "test-hit-rule/test-hit-rule.h"
#include "test-intervals/test-intervals.h"
#include "test-item-index/test-item-index.h"
#include "test-item-position/test-item-position.h"
#include "test-item-events/test-item-events.h"
#include "test-item-recording/test-item-recording.h"
#include "test-item-system/test-item-system.h"
#include "test-item-without-plot/test-item-without-plot.h"
#include "test-plottable-without-axes/test-plottable-without-axes.h"
#include "test-layer-removal/test-layer-removal.h"
#include "test-line-extruder/test-line-extruder.h"
#include "test-linked-axes/test-linked-axes.h"
#include "test-meta-surface/test-meta-surface.h"
#include "test-misuse/test-misuse.h"
#include "test-multi-column-source/test-multi-column-source.h"
#include "test-multi-column-source/test-row-summary.h"
#include "test-graph/test-graph.h"
#include "test-overlay/test-overlay.h"
#include "test-ownership/test-ownership.h"
#include "test-paintbuffer/test-paintbuffer.h"
#include "test-pipeline/test-pipeline.h"
#include "test-plottable-group/test-plottable-group.h"
#include "test-polar/test-polar.h"
#include "test-qcpaxisrect/test-qcpaxisrect.h"
#include "test-qcpbars/test-qcpbars.h"
#include "test-qcpcurve/test-qcpcurve.h"
#include "test-qcpfinancial/test-qcpfinancial.h"
#include "test-qcpgraph/test-qcpgraph.h"
#include "test-qcplayout/test-qcplayout.h"
#include "test-qcplegend/test-qcplegend.h"
#include "test-qcustomplot/test-qcustomplot.h"
#include "test-reference-m4e/test-reference-m4e.h"
#include "test-repaint/test-repaint.h"
#include "test-retire/test-retire.h"
#include "test-richtext/test-richtext.h"
#include "test-rspan/test-rspan.h"
#include "test-scale/test-scale.h"
#include "test-scatter-rhi/test-scatter-rhi.h"
#include "test-selection-model/test-selection-model.h"
#include "test-signal-delivery/test-signal-delivery.h"
#include "test-span-rhi/test-span-rhi.h"
#include "test-span/test-span.h"
#include "test-spatial-index/test-spatial-index.h"
#include "test-statisticalbox/test-statisticalbox.h"
#include "test-teardown/test-teardown.h"
#include "test-theme/test-theme.h"
#include "test-tick-label-cache/test-tick-label-cache.h"
#include "test-transform/test-transform.h"
#include "test-user-system/test-user-system.h"
#include "test-waterfall/test-waterfall.h"
#include "test-zoom-indicator/test-zoom-indicator.h"
#include "test-axis-tag/test-axis-tag.h"
#include "test-shortcuts-mpl/test-shortcuts-mpl.h"
#include "test-categories/test-categories.h"
#include "test-stacked-areas/test-stacked-areas.h"
#include "test-events/test-events.h"
#include "test-bubbles/test-bubbles.h"
#include "test-polar-bars/test-polar-bars.h"
#include "test-polar-colormap/test-polar-colormap.h"
#include "test-hexbin/test-hexbin.h"
#include "test-trianglemap/test-trianglemap.h"
#include "test-legend-placement/test-legend-placement.h"
#include "test-extras/test-extras.h"
#include "test-contour-labels/test-contour-labels.h"
#include "test-violin/test-violin.h"
#include "test-vector-field/test-vector-field.h"
#include "test-streamlines/test-streamlines.h"

#include "reference-image.h"

#include <QDir>
#include <QFontDatabase>
#include <QLocale>

static bool shouldRun(const char* name)
{
    const QByteArray only = qgetenv("QCP_TEST_CLASS");
    return only.isEmpty() || only == name;
}

// QCP_TEST_LOG_DIR also writes each class's results to <dir>/<class>.txt: QtTest output never
// shows on GitHub's Windows runners, so CI prints these files instead.
static QStringList testArguments(const char* name)
{
    QStringList args { QStringLiteral("auto-tests") };
    if (!qEnvironmentVariable("QCP_TEST_FUNCTION").isEmpty())
        args << qEnvironmentVariable("QCP_TEST_FUNCTION");
    const QString dir = qEnvironmentVariable("QCP_TEST_LOG_DIR");
    if (!dir.isEmpty())
        args << QStringLiteral("-o")
             << QStringLiteral("%1/%2.txt,txt").arg(dir, QLatin1String(name))
             << QStringLiteral("-o") << QStringLiteral("-,txt");
    return args;
}

// The reference pictures hold text, so every machine draws it with the same bundled font: the
// system's default sans differs from one machine to the next. The generic names the library and
// the tests ask for map to it too. Bold is bundled as well: a selected label asks for it, and
// Windows has no DejaVu Sans Bold to fall back on, so it emboldened the regular face.
static void useTheBundledFont()
{
    const QDir fonts(QCoreApplication::applicationDirPath()
                     + QStringLiteral("/../../../tests/auto/fonts"));
    const QString family = qcp::test::referenceFontFamily();
    for (const char* file : { "DejaVuSans.ttf", "DejaVuSans-Bold.ttf" })
    {
        const QString path = fonts.absoluteFilePath(QLatin1String(file));
        const int id = QFontDatabase::addApplicationFont(path);
        if (id < 0 || !QFontDatabase::applicationFontFamilies(id).contains(family))
            qFatal("could not load the test font %s", qPrintable(path));
    }
    for (const char* generic : { "Sans Serif", "Sans" })
        QFont::insertSubstitution(QLatin1String(generic), family);
    QApplication::setFont(qcp::test::referenceFont(9));
}

// Cocoa draws text with Core Text unless asked for FreeType, which renders the reference
// pictures' text on every other platform. Offscreen on macOS has no such choice.
static void useFreeTypeOnCocoa()
{
#ifdef Q_OS_MACOS
    const QByteArray platform = qgetenv("QT_QPA_PLATFORM");
    if (platform.isEmpty() || platform == "cocoa")
        qputenv("QT_QPA_PLATFORM", "cocoa:fontengine=freetype");
#endif
}

// A point is 1/72 inch on macOS (logical 72 dpi) and 1/96 elsewhere, so a font sized in points
// drew a quarter smaller there: the legends, the item texts and the colour scale labels of the
// reference pictures. The pictures are exports, whose text Qt sizes at its default dpi.
static void sizePointsLikeEveryPlatform()
{
    QCoreApplication::setAttribute(Qt::AA_Use96Dpi);
}

#define QCPTEST(t)                                                                                 \
    if (shouldRun(#t))                                                                             \
    {                                                                                              \
        t t##instance;                                                                             \
        failures += QTest::qExec(&t##instance, testArguments(#t));                                 \
    }

int main(int argc, char** argv)
{
    useFreeTypeOnCocoa();
    sizePointsLikeEveryPlatform();
    QApplication app(argc, argv);
    useTheBundledFont();
    // The tick labels follow the widget's locale, the system's by default: a machine set to a
    // French region wrote "0,8" where the reference pictures have "0.8".
    QLocale::setDefault(QLocale::c());
    if (qEnvironmentVariableIsEmpty("QCP_TEST_CLASS")
        && !qEnvironmentVariableIsEmpty("QCP_TEST_FUNCTION"))
    {
        qCritical(
            "QCP_TEST_FUNCTION needs QCP_TEST_CLASS: name the class the function belongs to.");
        return 2;
    }
    int failures = 0;

    QCPTEST(TestQCustomPlot);
    QCPTEST(TestQCPGraph);
    QCPTEST(TestQCPCurve);
    QCPTEST(TestQCPBars);
    QCPTEST(TestQCPFinancial);
    QCPTEST(TestColorMap);
    QCPTEST(TestColorMapData);
    QCPTEST(TestColorScale);
    QCPTEST(TestQCPLayout);
    QCPTEST(TestQCPLegend);
    QCPTEST(TestQCPAxisRect);
    QCPTEST(TestTickLabelCache);
    QCPTEST(TestRows);
    QCPTEST(TestRowsFeed);
    QCPTEST(TestLineExtruder);
    QCPTEST(TestDataSource);
    QCPTEST(TestDataSource2D);
    QCPTEST(TestTheme);
    QCPTEST(TestPaintBuffer);
    QCPTEST(TestMultiColumnSource);
    QCPTEST(TestRowSummary);
    QCPTEST(TestGraph);
    QCPTEST(TestFillGeometry);
    QCPTEST(TestFillBetween);
    QCPTEST(TestHistogram1D);
    QCPTEST(TestHistogramPlottable);
    QCPTEST(TestErrorBarGeometry);
    QCPTEST(TestDataAdapters);
    QCPTEST(TestDataLocator);
    QCPTEST(TestDataFeed);
    QCPTEST(TestRSpan);
    QCPTEST(TestScale);
    QCPTEST(TestSpan);
    QCPTEST(TestItemEvents);
    QCPTEST(TestItemRecording);
    QCPTEST(TestStatisticalBox);
    QCPTEST(TestWaterfall);
    QCPTEST(TestPipeline);
    QCPTEST(TestRichText);
    QCPTEST(TestOverlay);
    QCPTEST(TestGestures);
    QCPTEST(TestBusyIndicator);
    QCPTEST(TestDataSwap);
    QCPTEST(TestGridRhi);
    QCPTEST(TestScatterRhi);
    QCPTEST(TestSpanRhi);
    QCPTEST(TestItemPosition);
    QCPTEST(TestItemSystem);
    QCPTEST(TestItemWithoutPlot);
QCPTEST(TestPlottableWithoutAxes);
    QCPTEST(TestLayerRemoval);
    QCPTEST(TestHiddenReplot);
    QCPTEST(TestColorByScalar);
    QCPTEST(TestGradientPresets);
    QCPTEST(TestAxisTicker);
    QCPTEST(TestAxisTickerLog);
    QCPTEST(TestAxisTickerSymlog);
    QCPTEST(TestIntervals);
    QCPTEST(TestPlottableGroup);
    QCPTEST(TestMisuse);
    QCPTEST(TestTeardown);
    QCPTEST(TestRetire);
    QCPTEST(TestHandle);
    QCPTEST(TestLinkedAxes);
    QCPTEST(TestReferenceM4e);
    QCPTEST(TestAlignmentGroup);
    QCPTEST(TestAxisRectGrid);
    QCPTEST(TestOwnership);
    QCPTEST(TestSignalDelivery);
    QCPTEST(TestRepaint);
    QCPTEST(TestBuilder);
    QCPTEST(TestSpatialIndex);
    QCPTEST(TestItemIndex);
    QCPTEST(TestAnnotation);
    QCPTEST(TestConnector);
    QCPTEST(TestCoords);
    QCPTEST(TestCoordinateSystem);
    QCPTEST(TestTransform);
    QCPTEST(TestDrawContext);
    QCPTEST(TestDrawable);
    QCPTEST(TestHitRule);
    QCPTEST(TestSelectionModel);
    QCPTEST(TestPolar);
    QCPTEST(TestAxisBase);
    QCPTEST(TestAutoscale);
    QCPTEST(TestColorCycle);
    QCPTEST(TestUserSystem);
    QCPTEST(TestMetaSurface);
    QCPTEST(TestZoomIndicator);
    QCPTEST(TestAxisTag);
    QCPTEST(TestShortcutsMpl);
    QCPTEST(TestCategories);
    QCPTEST(TestStackedAreas);
    QCPTEST(TestEvents);
    QCPTEST(TestBubbles);
    QCPTEST(TestPolarBars);
    QCPTEST(TestPolarColorMap);
    QCPTEST(TestHexbin);
    QCPTEST(TestTriangleMap);
    QCPTEST(TestLegendPlacement);
    QCPTEST(TestExtras);
    QCPTEST(TestContourLabels);
    QCPTEST(TestViolin);
    QCPTEST(TestVectorField);
    QCPTEST(TestStreamlines);

    return failures == 0 ? 0 : 1;
}
