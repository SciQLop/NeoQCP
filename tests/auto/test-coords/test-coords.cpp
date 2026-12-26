#include "test-coords.h"

#include <coords.h>
#include <painting/draw-commands.h>
#include <painting/draw-context.h>
#include <misuse.h>
#include <qcustomplot.h>

#include <QDebug>
#include <cmath>
#include <compare>
#include <memory>
#include <random>
#include <type_traits>
#include <vector>

#include <limits>
using namespace QCP::Literals;

namespace
{
template <typename A, typename B>
concept Addable = requires(A a, B b) { a + b; };

template <typename A, typename B>
concept Subtractable = requires(A a, B b) { a - b; };

template <typename T, typename Arg>
concept SetTickLengthInTakes = requires(T& object, Arg arg) { object.setTickLengthIn(arg); };

template <typename T>
concept HasTickLengthPair = requires(T& object) { object.setTickLength(1, 2); };

template <typename T, typename Arg>
concept SetTickLabelPaddingTakes = requires(T& object, Arg arg) { object.setTickLabelPadding(arg); };

template <typename T, typename Arg>
concept IconTextPaddingTakes = requires(T& object, Arg arg) { object.setIconTextPadding(arg); };

template <typename T, typename Arg>
concept RowSpacingTakes = requires(T& object, Arg arg) { object.setRowSpacing(arg); };

template <typename T, typename Arg>
concept BarWidthTakes = requires(T& object, Arg arg) { object.setBarWidth(arg); };

template <typename T, typename Arg>
concept SetSizeTakes = requires(T& object, Arg arg) { object.setSize(arg); };

template <typename T, typename Arg>
concept SetWidthTakes = requires(T& object, Arg arg) { object.setWidth(arg); };

template <typename T, typename Arg>
concept SetLengthTakes = requires(T& object, Arg arg) { object.setLength(arg); };

template <typename T, typename Arg>
concept WhiskerWidthTakes = requires(T& object, Arg arg) { object.setWhiskerWidth(arg); };

template <typename T, typename... Args>
concept SetMinimumSizeTakes = requires(T& object, Args... args) { object.setMinimumSize(args...); };

template <typename T, typename... Args>
concept SetIconSizeTakes = requires(T& object, Args... args) { object.setIconSize(args...); };

template <typename T, typename... Args>
concept ComponentErrorBarsTakes = requires(T& object, Args... args) { object.setComponentErrorBars(args...); };

template <typename T, typename A>
concept SetTickLabelRotationTakes = requires(T& axis, A angle) { axis.setTickLabelRotation(angle); };

template <typename T, typename A>
concept SetRotationTakes = requires(T& item, A angle) { item.setRotation(angle); };

template <typename T, typename A>
concept SetAngleTakes = requires(T& axis, A angle) { axis.setAngle(angle); };

template <typename T, typename A>
concept WidthTypeTakes = requires(T& chart, A width) { chart.setWidthType(width); };

template <typename T, typename A>
concept SpacingTypeTakes = requires(T& group, A spacing) { group.setSpacingType(spacing); };

template <typename T, typename A>
concept CurveAnglesTake = requires(A angle) { T::curve(angle, angle); };

template <typename T, typename... A>
concept ToPixmapTakes = requires(T& plot, A... args) { plot.toPixmap(args...); };

template <typename T, typename... A>
concept SavePngTakes = requires(T& plot, A... args) { plot.savePng(QString(), args...); };

template <typename T, typename... A>
concept SetComponentFillTakes = requires(T& graph, A... args) { graph.setComponentFill(args...); };

template <typename T, typename... A>
concept AddDataTakes = requires(T& plottable, A... args) { plottable.addData(args...); };

template <typename T, typename A>
concept SetNumberFormatTakes = requires(T& axis, A format) { axis.setNumberFormat(format); };

template <typename T, typename A>
concept SetDataSwapDebounceTakes = requires(T& plot, A delay) { plot.setDataSwapDebounce(delay); };

template <typename T, typename A>
concept SetBusyShowDelayTakes = requires(T& plottable, A delay) { plottable.setBusyShowDelay(delay); };

// A laid-out plot: coordToPixel reads the axis rect, which only exists after one layout pass.
std::unique_ptr<QCustomPlot> layoutPlot()
{
    auto plot = std::make_unique<QCustomPlot>();
    plot->resize(640, 480);
    plot->replot();
    return plot;
}

bool nearlyEqual(double actual, double expected, double tolerance = 1e-9)
{
    if (qIsNaN(actual) || qIsNaN(expected))
        return qIsNaN(actual) && qIsNaN(expected);
    return qAbs(actual - expected) <= tolerance;
}

QPointF pixelsOf(const QCPTransform& transform, double key, double value)
{
    const QCP::Pixels pixel = transform.map(QCP::Data { key, value });
    return QPointF(pixel.x, pixel.y);
}

int gMisuses = 0;

void countMisuse(const char*, const char*) { ++gMisuses; }

int gMessages = 0;

QtMessageHandler gPreviousHandler = nullptr;

void countMessage(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg)
        ++gMessages;
    if (gPreviousHandler)
        gPreviousHandler(type, context, message);
}

constexpr int kCanvasWidth = 200;
constexpr int kCanvasHeight = 150;

// A plot whose axis rect covers the whole 200x150 canvas, so data (x, y) lands at pixel (x, 150 -
// y) and an image read back shows exactly what a recording drew.
std::unique_ptr<QCustomPlot> canvasPlot()
{
    auto plot = std::make_unique<QCustomPlot>();
    plot->resize(kCanvasWidth, kCanvasHeight);
    plot->axisRect()->setAutoMargins(QCP::msNone);
    plot->axisRect()->setMargins(QMargins(0, 0, 0, 0));
    plot->xAxis->setRange(0, kCanvasWidth);
    plot->yAxis->setRange(0, kCanvasHeight);
    plot->replot();
    return plot;
}

QCPDrawFrame frameOf(const QCustomPlot& plot)
{
    return QCPDrawFrame { QCPTransform(plot.xAxis, plot.yAxis), QCPRatioTransform(plot.axisRect()),
                          QRectF(plot.axisRect()->rect()), QRectF(plot.viewport()) };
}

QImage replayed(const QCPDrawList& list, const QCPDrawFrame& frame)
{
    QImage image(kCanvasWidth, kCanvasHeight, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    {
        QCPPainter painter(&image);
        painter.setAntialiasing(false);
        qcpReplayWithPainter(list, painter, frame);
    }
    return image;
}

struct ScaleCase
{
    const char* name;
    bool logarithmic;
    bool reversed;
    bool verticalKey;
};

const ScaleCase kCases[] = {
    { "linear", false, false, false },      { "log", true, false, false },
    { "reversed", false, true, false },     { "log reversed", true, true, false },
    { "vertical key", false, false, true },
};

// Inside the range, outside it, and (for a log axis) the two sign cases the axis draws 200 px
// outside the rect.
std::vector<double> sampleValues(std::mt19937& rng)
{
    std::vector<double> values;
    std::uniform_real_distribution<double> inside(1.0, 1000.0);
    std::uniform_real_distribution<double> spread(-1e4, 1e4);
    for (int i = 0; i < 1000; ++i)
        values.push_back(inside(rng));
    for (int i = 0; i < 50; ++i)
        values.push_back(spread(rng));
    values.push_back(0.0);
    values.push_back(-0.0);
    values.push_back(1.0);
    values.push_back(-1.0);
    return values;
}

void configureLogAxes(QCPAxis* keyAxis, QCPAxis* valueAxis, const ScaleCase& testCase)
{
    const auto scale = testCase.logarithmic ? QCPScale::log() : QCPScale::linear();
    keyAxis->setScale(scale);
    valueAxis->setScale(scale);
    keyAxis->setRange(1, 1000);
    valueAxis->setRange(1, 1000);
    keyAxis->setRangeReversed(testCase.reversed);
    valueAxis->setRangeReversed(testCase.reversed);
}
} // namespace

void TestCoords::mapMatchesCoordToPixel()
{
    std::mt19937 rng(42);
    for (const ScaleCase& testCase : kCases)
    {
        auto plot = layoutPlot();
        QCPAxis* keyAxis = plot->xAxis;
        QCPAxis* valueAxis = plot->yAxis;
        if (testCase.verticalKey)
        {
            keyAxis = plot->axisRect()->addAxis(QCPAxis::atLeft);
            valueAxis = plot->axisRect()->addAxis(QCPAxis::atBottom);
        }
        configureLogAxes(keyAxis, valueAxis, testCase);
        plot->replot();

        const QCPTransform transform(keyAxis, valueAxis);
        QVERIFY2(transform.valid(), testCase.name);

        for (double sample : sampleValues(rng))
        {
            // A vertical key axis puts the value on x, exactly as QCPItemPosition::pixelPosition
            // does.
            const QPointF expected = testCase.verticalKey
                ? QPointF(valueAxis->coordToPixel(sample), keyAxis->coordToPixel(sample))
                : QPointF(keyAxis->coordToPixel(sample), valueAxis->coordToPixel(sample));
            const QPointF actual = pixelsOf(transform, sample, sample);
            QVERIFY2(nearlyEqual(actual.x(), expected.x()),
                     qPrintable(QStringLiteral("%1: key %2 mapped to %3 px, axis says %4")
                                    .arg(QLatin1String(testCase.name))
                                    .arg(sample)
                                    .arg(actual.x())
                                    .arg(expected.x())));
            QVERIFY2(nearlyEqual(actual.y(), expected.y()),
                     qPrintable(QStringLiteral("%1: value %2 mapped to %3 px, axis says %4")
                                    .arg(QLatin1String(testCase.name))
                                    .arg(sample)
                                    .arg(actual.y())
                                    .arg(expected.y())));
        }
    }
}

void TestCoords::batchMatchesScalar()
{
    std::mt19937 rng(11);
    for (const ScaleCase& testCase : kCases)
    {
        auto plot = layoutPlot();
        QCPAxis* keyAxis = plot->xAxis;
        QCPAxis* valueAxis = plot->yAxis;
        if (testCase.verticalKey)
        {
            keyAxis = plot->axisRect()->addAxis(QCPAxis::atLeft);
            valueAxis = plot->axisRect()->addAxis(QCPAxis::atBottom);
        }
        configureLogAxes(keyAxis, valueAxis, testCase);
        plot->replot();

        const QCPTransform transform(keyAxis, valueAxis);
        std::vector<double> keys(10000), values(10000);
        std::vector<QPointF> out(10000);
        std::uniform_real_distribution<double> inside(1.0, 1000.0);
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            keys[i] = inside(rng);
            values[i] = inside(rng);
        }

        transform.map(keys, values, out);
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            const QPointF scalar = pixelsOf(transform, keys[i], values[i]);
            QVERIFY2(nearlyEqual(out[i].x(), scalar.x()) && nearlyEqual(out[i].y(), scalar.y()),
                     qPrintable(QStringLiteral("%1: batch %2,%3 vs scalar %4,%5")
                                    .arg(QLatin1String(testCase.name))
                                    .arg(out[i].x())
                                    .arg(out[i].y())
                                    .arg(scalar.x())
                                    .arg(scalar.y())));
        }
    }
}

void TestCoords::interleavedBatchMatchesScalar()
{
    std::mt19937 rng(13);
    // Every scale case, so the interleaved batch shares the same four log/linear instantiations.
    for (const ScaleCase& testCase : kCases)
    {
        auto plot = layoutPlot();
        QCPAxis* keyAxis = plot->xAxis;
        QCPAxis* valueAxis = plot->yAxis;
        if (testCase.verticalKey)
        {
            keyAxis = plot->axisRect()->addAxis(QCPAxis::atLeft);
            valueAxis = plot->axisRect()->addAxis(QCPAxis::atBottom);
        }
        configureLogAxes(keyAxis, valueAxis, testCase);
        plot->replot();

        const QCPTransform transform(keyAxis, valueAxis);
        std::vector<QPointF> data(10000);
        std::uniform_real_distribution<double> inside(1.0, 1000.0);
        for (QPointF& point : data)
            point = QPointF(inside(rng), inside(rng));
        std::vector<QPointF> batch(data.size());
        transform.map(std::span<const QPointF>(data), std::span<QPointF>(batch));

        for (std::size_t i = 0; i < data.size(); ++i)
        {
            const QPointF one = pixelsOf(transform, data[i].x(), data[i].y());
            QVERIFY2(nearlyEqual(batch[i].x(), one.x()),
                     qPrintable(QStringLiteral("%1: x at %2").arg(testCase.name).arg(i)));
            QVERIFY2(nearlyEqual(batch[i].y(), one.y()),
                     qPrintable(QStringLiteral("%1: y at %2").arg(testCase.name).arg(i)));
        }
    }
}

void TestCoords::translationDetected()
{
    auto plot = layoutPlot();
    plot->xAxis->setRange(0, 100);
    plot->yAxis->setRange(0, 10);
    plot->replot();

    const QCPTransform before(plot->xAxis, plot->yAxis);

    plot->xAxis->setRange(25, 125); // same width, shifted window
    plot->replot();
    QPointF delta;
    QVERIFY2(before.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis), &delta),
             "a shifted range is a translation");
    const QPointF expected
        = pixelsOf(before, 0, 0) - pixelsOf(QCPTransform(plot->xAxis, plot->yAxis), 0, 0);
    QVERIFY(nearlyEqual(delta.x(), expected.x()));
    QVERIFY(nearlyEqual(delta.y(), expected.y()));
    QVERIFY(!qFuzzyIsNull(delta.x()));

    plot->xAxis->setRange(0, 50); // zoomed: the data-to-pixel slope changed
    plot->replot();
    QVERIFY(!before.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis), &delta));

    plot->xAxis->setRange(1, 100);
    plot->xAxis->setScale(QCPScale::log());
    plot->replot();
    QVERIFY2(!before.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis), &delta),
             "a log axis is not treated as a translation");

    plot->xAxis->setScale(QCPScale::linear());
    plot->xAxis->setRange(0, 100);
    plot->xAxis->setRangeReversed(true);
    plot->replot();
    QVERIFY(!before.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis), &delta));
}

void TestCoords::dragPanOnATimeRangeIsATranslation()
{
    auto plot = layoutPlot();
    plot->yAxis->setRange(0, 10);

    // A one-hour window at a 1.7e9 epoch, dragged by a tenth of its span.
    plot->xAxis->setRange(1.7e9, 1.7e9 + 3600.0);
    plot->replot();
    const QCPTransform hour(plot->xAxis, plot->yAxis);
    const double hourDiff = 0.1 * (1.7e9 + 3600.0 - 1.7e9);
    plot->xAxis->setRange(1.7e9 + hourDiff, 1.7e9 + 3600.0 + hourDiff);
    plot->replot();
    QPointF delta;
    QVERIFY2(hour.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis), &delta),
             "a dragged hour is a translation");

    // A drag adds the same diff to both ends, but the addition rounds: with a span that is not a
    // multiple of the double grid at this epoch, the two spans differ by an ulp. The cached
    // triangles still move by less than a thousandth of a pixel, so this is a translation too.
    const double start = 1.7e9;
    const double span = 1.234567890123;
    plot->xAxis->setRange(start, start + span);
    plot->replot();
    const QCPTransform before(plot->xAxis, plot->yAxis);
    const double diff = -558.2751146554947; // rounds the two spans one ulp apart
    plot->xAxis->setRange(start + diff, start + span + diff);
    plot->replot();
    QVERIFY2(before.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis), &delta),
             "a dragged time window stays a translation when its span moves by one ulp");
}

void TestCoords::panDeltaIsMeasuredInsideTheRange()
{
    // A drag can move the two ends by one ulp apart (see dragPanOnATimeRangeIsATranslation): the
    // slopes then differ by a thousandth of a pixel across the window, but by tens of pixels at
    // data 0, 1.7e9 keys away. The delta must be the one the visible pixels moved by.
    auto plot = layoutPlot();
    plot->yAxis->setRange(0, 10);
    const double start = 1.7e9;
    const double span = 99.9;
    plot->xAxis->setRange(start, start + span);
    plot->replot();
    const QCPTransform before(plot->xAxis, plot->yAxis);

    const double draggedSpan = span * (1.0 + 4e-9); // one ulp of the epoch, as a drag can leave it
    plot->xAxis->setRange(start + 1.0, start + 1.0 + draggedSpan);
    plot->replot();
    const QCPTransform after(plot->xAxis, plot->yAxis);

    QPointF delta;
    QVERIFY2(before.isTranslationOf(after, &delta),
             "the two slopes are a thousandth of a pixel apart");
    for (const double key : { start, start + span * 0.5, start + span })
    {
        const QPointF moved = pixelsOf(before, key, 5.0) - pixelsOf(after, key, 5.0);
        QVERIFY2(qAbs(moved.x() - delta.x()) <= 1e-3,
                 qPrintable(QStringLiteral("at %1 the axis moved %2 px, the delta says %3")
                                .arg(key)
                                .arg(moved.x())
                                .arg(delta.x())));
        QVERIFY2(qAbs(moved.y() - delta.y()) <= 1e-3,
                 qPrintable(QStringLiteral("value moved %1 px, the delta says %2")
                                .arg(moved.y())
                                .arg(delta.y())));
    }
}

// A log mapping is a line in log space: two log snapshots of the same span are translations, two of
// different spans are not. Comparing the linear slope (zero on a log snapshot) made every log pair a
// translation, so a log zoom was replayed as a pan of the old pixels.
void TestCoords::aLogScaleZoomIsNotATranslation()
{
    auto plot = layoutPlot();
    // Fix the rect: a wider tick label would otherwise re-lay the margins out between snapshots and
    // move the pixels for a reason that has nothing to do with the axis mapping.
    plot->axisRect()->setAutoMargins(QCP::msNone);
    plot->xAxis->setScale(QCPScale::log());
    plot->yAxis->setRange(0, 10);

    plot->xAxis->setRange(1, 100);
    plot->replot();
    const QCPTransform before(plot->xAxis, plot->yAxis);
    QVERIFY(before.valid());

    plot->xAxis->setRange(10, 1000); // a pan: the same ratio, ten times the values
    plot->replot();
    const QCPTransform panned(plot->xAxis, plot->yAxis);
    QVERIFY2(before.isTranslationOf(panned), "a log pan keeps the log span, so it is a translation");

    plot->xAxis->setRange(2, 400); // a zoom: the ratio changed
    plot->replot();
    QVERIFY2(!before.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis)),
             "a log zoom changes the log span: the data-to-pixel scale changed");

    plot->xAxis->setRange(4, 400); // the same ratio again, so this is a pan too: every value times 0.4
    plot->replot();
    QVERIFY2(panned.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis)),
             "a pan multiplies every value by one factor, so both edges stay the same distance apart");

    plot->xAxis->setRange(10, 400); // one edge held, the ratio changed
    plot->replot();
    QVERIFY2(!panned.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis)),
             "a log zoom is not a translation even when both edges keep their sign");

    // A value axis too: the same rule, one axis over.
    plot->xAxis->setScale(QCPScale::linear());
    plot->xAxis->setRange(0, 100);
    plot->yAxis->setScale(QCPScale::log());
    plot->yAxis->setRange(1, 100);
    plot->replot();
    const QCPTransform logValue(plot->xAxis, plot->yAxis);
    plot->yAxis->setRange(10, 1000); // the same ratio: a pan
    plot->replot();
    QVERIFY2(logValue.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis)),
             "a log value pan is a translation");
    plot->yAxis->setRange(20, 1000); // the ratio changed: a zoom
    plot->replot();
    QVERIFY2(!logValue.isTranslationOf(QCPTransform(plot->xAxis, plot->yAxis)),
             "a log value zoom is not a translation");
}

void TestCoords::positionSetMatchesSetters()
{
    auto plot = layoutPlot();
    auto item = plot->add<QCPItemLine>();
    auto reference = plot->add<QCPItemLine>();
    auto position = item->start;
    auto expected = reference->start;

    auto sameInitialState = [&]
    {
        // A position that is not anchored has nothing to detach: the call leaves it alone.
        position->setParentAnchor(QCPItemAnchorOps(), false);
        expected->setParentAnchor(QCPItemAnchorOps(), false);
        position->setTypeX(QCPItemPosition::ptAbsolute);
        position->setTypeY(QCPItemPosition::ptAbsolute);
        expected->setTypeX(QCPItemPosition::ptAbsolute);
        expected->setTypeY(QCPItemPosition::ptAbsolute);
    };
    sameInitialState();
    position->setAxes(plot->xAxis, plot->yAxis);
    position->setAxisRect(plot->axisRect());
    expected->setAxes(plot->xAxis, plot->yAxis);
    expected->setAxisRect(plot->axisRect());
    plot->xAxis->setRange(-10, 10);
    plot->yAxis->setRange(-5, 5);
    plot->replot();

    auto samePixels = [&](const char* what)
    {
        const bool same = position->pixelPosition() == expected->pixelPosition();
        if (!same)
            qWarning("%s: set() gave %f,%f, the 2.x setters gave %f,%f", what,
                     position->pixelPosition().x(), position->pixelPosition().y(),
                     expected->pixelPosition().x(), expected->pixelPosition().y());
        return same;
    };

    sameInitialState();
    position->set(QCP::Data { 3.5, -2.25 });
    expected->setType(QCPItemPosition::ptPlotCoords);
    expected->setCoords(3.5, -2.25);
    QVERIFY2(samePixels("Data"), "Data must equal ptPlotCoords + coords");

    sameInitialState();
    position->set(QCP::Pixels { 120.0, 90.0 });
    expected->setType(QCPItemPosition::ptAbsolute);
    expected->setCoords(120.0, 90.0);
    QVERIFY2(samePixels("Pixels"), "Pixels must equal ptAbsolute + coords");

    sameInitialState();
    position->set(QCP::AxisRatio { 0.25, 0.75 });
    expected->setType(QCPItemPosition::ptAxisRectRatio);
    expected->setCoords(0.25, 0.75);
    QVERIFY2(samePixels("AxisRatio"), "AxisRatio must equal ptAxisRectRatio + coords");

    sameInitialState();
    position->set(QCP::DataXRatioY { 4.0, 0.25 });
    expected->setTypeX(QCPItemPosition::ptPlotCoords);
    expected->setTypeY(QCPItemPosition::ptAxisRectRatio);
    expected->setCoords(4.0, 0.25);
    QVERIFY2(samePixels("DataXRatioY"), "DataXRatioY must mix plot coords and a rect ratio");

    sameInitialState();
    position->set(QCP::RatioXDataY { 0.1, -3.0 });
    expected->setTypeX(QCPItemPosition::ptAxisRectRatio);
    expected->setTypeY(QCPItemPosition::ptPlotCoords);
    expected->setCoords(0.1, -3.0);
    QVERIFY2(samePixels("RatioXDataY"), "RatioXDataY must mix a rect ratio and plot coords");

    sameInitialState();
    position->set(item->end + QCP::PixelOffset { 12.0, -7.0 });
    expected->setParentAnchor(reference->end, false);
    expected->setCoords(12.0, -7.0);
    QVERIFY2(samePixels("AnchorOffset"), "AnchorOffset must equal a parent anchor and an offset");

    // asPosition() reads the same spaces back.
    position->set(QCP::Data { -1.5, 2.5 });
    QCP::Position read = position->asPosition();
    const auto data = std::get_if<QCP::Data>(&read);
    QVERIFY(data);
    QCOMPARE(data->x, -1.5);
    QCOMPARE(data->y, 2.5);

    position->set(QCP::AxisRatio { 0.5, 0.25 });
    read = position->asPosition();
    const auto ratio = std::get_if<QCP::AxisRatio>(&read);
    QVERIFY(ratio);
    QCOMPARE(ratio->x, 0.5);
    QCOMPARE(ratio->y, 0.25);

    position->set(QCP::DataXRatioY { 6.0, 0.4 });
    read = position->asPosition();
    const auto mixed = std::get_if<QCP::DataXRatioY>(&read);
    QVERIFY(mixed);
    QCOMPARE(mixed->x, 6.0);
    QCOMPARE(mixed->y, 0.4);

    position->set(QCP::Pixels { 33.0, 44.0 });
    read = position->asPosition();
    const auto pixels = std::get_if<QCP::Pixels>(&read);
    QVERIFY(pixels);
    QCOMPARE(pixels->x, 33.0);
    QCOMPARE(pixels->y, 44.0);

    position->set(item->end + QCP::PixelOffset { 5.0, 6.0 });
    read = position->asPosition();
    const auto anchored = std::get_if<QCP::AnchorOffset>(&read);
    QVERIFY(anchored);
    QCOMPARE(anchored->anchor->get(), static_cast<QCPItemAnchor*>(item->end.get()));
    QCOMPARE(anchored->offset.dx, 5.0);
    QCOMPARE(anchored->offset.dy, 6.0);
}

void TestCoords::refusedAnchorLeavesPositionUntouched()
{
    auto plot = layoutPlot();
    auto a = plot->add<QCPItemLine>();
    auto b = plot->add<QCPItemLine>();
    // b->end follows a->start, so pointing a->start at b->end would close a cycle.
    b->end->setParentAnchor(a->start);
    a->start->setType(QCPItemPosition::ptPlotCoords);
    a->start->set(QCP::Data { 3.0, 4.0 });

    const auto previous = qcp::setMisuseHandler(countMisuse);
    gMisuses = 0;
    a->start->set(b->end + QCP::PixelOffset { 5.0, 6.0 });
    qcp::setMisuseHandler(previous);
    QCOMPARE(gMisuses, 1);

    QCOMPARE(a->start->typeX(), QCPItemPosition::ptPlotCoords);
    QCOMPARE(a->start->typeY(), QCPItemPosition::ptPlotCoords);
    QCOMPARE(a->start->coords().x(), 3.0);
    QCOMPARE(a->start->coords().y(), 4.0);
    QVERIFY(!a->start->parentAnchorX());
    QVERIFY(!a->start->parentAnchorY());
}

void TestCoords::ratioTransformMatchesPixels()
{
    auto plot = layoutPlot();
    const QCPRatioTransform transform(plot->axisRect());
    QVERIFY(transform.valid());
    const QCP::Pixels centre = transform.map(QCP::AxisRatio { 0.5, 0.5 });
    QVERIFY(nearlyEqual(centre.x, plot->axisRect()->left() + plot->axisRect()->width() * 0.5));
    QVERIFY(nearlyEqual(centre.y, plot->axisRect()->top() + plot->axisRect()->height() * 0.5));

    // 2.x agreement: an item position of type ptAxisRectRatio lands on the same pixels.
    auto item = plot->add<QCPItemText>();
    item->position->setAxisRect(plot->axisRect());
    item->position->setType(QCPItemPosition::ptAxisRectRatio);
    item->position->set(QCP::AxisRatio { 0.5, 0.5 });
    QCOMPARE(item->position->pixelPosition(), QPointF(centre.x, centre.y));
}

void TestCoords::aRatioItemOnAnUnsizedPlotDoesNotAbort()
{
    // A plot laid out smaller than its own margins has an axis rect with no area, and still draws:
    // a ratio position in it is not a misuse, it simply has nowhere to land yet but one pixel.
    auto plot = std::make_unique<QCustomPlot>();
    auto item = plot->add<QCPItemText>();
    item->position->setAxisRect(plot->axisRect());
    item->position->setType(QCPItemPosition::ptAxisRectRatio);
    item->position->set(QCP::AxisRatio { 0.5, 0.25 });
    item->setText("unsized");

    plot->resize(10, 10);
    plot->replot();
    QVERIFY2(plot->axisRect()->rect().isEmpty(), "an axis rect smaller than its margins has no area");

    const auto previous = qcp::setMisuseHandler(countMisuse);
    gMisuses = 0;
    const QPointF corner = item->position->pixelPosition();
    QVERIFY(!plot->toPixmap(QCPExportOptions { .size = QSize(0, 0) }).isNull());
    const double distance = item->selectTest(corner, false);
    qcp::setMisuseHandler(previous);
    // The misuse report is latched once per process, so this test is the only one in the class's
    // binary that reaches it; in a debug build reaching it at all would abort instead.
    QVERIFY2(gMisuses == 0, "an area too small to have one is not a misuse, not even in a hit test");
    QVERIFY2(qIsFinite(corner.x()) && qIsFinite(corner.y()), "an empty area still maps a ratio, to one pixel");
    QVERIFY2(distance >= 0, "the item still draws and takes a click while it has nowhere to land");

    auto line = plot->add<QCPItemLine>();
    line->start->setType(QCPItemPosition::ptAbsolute);
    line->start->set(QCP::Pixels { 1, 1 });
    line->end->setType(QCPItemPosition::ptAbsolute);
    line->end->set(QCP::Pixels { 9, 9 });
    line->setPen(QPen(Qt::red, 2));
    line->setClipToAxisRect(false);
    const QImage shot = plot->toPixmap(QCPExportOptions { .size = QSize(10, 10) }).toImage();
    int red = 0;
    for (int y = 0; y < shot.height(); ++y)
        for (int x = 0; x < shot.width(); ++x)
            if (const QColor pixel = shot.pixelColor(x, y); pixel.red() > 150 && pixel.green() < 100)
                ++red;
    QVERIFY2(red > 0, "an item that needs no area still paints while the plot has no area");

    plot->resize(400, 300);
    plot->replot();
    const QRect rect = plot->axisRect()->rect();
    QVERIFY(!rect.isEmpty());
    const QPointF expected(rect.left() + rect.width() * 0.5, rect.top() + rect.height() * 0.25);
    QVERIFY2(nearlyEqual(item->position->pixelPosition().x(), expected.x()), "ratio key");
    QVERIFY2(nearlyEqual(item->position->pixelPosition().y(), expected.y()), "ratio value");
}

void TestCoords::aRatioOverAnEmptyRectMapsItsCorner()
{
    const QCPRatioTransform ratio = QCPRatioTransform::fitted(QRectF(10, 20, 0, 0));
    QVERIFY2(ratio.mapsSomewhere(), "a rect of no size still maps a fraction somewhere");
    QVERIFY(!ratio.valid());
    const QCP::Pixels mapped = ratio.map(QCP::AxisRatio { 0.5, 0.5 });
    QVERIFY2(nearlyEqual(mapped.x, 10) && nearlyEqual(mapped.y, 20), "every fraction lands on the corner");
    const QCP::AxisRatio back = ratio.inverse(QPointF(10, 20));
    QVERIFY2(nearlyEqual(back.x, 0) && nearlyEqual(back.y, 0), "no size to divide by: no fraction back");
}

void TestCoords::mixingSpacesDoesNotCompile()
{
    // A requires-expression over invented parameters is a hard error, not false, so the absence of
    // an operator is asserted through a concept whose parameters are dependent.
    static_assert(!Addable<QCP::Data, QCP::Pixels>,
                  "a data point and a pixel point are different spaces: no operator may join them");
    static_assert(!Addable<QCP::Pixels, QCP::Data>);
    static_assert(Addable<QCP::Pixels, QCP::PixelOffset>);
    static_assert(Addable<QCPItemAnchorOps, QCP::PixelOffset>);
    // A pixel offset is the one thing that joins a space: it rides on a data point instead of
    // mapping it, which is what DataOffset is. Two points of one space still do not add up, and
    // only pixels subtract into the offset between them.
    static_assert(Addable<QCP::Data, QCP::PixelOffset>);
    static_assert(Addable<QCP::DataOffset, QCP::PixelOffset>);
    static_assert(!Addable<QCP::Pixels, QCP::Pixels>);
    static_assert(!Addable<QCP::DataOffset, QCP::Data>);
    static_assert(Subtractable<QCP::Pixels, QCP::Pixels>);
    static_assert(!Subtractable<QCP::Data, QCP::Data>);
    QVERIFY(true);
}

void TestCoords::anchorOffsetIsPixelsWhateverTheOldType()
{
    // The offset of an anchored position is in pixels, even when the position used to be a ratio
    // of the axis rect: otherwise (5, 6) would mean five axis-rect widths.
    QCustomPlot plot;
    plot.resize(400, 300);
    plot.replot();
    auto anchorItem = plot.add<QCPItemLine>();
    anchorItem->start->set(QCP::Data { 2, 3 });
    auto item = plot.add<QCPItemLine>();
    item->start->setType(QCPItemPosition::ptAxisRectRatio);
    item->start->set(QCP::AxisRatio { 0.5, 0.5 });

    item->start->set(anchorItem->start + QCP::PixelOffset { 5, 6 });
    const QPointF expected = anchorItem->start->pixelPosition() + QPointF(5, 6);
    QCOMPARE(item->start->pixelPosition(), expected);
    QCOMPARE(item->start->typeX(), QCPItemPosition::ptAbsolute);
    QCOMPARE(item->start->typeY(), QCPItemPosition::ptAbsolute);
}

void TestCoords::pixelLengthLiteralIsAPixelLength()
{
    static_assert(std::is_same_v<decltype(5_px), QCP::PixelLength>,
                  "the literal must produce the unit type, not a bare double");
    static_assert(std::is_same_v<decltype(2.5_px), QCP::PixelLength>);
    QCOMPARE((5_px).px, 5.0);
    QCOMPARE((2.5_px).px, 2.5);
    // A default-constructed length is zero, so a width left out draws nothing rather than anything.
    QCOMPARE(QCP::PixelLength {}.px, 0.0);
}

void TestCoords::offsetsAddUp()
{
    const QCP::PixelOffset delta = QCP::Pixels { 10, 20 } - QCP::Pixels { 4, 5 };
    QCOMPARE(delta.dx, 6.0);
    QCOMPARE(delta.dy, 15.0);

    const QCP::DataOffset once = QCP::Data { 1, 2 } + QCP::PixelOffset { 3, 4 };
    QCOMPARE(once.at.x, 1.0);
    QCOMPARE(once.at.y, 2.0);
    QCOMPARE(once.offset.dx, 3.0);
    QCOMPARE(once.offset.dy, 4.0);

    const QCP::DataOffset twice = once + QCP::PixelOffset { 1, 1 };
    QCOMPARE(twice.at.x, 1.0);
    QCOMPARE(twice.at.y, 2.0);
    QCOMPARE(twice.offset.dx, 4.0);
    QCOMPARE(twice.offset.dy, 5.0);

    // It is a position alternative, so a command can carry it like any other.
    const QCP::Position position = twice;
    QVERIFY(std::holds_alternative<QCP::DataOffset>(position));
}

void TestCoords::dataOffsetRecordingFollowsTheData()
{
    auto plot = canvasPlot();
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);

    const QCP::Position topLeft = QCP::Data { 50, 100 } + QCP::PixelOffset { -20, 10 };
    const QCP::Position bottomRight = QCP::Data { 80, 120 } + QCP::PixelOffset { 10, -5 };
    context.rect(topLeft, bottomRight, Qt::NoPen, QBrush(Qt::red));

    const QCPDrawList& list = context.drawList();
    QCOMPARE(list.commands.size(), std::size_t(1));
    const qcp::CommandKind kind = qcp::commandKind(list.commands.front());
    QVERIFY2(kind.dataOnly, "a DataOffset recording moves with the data: a pan may reuse it as is");
    QVERIFY2(!kind.staticOnly, "the offset is pixels, but the added data point still moves");

    // The resolution the layout promises: the data point's pixel, plus the offset.
    const QPointF resolvedTopLeft = qcpResolvePosition(context.frame(), topLeft);
    QVERIFY(nearlyEqual(resolvedTopLeft.x(), pixelsOf(context.transform(), 50, 100).x() - 20));
    QVERIFY(nearlyEqual(resolvedTopLeft.y(), pixelsOf(context.transform(), 50, 100).y() + 10));

    // Inside the offset box only: without the offset this pixel would be outside it.
    const QImage recorded = replayed(list, context.frame());
    QCOMPARE(recorded.pixelColor(35, 55), QColor(Qt::red));
    QCOMPARE(recorded.pixelColor(5, 5), QColor(Qt::white));

    // A pan of ten keys to the left moves the box with it, and the offset stays what it was.
    plot->xAxis->setRange(10, 210);
    plot->replot();
    const QCPDrawFrame panned = frameOf(*plot);
    const QPointF pannedTopLeft = qcpResolvePosition(panned, topLeft);
    QCOMPARE(pannedTopLeft - resolvedTopLeft, QPointF(-10, 0));

    const QImage afterPan = replayed(list, panned);
    QCOMPARE(afterPan.pixelColor(30, 56), QColor(Qt::red));
    QCOMPARE(afterPan.pixelColor(86, 55), QColor(Qt::white));
}

void TestCoords::dataOffsetItemPositionFollowsTheData()
{
    auto plot = layoutPlot();
    auto item = plot->add<QCPItemLine>();
    auto position = item->start;
    position->setAxisRect(plot->axisRect());
    position->setAxes(plot->xAxis, plot->yAxis);
    plot->xAxis->setRange(0, 200);
    plot->yAxis->setRange(0, 150);
    plot->replot();

    const QCP::DataOffset at = QCP::Data { 40, 60 } + QCP::PixelOffset { 7, -9 };
    position->set(at);
    auto expectedPixel
        = [&] { return pixelsOf(QCPTransform(plot->xAxis, plot->yAxis), 40, 60) + QPointF(7, -9); };
    QCOMPARE(position->pixelPosition(), expectedPixel());

    const QCP::Position back = position->asPosition();
    QVERIFY2(std::holds_alternative<QCP::DataOffset>(back),
             "the item must hand the recording a DataOffset, or the annotation freezes on a pan");
    const QCP::DataOffset roundTrip = std::get<QCP::DataOffset>(back);
    QCOMPARE(roundTrip.at.x, 40.0);
    QCOMPARE(roundTrip.at.y, 60.0);
    QCOMPARE(roundTrip.offset.dx, 7.0);
    QCOMPARE(roundTrip.offset.dy, -9.0);

    const QPointF beforePan = position->pixelPosition();
    const QPointF dataBeforePan = pixelsOf(QCPTransform(plot->xAxis, plot->yAxis), 40, 60);
    plot->xAxis->setRange(20, 220);
    plot->replot();
    const QPointF dataAfterPan = pixelsOf(QCPTransform(plot->xAxis, plot->yAxis), 40, 60);
    QVERIFY2(dataAfterPan != dataBeforePan, "the pan must move where the data point lands");
    // The position moved by exactly what the data moved by: the offset it carries did not change.
    QCOMPARE(position->pixelPosition() - beforePan, dataAfterPan - dataBeforePan);
    QCOMPARE(position->pixelPosition(), expectedPixel());

    // The plain setters speak for the data point alone: the next position is a plain Data.
    position->set(QCP::Data { 10, 10 });
    QVERIFY(std::holds_alternative<QCP::Data>(position->asPosition()));

    // setType drops the offset: it was written in the space the type leaves.
    position->set(QCP::Data { 40, 60 } + QCP::PixelOffset { 7, -9 });
    position->setType(QCPItemPosition::ptAxisRectRatio);
    QVERIFY2(std::holds_alternative<QCP::AxisRatio>(position->asPosition()),
             "a type change drops the offset with the space it was written in");

    // A pixel write names the pixel the offset was part of, so it drops the offset too.
    position->set(QCP::Data { 40, 60 } + QCP::PixelOffset { 7, -9 });
    position->setPixelPosition(QCP::Pixels { position->pixelPosition() });
    QVERIFY2(std::holds_alternative<QCP::Data>(position->asPosition()),
             "a pixel write drops the offset: it named the pixel, not the data point");

    // An anchored position is the anchor's pixel: no offset rides on it.
    position->set(QCP::Data { 40, 60 } + QCP::PixelOffset { 7, -9 });
    position->setParentAnchor(item->end);
    QVERIFY2(!std::holds_alternative<QCP::DataOffset>(position->asPosition()),
             "an anchored position cannot carry the offset");
}

void TestCoords::dataOffsetSurvivesAwkwardAxes()
{
    // Log, reversed and vertical-key axes change the mapping; the offset is pixels whatever the map
    // does, so the resolution is the plain Data resolution plus the offset.
    for (const ScaleCase& testCase : kCases)
    {
        auto plot = layoutPlot();
        QCPAxis* keyAxis = plot->xAxis;
        QCPAxis* valueAxis = plot->yAxis;
        if (testCase.verticalKey)
        {
            keyAxis = plot->axisRect()->addAxis(QCPAxis::atLeft);
            valueAxis = plot->axisRect()->addAxis(QCPAxis::atBottom);
        }
        configureLogAxes(keyAxis, valueAxis, testCase);
        plot->replot();

        const QCPDrawFrame frame { QCPTransform(keyAxis, valueAxis),
                                   QCPRatioTransform(plot->axisRect()),
                                   QRectF(plot->axisRect()->rect()), QRectF(plot->viewport()) };
        const QCP::PixelOffset offset { 5, -7 };
        for (const double sample : { 1.0, 10.0, 100.0, 1000.0 })
        {
            const QPointF plain = qcpResolvePosition(frame, QCP::Data { sample, sample });
            const QPointF shifted
                = qcpResolvePosition(frame, QCP::Data { sample, sample } + offset);
            QVERIFY2(nearlyEqual(shifted.x(), plain.x() + offset.dx), testCase.name);
            QVERIFY2(nearlyEqual(shifted.y(), plain.y() + offset.dy), testCase.name);
            QVERIFY2(std::isfinite(shifted.x()) && std::isfinite(shifted.y()),
                     "a point inside the range stays finite");
        }
    }

    // A polar area maps through its system's transform, the offset last.
    {
        auto plot = std::make_unique<QCustomPlot>();
        plot->resize(640, 480);
        plot->plotLayout()->clear();
        auto* area = new QCPPolarArea(plot.get());
        QVERIFY(plot->plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
        area->angularAxis()->setRange(0, 360);
        area->radialAxis()->setRange(0, 1);
        plot->replot();

        QCPCoordinateSystem* system = area->system(area->angularAxis(), area->radialAxis());
        const QCP::DataOffset at = QCP::Data { 45, 0.4 } + QCP::PixelOffset { 4, 6 };
        auto item = plot->add<QCPItemLine>();
        item->start->setSystem(QCPHandle<QCPCoordinateSystem>(system));
        item->start->set(at);
        const QPointF expected = pixelsOf(system->transform(), 45, 0.4) + QPointF(4, 6);
        QVERIFY2(nearlyEqual(item->start->pixelPosition().x(), expected.x()), "polar key");
        QVERIFY2(nearlyEqual(item->start->pixelPosition().y(), expected.y()), "polar value");

        const QCPDrawFrame frame { system->transform(), QCPRatioTransform { },
                                   QRectF(area->rect()), QRectF(plot->viewport()) };
        const QPointF resolved = qcpResolvePosition(frame, at);
        QVERIFY(nearlyEqual(resolved.x(), expected.x()));
        QVERIFY(nearlyEqual(resolved.y(), expected.y()));
    }

    // A data point that is not a number stays not a number: the offset cannot rescue it, so no
    // point at infinity is drawn, exactly as for a NaN Data.
    {
        auto plot = canvasPlot();
        QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
        context.rect(QCP::Data { qQNaN(), 100 }, QCP::Data { 80, 120 }, Qt::NoPen, QBrush(Qt::red));
        const QPointF nowhere = qcpResolvePosition(
            context.frame(), QCP::Data { qQNaN(), 100 } + QCP::PixelOffset { 3, 3 });
        QVERIFY(qIsNaN(nowhere.x()));
        QVERIFY(!std::isinf(nowhere.x()) && !std::isinf(nowhere.y()));

        QCPDrawContext shifted(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
        shifted.rect(QCP::Data { qQNaN(), 100 } + QCP::PixelOffset { 3, 3 }, QCP::Data { 80, 120 },
                     Qt::NoPen, QBrush(Qt::red));
        // The NaN corner keeps the whole box undrawable, as a NaN Data corner does today.
        const QImage nanData = replayed(context.drawList(), context.frame());
        QCOMPARE(nanData, replayed(shifted.drawList(), shifted.frame()));
        QCOMPARE(nanData.pixelColor(40, 40), QColor(Qt::white));
    }
}

void TestCoords::offsetOnlyChangeRepaintsTheItem()
{
    // The offset is part of what the item draws, so a change to it alone must re-record the item.
    // The coordinates cannot say so: they did not move.
    auto plot = canvasPlot();
    auto item = plot->add<QCPItemRect>();
    item->topLeft->setAxes(plot->xAxis, plot->yAxis);
    item->bottomRight->setAxes(plot->xAxis, plot->yAxis);
    item->topLeft->set(QCP::Data { 40, 60 } + QCP::PixelOffset { 5, 5 });
    item->bottomRight->set(QCP::Data { 80, 100 } + QCP::PixelOffset { 5, 5 });
    const auto painted = [&plot] { return plot->toPixmap(QCPExportOptions { .size = QSize(kCanvasWidth, kCanvasHeight) }).toImage(); };
    plot->replot();
    const QImage nudged = painted();

    item->topLeft->set(QCP::Data { 40, 60 } + QCP::PixelOffset { 30, 30 });
    plot->replot();
    QVERIFY2(painted() != nudged, "a second offset on the same data point must repaint the item");

    // A setter that clears the offset while finding the coordinates unchanged repaints too.
    const QImage withOffset = painted();
    item->topLeft->set(QCP::Data { 40, 60 });
    plot->replot();
    QVERIFY2(painted() != withOffset, "clearing the offset must repaint the item");

    // And so does a pixel write that lands where the offset put the position.
    item->topLeft->set(QCP::Data { 40, 60 } + QCP::PixelOffset { 30, 30 });
    plot->replot();
    const QImage beforeThePixelWrite = painted();
    item->topLeft->setPixelPosition(QCP::Pixels { pixelsOf(QCPTransform(plot->xAxis, plot->yAxis), 40, 60) });
    plot->replot();
    QVERIFY2(painted() != beforeThePixelWrite, "a pixel write that drops the offset must repaint");
}

void TestCoords::mixedImageCornersAreClassifiedOnce()
{
    // An image with one plain data corner and one riding on the data moves with the data: both
    // replays must read that the same way, or the image is drawn twice or never (B1).
    auto plot = canvasPlot();
    QCPDrawContext context(plot->xAxis, plot->yAxis, plot->axisRect(), nullptr);
    QImage image(4, 4, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::red);
    context.image(QCP::Data { 20, 20 }, QCP::Data { 60, 60 } + QCP::PixelOffset { 5, 5 }, image);

    const qcp::QCPDrawCommand& command = context.drawList().commands.front();
    const qcp::CommandKind kind = qcp::commandKind(command);
    QVERIFY2(kind.dataOnly, "a corner that rides on the data moves with it");
    QVERIFY(!kind.staticOnly);
    QVERIFY2(kind.gpu == qcp::isGpuCommand(command),
             "the GPU and the painter pass must agree on who draws the image");
    QVERIFY2(kind.gpu, "an image of data corners belongs to the GPU pass, once");
}

// A pixel position is a double: an item far off screen has one past any int, and turning it into a
// pixel clamps to the range instead of casting it, which is undefined.
void TestCoords::vector2dToPointStaysInThePixelRange()
{
    const QPoint far = QCPVector2D(1e30, -1e30).toPoint();
    QCOMPARE(far.x(), std::numeric_limits<int>::max());
    QCOMPARE(far.y(), std::numeric_limits<int>::min());
    QCOMPARE(QCPVector2D(3.7, -2.7).toPoint(), QPoint(3, -2));
}

void TestCoords::aPointThatMapsNowhereLandsAtTheOrigin()
{
    // A NaN point maps nowhere, and the offset is a displacement of that point: it cannot rescue
    // it. Both pixelPosition() paths clamp the result to the origin, so a hit test or an anchor
    // never sees (dx, dy) where the drawing has nothing. (A log axis is not this case: it puts a
    // point of the range's opposite sign 200 pixels outside the rect, as QCPAxis::coordToPixel
    // does, and that point keeps its offset.)
    auto plot = layoutPlot();
    auto item = plot->add<QCPItemLine>();
    item->start->setAxisRect(plot->axisRect());
    item->start->setAxes(plot->xAxis, plot->yAxis);
    plot->replot();
    item->start->set(QCP::Data { qQNaN(), qQNaN() } + QCP::PixelOffset { 7, 9 });
    QCOMPARE(item->start->pixelPosition(), QPointF(0, 0));

    // The frame-resolved path a polar position takes agrees.
    auto polar = std::make_unique<QCustomPlot>();
    polar->resize(640, 480);
    polar->plotLayout()->clear();
    auto* area = new QCPPolarArea(polar.get());
    QVERIFY(polar->plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    polar->replot();
    QCPCoordinateSystem* system = area->system(area->angularAxis(), area->radialAxis());
    auto polarItem = polar->add<QCPItemLine>();
    polarItem->start->setSystem(QCPHandle<QCPCoordinateSystem>(system));
    polarItem->start->set(QCP::Data { qQNaN(), qQNaN() } + QCP::PixelOffset { 7, 9 });
    QCOMPARE(polarItem->start->pixelPosition(), QPointF(0, 0));

    // A log axis puts a non-positive point 200 pixels outside the rect and keeps the offset: the
    // pixel is finite, and the offset is a displacement of it like any other.
    plot->xAxis->setScale(QCPScale::log());
    plot->yAxis->setScale(QCPScale::log());
    plot->xAxis->setRange(1, 1000);
    plot->yAxis->setRange(1, 1000);
    plot->replot();
    item->start->set(QCP::Data { -5, -10 });
    const QPointF offRect = item->start->pixelPosition();
    item->start->set(QCP::Data { -5, -10 } + QCP::PixelOffset { 7, 9 });
    QVERIFY2(std::isfinite(offRect.x()) && std::isfinite(offRect.y()),
             "a log axis maps a non-positive point off the rect, not to NaN");
    QCOMPARE(item->start->pixelPosition(), offRect + QPointF(7, 9));
}

void TestCoords::positionHandlesTakeTypedPositions()
{
    using LineHandle = QCPItemLineOps<QCPItemLine>;
    static_assert(!std::is_invocable_v<decltype(&LineHandle::setStart), LineHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&LineHandle::setStart), LineHandle&, QPointF>);
    static_assert(std::is_invocable_v<decltype(&LineHandle::setStart), LineHandle&, QCP::Position>);
    static_assert(std::is_invocable_v<decltype(&LineHandle::setEnd), LineHandle&, QCP::Data>);

    using BracketHandle = QCPItemBracketOps<QCPItemBracket>;
    using CurveHandle = QCPItemCurveOps<QCPItemCurve>;
    using EllipseHandle = QCPItemEllipseOps<QCPItemEllipse>;
    using PixmapHandle = QCPItemPixmapOps<QCPItemPixmap>;
    using RectHandle = QCPItemRectOps<QCPItemRect>;
    using RSpanHandle = QCPItemRSpanOps<QCPItemRSpan>;
    using SpanHandle = QCPItemSpanOps<QCPItemSpan>;
    using StraightLineHandle = QCPItemStraightLineOps<QCPItemStraightLine>;
    using TextHandle = QCPItemTextOps<QCPItemText>;
    using TracerHandle = QCPItemTracerOps<QCPItemTracer>;
    static_assert(!std::is_invocable_v<decltype(&BracketHandle::setLeft), BracketHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&CurveHandle::setStartDir), CurveHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&EllipseHandle::setTopLeft), EllipseHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&PixmapHandle::setBottomRight), PixmapHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&RectHandle::setTopLeft), RectHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&RSpanHandle::setLeftEdge), RSpanHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&SpanHandle::setLowerEdge), SpanHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&StraightLineHandle::setPoint1), StraightLineHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&TextHandle::setPosition), TextHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&TracerHandle::setPosition), TracerHandle&, double, double>);
    static_assert(!std::is_invocable_v<decltype(&QCPAxisRect::zoomAt), QCPAxisRect&, QPointF, double>);
    static_assert(!std::is_invocable_v<decltype(&QCPAxisRect::panByPixels), QCPAxisRect&, QPointF>);
    static_assert(!std::is_invocable_v<decltype(&QCPAxisRect::addInset), QCPAxisRect&, QRectF>);
    static_assert(std::is_invocable_v<decltype(&QCPAxisRect::zoomAt), QCPAxisRect&, QCP::Pixels, double>);
    static_assert(std::is_invocable_v<decltype(&QCPAxisRect::panByPixels), QCPAxisRect&, QCP::PixelOffset>);
    static_assert(std::is_invocable_v<decltype(&QCPAxisRect::addInset), QCPAxisRect&, QCP::AxisRatio,
                                      QCP::AxisRatio>);

    auto plot = layoutPlot();
    auto line = plot->add<QCPItemLine>();
    line.setStart(QCP::Data { 1, 2 }).setEnd(QCP::Pixels { 50, 60 });
    QCOMPARE(line->start->coords(), QPointF(1, 2));
    QCOMPARE(line->start->type(), QCPItemPosition::ptPlotCoords);
    QCOMPARE(line->end->coords(), QPointF(50, 60));
    QCOMPARE(line->end->type(), QCPItemPosition::ptAbsolute);
}

void TestCoords::aPlotWithNoSizeDrawsNoData()
{
    // A plot laid out smaller than its margins cannot place data. Every drawable that needs an axis
    // must skip its recording then, instead of replaying NaN pixels: Qt warns on them, and aborts on
    // the ones it hands to its arc code.
    auto plot = std::make_unique<QCustomPlot>();
    QCPAxisRect* ax = plot->axisRect();
    ax->line(std::vector<double> { 0.0, 0.5, 1.0 }, std::vector<double> { 0.0, 0.5, 1.0 });
    auto dots = ax->line(std::vector<double> { 0.25, 0.75 }, std::vector<double> { 0.75, 0.25 });
    dots->setLineStyle(QCPGraph::lsNone);
    dots->setPen(QPen(Qt::red));
    dots->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 10 }));
    ax->add<QCPBars>(std::vector<double> { 0.2, 0.6 }, std::vector<double> { 0.3, 0.7 })->setWidth(0.2);
    auto low = ax->line(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.2, 0.2 });
    auto high = ax->line(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.8, 0.8 });
    QVERIFY(ax->fillBetween(low, high, { .brush = QBrush(QColor(0, 0, 255, 40)) }));
    QVERIFY(ax->text(QCP::Data { 0.5, 0.5 }, "in the data"));
    QVERIFY(ax->ellipse(QCP::Data { 0.2, 0.2 }, QCP::Data { 0.8, 0.8 }, { .pen = QPen(Qt::blue) }));
    QVERIFY(ax->annotation(QCP::Data { 0.9, 0.9 }, QCP::Data { 0.5, 0.5 }, "note"));

    plot->resize(200, 30);
    plot->replot();
    const QRect unsized = plot->axisRect()->rect();
    QVERIFY2(unsized.width() < 1 || unsized.height() < 1, "an axis rect smaller than its margins has no area");

    gPreviousHandler = qInstallMessageHandler(countMessage);
    gMessages = 0;
    plot->replot();
    QVERIFY(!plot->toPixmap(QCPExportOptions { .size = QSize(200, 30) }).isNull());
    qInstallMessageHandler(gPreviousHandler);
    gPreviousHandler = nullptr;
    QVERIFY2(gMessages == 0, "a plot with no size draws nothing, and says nothing, rather than drawing NaN");

    ax->xAxis()->setRange(0, 1);
    ax->yAxis()->setRange(0, 1);
    plot->resize(400, 300);
    plot->replot();
    const QRect rect = plot->axisRect()->rect();
    QVERIFY(!rect.isEmpty());
    const QPointF dot(rect.left() + rect.width() * 0.25, rect.bottom() - rect.height() * 0.75);
    const QImage shot = plot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    int red = 0;
    for (int y = qMax(0, int(dot.y()) - 6); y < qMin(shot.height(), int(dot.y()) + 7); ++y)
        for (int x = qMax(0, int(dot.x()) - 6); x < qMin(shot.width(), int(dot.x()) + 7); ++x)
            if (const QColor pixel = shot.pixelColor(x, y); pixel.red() > 120 && pixel.green() < 90)
                ++red;
    QVERIFY2(red > 0, "once the plot has a size, the data lands where it says");
}

void TestCoords::valueTypesConstructAndCompare()
{
    static_assert(QCP::PixelLength { 3 }.px == 3.0);
    static_assert(QCP::Degrees { 45 }.degrees == 45.0);
    static_assert(QCP::RatioLength { 0.25 }.ratio == 0.25);
    static_assert(QCP::PixelLength { 2 } == QCP::PixelLength { 2 });
    static_assert(QCP::PixelLength { 2 } != QCP::PixelLength { 3 });
    static_assert(QCP::Degrees { 45 } == QCP::Degrees { 45 });
    static_assert(QCP::RatioLength { 0.5 } == QCP::RatioLength { 0.5 });
    static_assert(QCP::CellIndex { 1, 2 } == QCP::CellIndex { 1, 2 });
    static_assert(QCP::GridSize { 3, 4 } != QCP::GridSize { 4, 3 });
    static_assert(QCP::NumberFormat {} == QCP::NumberFormat { 'g', true, false });
    static_assert(QCP::Extent { { 0, 1 }, { 2, 3 } } == QCP::Extent { { 0, 1 }, { 2, 3 } });
    static_assert(QCP::Extent { { 0, 1 }, { 2, 3 } } != QCP::Extent { { 0, 2 }, { 2, 3 } });
    static_assert((45_deg).degrees == 45.0);
    static_assert((2.5_px).px == 2.5);

    const QCP::CellIndex cell;
    QCOMPARE(cell.key, 0);
    QCOMPARE(cell.value, 0);
    const QCP::GridSize grid;
    QCOMPARE(grid.key, 0);
    QCOMPARE(grid.value, 0);
    const QCP::NumberFormat format;
    QCOMPARE(format.format, 'g');
    QVERIFY(format.beautiful);
    QVERIFY(!format.multiplyCross);
    const QCP::Extent extent { QCPRange { 0, 1 }, QCPRange { 2, 3 } };
    QCOMPARE(extent.key, QCPRange(0, 1));
    QCOMPARE(extent.value, QCPRange(2, 3));

    const QCP::Length units { 0.8 };
    const QCP::Length pixels { 12_px };
    const QCP::Length ratio { QCP::RatioLength { 0.1 } };
    QVERIFY(units == QCP::Length { 0.8 });
    QVERIFY(pixels != units);
    QVERIFY(ratio == QCP::Length { QCP::RatioLength { 0.1 } });
    QVERIFY(std::holds_alternative<double>(units.value()));
    QVERIFY(std::holds_alternative<QCP::PixelLength>(pixels.value()));
    QVERIFY(std::holds_alternative<QCP::RatioLength>(ratio.value()));
    QCOMPARE(std::get<QCP::PixelLength>(pixels.value()).px, 12.0);

    const QCP::Pixels fromPoint(QPointF(3, 4));
    QCOMPARE(fromPoint.x, 3.0);
    QCOMPARE(fromPoint.y, 4.0);
    const QCP::Pixels brace { 1, 2 };
    QCOMPARE(brace.x, 1.0);
    QCOMPARE(brace.y, 2.0);
}

void TestCoords::valueTypeArithmetic()
{
    static_assert((QCP::PixelLength { 3 } + QCP::PixelLength { 2 }).px == 5.0);
    static_assert((QCP::PixelLength { 3 } - QCP::PixelLength { 5 }).px == -2.0);
    static_assert((QCP::PixelLength { 3 } * 2.0).px == 6.0);
    static_assert((2.0 * QCP::PixelLength { 3 }).px == 6.0);
    static_assert((QCP::PixelLength { 6 } / 2.0).px == 3.0);
    static_assert((-QCP::PixelLength { 3 }).px == -3.0);
    static_assert((-45_deg).degrees == -45.0);

    const QCP::PixelLength sum = 4_px + 6_px;
    QCOMPARE(sum.px, 10.0);
    QCOMPARE((sum - 2_px).px, 8.0);
    QCOMPARE((sum * 0.5).px, 5.0);
    QCOMPARE((sum / 2.0).px, 5.0);
    QVERIFY(3_px < 4_px);
    QVERIFY(4_px >= 4_px);
}

void TestCoords::valueTypesPrint()
{
    const auto printed = [](const auto& value) {
        QString text;
        QDebug(&text).nospace() << value;
        return text;
    };
    QCOMPARE(printed(5_px), QStringLiteral("PixelLength(5)"));
    QCOMPARE(printed(QCP::RatioLength { 0.25 }), QStringLiteral("RatioLength(0.25)"));
    QCOMPARE(printed(45_deg), QStringLiteral("Degrees(45)"));
    QCOMPARE(printed(QCP::Length { 0.8 }), QStringLiteral("Length(0.8)"));
    QCOMPARE(printed(QCP::Length { 12_px }), QStringLiteral("Length(PixelLength(12))"));
    QCOMPARE(printed(QCP::Length { QCP::RatioLength { 0.1 } }),
             QStringLiteral("Length(RatioLength(0.1))"));
    QCOMPARE(printed(QCP::CellIndex { 1, 2 }), QStringLiteral("CellIndex(1, 2)"));
    QCOMPARE(printed(QCP::GridSize { 3, 4 }), QStringLiteral("GridSize(3, 4)"));
    QCOMPARE(printed(QCP::Extent { QCPRange { 0, 1 }, QCPRange { 2, 3 } }),
             QStringLiteral("Extent(QCPRange(0, 1), QCPRange(2, 3))"));
    QCOMPARE(printed(QCP::NumberFormat { 'f', false, true }),
             QStringLiteral("NumberFormat(format='f', beautiful=false, multiplyCross=true)"));
}

void TestCoords::valueTypesEnforceUnits()
{
    static_assert(!std::is_convertible_v<double, QCP::PixelLength>);
    static_assert(!std::is_convertible_v<int, QCP::PixelLength>);
    static_assert(!std::is_convertible_v<double, QCP::Degrees>);
    static_assert(!std::is_convertible_v<int, QCP::Degrees>);
    static_assert(!std::is_convertible_v<double, QCP::RatioLength>);
    static_assert(std::is_constructible_v<QCP::PixelLength, double>);
    static_assert(std::is_constructible_v<QCP::Degrees, double>);
    static_assert(std::is_constructible_v<QCP::RatioLength, double>);
    static_assert(std::is_convertible_v<int, QCP::Length>);
    static_assert(std::is_convertible_v<double, QCP::Length>);
    static_assert(std::is_convertible_v<QCP::PixelLength, QCP::Length>);
    static_assert(std::is_convertible_v<QCP::RatioLength, QCP::Length>);
    static_assert(!std::is_convertible_v<QCP::Degrees, QCP::Length>);
    static_assert(std::is_constructible_v<QCP::Pixels, QPointF>);
    static_assert(!std::is_convertible_v<QPointF, QCP::Pixels>);
    static_assert(!Addable<QCP::PixelLength, double>);
    static_assert(!Addable<double, QCP::PixelLength>);
    static_assert(!Addable<QCP::PixelLength, QCP::Degrees>);
    static_assert(Subtractable<QCP::PixelLength, QCP::PixelLength>);
    static_assert(!HasTickLengthPair<QCPAxis>);
    static_assert(!SetTickLengthInTakes<QCPAxis, double>);
    static_assert(SetTickLengthInTakes<QCPAxis, QCP::PixelLength>);
    static_assert(!SetTickLabelPaddingTakes<QCPAxis, int>);
    static_assert(!SetMinimumSizeTakes<QCPLayoutElement, int, int>);
    static_assert(!SetIconSizeTakes<QCPLegend, int, int>);
    static_assert(!IconTextPaddingTakes<QCPLegend, int>);
    static_assert(!RowSpacingTakes<QCPLayoutGrid, int>);
    static_assert(!BarWidthTakes<QCPColorScale, int>);
    static_assert(!SetSizeTakes<QCPScatterStyle, double>);
    static_assert(!SetSizeTakes<QCPItemTracer, double>);
    static_assert(!SetWidthTakes<QCPLineEnding, double>);
    static_assert(!SetLengthTakes<QCPItemBracket, double>);
    static_assert(!WhiskerWidthTakes<QCPErrorBars, double>);
    static_assert(!ComponentErrorBarsTakes<QCPGraph, int, int, int, double>);
    static_assert(ComponentErrorBarsTakes<QCPGraph, QCPGraph::ErrorBars>);
    static_assert(!SetTickLabelRotationTakes<QCPAxis, double>);
    static_assert(SetTickLabelRotationTakes<QCPAxis, QCP::Degrees>);
    static_assert(!SetRotationTakes<QCPItemText, double>);
    static_assert(SetRotationTakes<QCPItemText, QCP::Degrees>);
    static_assert(!SetAngleTakes<QCPPolarAxisAngular, double>);
    static_assert(SetAngleTakes<QCPPolarAxisAngular, QCP::Degrees>);
    static_assert(requires(QCPBars& bars, double width) { bars.setWidth(width); });
    static_assert(requires(QCPBars& bars, QCP::PixelLength width) { bars.setWidth(width); });
    static_assert(requires(QCPBars& bars, QCP::RatioLength width) { bars.setWidth(width); });
    static_assert(!WidthTypeTakes<QCPBars, double>);
    static_assert(!WidthTypeTakes<QCPFinancial, double>);
    static_assert(!SpacingTypeTakes<QCPBarsGroup, double>);
    static_assert(requires(QCPBarsGroup& group, QCP::PixelLength spacing) { group.setSpacing(spacing); });
    static_assert(!CurveAnglesTake<QCPConnector, double>);
    static_assert(CurveAnglesTake<QCPConnector, QCP::Degrees>);
    static_assert(std::is_aggregate_v<QCPExportOptions>);
    static_assert(std::is_aggregate_v<QCPFinancialData>);
    static_assert(std::is_aggregate_v<QCPStatisticalBoxData>);
    static_assert(!ToPixmapTakes<QCustomPlot, int, int>);
    static_assert(ToPixmapTakes<QCustomPlot, QCPExportOptions>);
    static_assert(!SavePngTakes<QCustomPlot, int, int>);
    static_assert(SavePngTakes<QCustomPlot, QCPExportOptions>);
    static_assert(!SetComponentFillTakes<QCPGraph, int, double, QBrush>);
    static_assert(SetComponentFillTakes<QCPGraph, QCPGraph::Fill>);
    static_assert(!AddDataTakes<QCPFinancial, double, double, double, double, double>);
    static_assert(AddDataTakes<QCPFinancial, QCPFinancialData>);
    static_assert(!AddDataTakes<QCPStatisticalBox, double, double, double, double, double, double>);
    static_assert(AddDataTakes<QCPStatisticalBox, QCPStatisticalBoxData>);
    static_assert(AddDataTakes<QCPStatisticalBox, QCPStatisticalBoxData, QVector<double>>);
    static_assert(!SetNumberFormatTakes<QCPAxis, QString>);
    static_assert(SetNumberFormatTakes<QCPAxis, QCP::NumberFormat>);
    static_assert(!SetDataSwapDebounceTakes<QCustomPlot, int>);
    static_assert(SetDataSwapDebounceTakes<QCustomPlot, std::chrono::milliseconds>);
    static_assert(!SetBusyShowDelayTakes<QCPPlottable, int>);
    static_assert(SetBusyShowDelayTakes<QCPPlottable, std::chrono::milliseconds>);
    QVERIFY(true);
}

void TestCoords::viewportRatioAndRatioOffsetResolve()
{
    static_assert(!std::is_convertible_v<double, QCP::ViewportRatio>);
    static_assert(!std::is_convertible_v<QCP::AxisRatio, QCP::RatioOffset>);
    static_assert(requires(QCP::AxisRatio ratio, QCP::PixelOffset offset) { ratio + offset; });
    static_assert(requires(QCP::RatioOffset offset, QCP::PixelOffset extra) { offset + extra; });

    const QCP::ViewportRatio viewport { 0.25, 0.75 };
    QCOMPARE(viewport, (QCP::ViewportRatio { 0.25, 0.75 }));
    QVERIFY((viewport != QCP::ViewportRatio { 0.25, 0.5 }));

    const QCP::RatioOffset ratio = QCP::AxisRatio { 0.5, 0.25 } + QCP::PixelOffset { 10, -4 };
    QCOMPARE(ratio.at, (QCP::AxisRatio { 0.5, 0.25 }));
    QCOMPARE(ratio.offset, (QCP::PixelOffset { 10, -4 }));
    QCOMPARE((ratio + QCP::PixelOffset { 1, 2 }),
             (QCP::RatioOffset { QCP::AxisRatio { 0.5, 0.25 }, QCP::PixelOffset { 11, -2 } }));

    QString text;
    QDebug(&text).nospace() << viewport;
    QCOMPARE(text, QStringLiteral("ViewportRatio(0.25, 0.75)"));
    text.clear();
    QDebug(&text).nospace() << ratio;
    QCOMPARE(text, QStringLiteral("RatioOffset(AxisRatio(0.5, 0.25), PixelOffset(10, -4))"));

    auto plot = canvasPlot();
    const QCPDrawFrame frame { QCPTransform(plot->xAxis, plot->yAxis),
                               QCPRatioTransform(plot->axisRect()),
                               QRectF(plot->axisRect()->rect()), QRectF(10, 20, 200, 100) };
    const QPointF resolvedViewport = qcpResolvePosition(frame, viewport, true);
    QVERIFY(nearlyEqual(resolvedViewport.x(), 10 + 0.25 * 200));
    QVERIFY(nearlyEqual(resolvedViewport.y(), 20 + 0.75 * 100));

    const QPointF resolvedRatio = qcpResolvePosition(frame, ratio, true);
    const QCP::Pixels corner = frame.ratio.map(ratio.at);
    QVERIFY(nearlyEqual(resolvedRatio.x(), corner.x + 10));
    QVERIFY(nearlyEqual(resolvedRatio.y(), corner.y - 4));
}
