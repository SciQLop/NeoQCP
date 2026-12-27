#include "test-vector-field.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "qcustomplot.h"

#include <painting/draw-commands.h>

#include <painting/painter.h>

#include <QCoreApplication>
#include <QImage>
#include <QSignalSpy>
#include <cmath>
#include <functional>
#include <limits>
#include <variant>
#include <span>
#include <vector>

using qcp::detail::Internals;

namespace
{
QCPHandle<QCPVectorField> fieldSample(QCPAxisRect* rect)
{
    return rect->quiver(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 },
                        std::vector<double> { 1.0, 0.0 }, std::vector<double> { 0.0, 1.0 },
                        { .unitsPerPixel = 0.1, .pivot = QCPVectorField::Pivot::Tail,
                          .name = QStringLiteral("wind") });
}

std::vector<QCP::PixelOffset> lineDeltas(
    std::span<const qcp::QCPDrawCommand> commands)
{
    std::vector<QCP::PixelOffset> deltas;
    for (const qcp::QCPDrawCommand& command : commands)
        if (const auto* line = std::get_if<qcp::LineCmd>(&command))
        {
            const auto* a = std::get_if<QCP::DataOffset>(&line->a);
            const auto* b = std::get_if<QCP::DataOffset>(&line->b);
            if (a && b)
                deltas.push_back(QCP::PixelOffset { b->offset.dx - a->offset.dx,
                                                    b->offset.dy - a->offset.dy });
        }
    return deltas;
}

int paintedExtentX(const QImage& image)
{
    int left = image.width();
    int right = -1;
    for (int x = 0; x < image.width(); ++x)
        for (int y = 0; y < image.height(); ++y)
            if (qAlpha(image.pixel(x, y)) > 0)
            {
                left = std::min(left, x);
                right = std::max(right, x);
            }
    return right < left ? 0 : right - left + 1;
}
} // namespace

void TestVectorField::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(-1, 2);
    mPlot->yAxis->setRange(-1, 2);
}

void TestVectorField::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
    mField = nullptr;
}

void TestVectorField::recordedArrowsFollowTheScaleAndAngle()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    mPlot->replot();
    std::vector<QCP::PixelOffset> deltas;
    int heads = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mField->mCore).commands)
        if (const auto* line = std::get_if<qcp::LineCmd>(&command))
        {
            const auto* a = std::get_if<QCP::DataOffset>(&line->a);
            const auto* b = std::get_if<QCP::DataOffset>(&line->b);
            QVERIFY(a && b);
            deltas.push_back(QCP::PixelOffset { b->offset.dx - a->offset.dx,
                                               b->offset.dy - a->offset.dy });
        }
        else if (std::holds_alternative<qcp::PolygonCmd>(command))
            ++heads;
    QCOMPARE(deltas.size(), std::size_t(2));
    QCOMPARE(heads, 2);
    QCOMPARE(deltas[0].dx, 10.0);
    QCOMPARE(deltas[0].dy, 0.0);
    QCOMPARE(deltas[1].dx, 0.0);
    QCOMPARE(deltas[1].dy, -10.0);
}

void TestVectorField::pivotsMoveTheArrow()
{
    const auto field = mPlot->axisRect()->quiver(
        std::vector<double> { 0.0 }, std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
        std::vector<double> { 0.0 },
        { .unitsPerPixel = 0.1, .pivot = QCPVectorField::Pivot::Middle });
    QVERIFY(field);
    mField = field.get();
    mPlot->replot();
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mField->mCore).commands)
        if (const auto* line = std::get_if<qcp::LineCmd>(&command))
        {
            const auto* a = std::get_if<QCP::DataOffset>(&line->a);
            const auto* b = std::get_if<QCP::DataOffset>(&line->b);
            QVERIFY(a && b);
            QCOMPARE(a->offset.dx, -5.0);
            QCOMPARE(b->offset.dx, 5.0);
        }
    mField->setPivot(QCPVectorField::Pivot::Tip);
    mPlot->replot();
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mField->mCore).commands)
        if (const auto* line = std::get_if<qcp::LineCmd>(&command))
        {
            const auto* a = std::get_if<QCP::DataOffset>(&line->a);
            const auto* b = std::get_if<QCP::DataOffset>(&line->b);
            QVERIFY(a && b);
            QCOMPARE(a->offset.dx, -10.0);
            QCOMPARE(b->offset.dx, 0.0);
        }
}

void TestVectorField::zeroVectorDrawsADotAndNanDrawsNothing()
{
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { 0.0, 1.0, 2.0 }, std::vector<double> { 0.0, 1.0, 2.0 },
                          std::vector<double> { 0.0, std::nan(""), 1.0 },
                          std::vector<double> { 0.0, 1.0, 0.0 }, { .unitsPerPixel = 0.1 })
                 .get();
    QVERIFY(mField);
    mPlot->replot();
    int lines = 0, heads = 0, dots = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mField->mCore).commands)
    {
        lines += std::holds_alternative<qcp::LineCmd>(command);
        heads += std::holds_alternative<qcp::PolygonCmd>(command);
        dots += std::holds_alternative<qcp::CircleCmd>(command);
    }
    QCOMPARE(lines, 1);
    QCOMPARE(heads, 1);
    QCOMPARE(dots, 1);
}

void TestVectorField::defaultScaleFitsTheLongestArrowToThePointSpacing()
{
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 0.0 },
                          std::vector<double> { 2.0, 0.0 }, std::vector<double> { 0.0, 0.0 })
                 .get();
    QVERIFY(mField);
    mPlot->replot();
    const double spacing = std::abs(mPlot->xAxis->coordToPixel(1.0) - mPlot->xAxis->coordToPixel(0.0));
    double longest = 0.0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mField->mCore).commands)
        if (const auto* line = std::get_if<qcp::LineCmd>(&command))
        {
            const auto* a = std::get_if<QCP::DataOffset>(&line->a);
            const auto* b = std::get_if<QCP::DataOffset>(&line->b);
            QVERIFY(a && b);
            longest = std::max(longest, std::hypot(b->offset.dx - a->offset.dx,
                                                   b->offset.dy - a->offset.dy));
        }
    QVERIFY(std::abs(longest - spacing) < 1e-6);
}

void TestVectorField::defaultScaleUsesThePointBoxOnEachAxisScale()
{
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { 0.0, 1.0, 0.0, 1.0 },
                          std::vector<double> { 0.0, 0.0, 1.0, 1.0 },
                          std::vector<double> { 2.0, 0.0, 0.0, 0.0 },
                          std::vector<double> { 0.0, 0.0, 0.0, 0.0 })
                 .get();
    QVERIFY(mField);
    mPlot->replot();
    const double keyPixels = std::abs(mPlot->xAxis->coordToPixel(1.0)
                                      - mPlot->xAxis->coordToPixel(0.0));
    const double valuePixels = std::abs(mPlot->yAxis->coordToPixel(1.0)
                                        - mPlot->yAxis->coordToPixel(0.0));
    const double meanDistance = std::sqrt(keyPixels * valuePixels / 4.0);
    QVERIFY(keyPixels != valuePixels);
    const auto deltas = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(deltas.size(), std::size_t(1));
    const double longest = std::hypot(deltas[0].dx, deltas[0].dy);
    QVERIFY(std::abs(longest - meanDistance) < 1e-6);
}

void TestVectorField::defaultScaleIsTheSameAcrossAPan()
{
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { 0.0, 10.0 }, std::vector<double> { 0.0, 0.0 },
                          std::vector<double> { 1.0, 1.0 }, std::vector<double> { 0.0, 0.0 })
                 .get();
    QVERIFY(mField);
    mPlot->replot();
    const int recorded = mField->mCore.recordingCount();
    auto before = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QVERIFY(!before.empty());
    QVERIFY(before[0].dx > 0.0);
    mPlot->xAxis->setRange(8.0, 11.0);
    mPlot->replot();
    QVERIFY(mField->mCore.recordingCount() > recorded);
    const auto after = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QVERIFY(!after.empty());
    QCOMPARE(after[0].dx, before[0].dx);
    QCOMPARE(after[0].dy, before[0].dy);
}

void TestVectorField::arrowsFollowVerticalAndReversedAxes()
{
    const QCPHandle<QCPVectorField> field = mPlot->axisRect()->quiver(
        std::vector<double> { 0.0 }, std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
        std::vector<double> { 1.0 },
        { .unitsPerPixel = 0.1, .keyAxis = QCPHandle<QCPAxis>(mPlot->yAxis),
          .valueAxis = QCPHandle<QCPAxis>(mPlot->xAxis) });
    QVERIFY(field);
    mField = field.get();
    const QCP::PixelOffset expectedNormal { 10.0, -10.0 };
    mPlot->replot();
    auto deltas = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(deltas.size(), std::size_t(1));
    QCOMPARE(deltas[0].dx, expectedNormal.dx);
    QCOMPARE(deltas[0].dy, expectedNormal.dy);
    mPlot->yAxis->setRangeReversed(true);
    mPlot->replot();
    deltas = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(deltas[0].dx, 10.0);
    QCOMPARE(deltas[0].dy, 10.0);
    mPlot->xAxis->setRangeReversed(true);
    mPlot->replot();
    deltas = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(deltas[0].dx, -10.0);
    QCOMPARE(deltas[0].dy, 10.0);
    mPlot->yAxis->setRangeReversed(false);
    mPlot->replot();
    deltas = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(deltas[0].dx, -10.0);
    QCOMPARE(deltas[0].dy, -10.0);
}

void TestVectorField::colorsFollowTheLength()
{
    const auto field = mPlot->axisRect()->quiver(
        std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 0.0 },
        std::vector<double> { 1.0, 2.0 }, std::vector<double> { 0.0, 0.0 },
        { .unitsPerPixel = 0.1, .colorByLength = true });
    QVERIFY(field);
    mField = field.get();
    bool found = false;
    QCOMPARE(mField->colorDataBounds(found), QCPRange(1, 2));
    QVERIFY(found);
    QVERIFY(mField->colorScale());
    mPlot->replot();
    QCPColorGradient gradient = mField->gradient();
    const QColor low = QColor::fromRgba(
        qUnpremultiply(gradient.color(1.0, mField->dataRange(), mField->dataScale())));
    const QColor high = QColor::fromRgba(
        qUnpremultiply(gradient.color(2.0, mField->dataRange(), mField->dataScale())));
    QVERIFY(low != high);
    std::vector<QColor> pens;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(mField->mCore).commands)
        if (const auto* line = std::get_if<qcp::LineCmd>(&command))
            pens.push_back(line->pen.color());
    QCOMPARE(pens.size(), std::size_t(2));
    QCOMPARE(pens[0], low);
    QCOMPARE(pens[1], high);
}

void TestVectorField::keyArrowIsTheLegendRowAndIcon()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    mField->setKeyArrow(5.0, QStringLiteral("5 m/s"));
    QCOMPARE(mField->keyArrowLength(), 5.0);
    QCOMPARE(mField->keyArrowText(), QStringLiteral("5 m/s"));
    QCOMPARE(mField->name(), QStringLiteral("wind"));
    QCOMPARE(mField->legendText(), QStringLiteral("5 m/s"));
    mPlot->legend->setVisible(true);
    mPlot->replot();
    bool row = false;
    for (int i = 0; i < mPlot->legend->itemCount(); ++i)
    {
        auto* item = qobject_cast<QCPPlottableLegendItem*>(mPlot->legend->item(i).get());
        if (item && item->plottable().get() == mField)
            row = true;
    }
    QVERIFY(row);
    const int rowWidth = mPlot->legend->outerRect().width();
    mField->setKeyArrow(5.0, QStringLiteral("a much longer key arrow label"));
    mPlot->replot();
    QVERIFY(mPlot->legend->outerRect().width() > rowWidth);
    QVERIFY(Internals::iconRecordedList(mField->mCore).commands.size() > 0);
}

void TestVectorField::keyArrowIconFollowsTheScale()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    mField->setKeyArrow(5.0, QStringLiteral("5 m/s"));
    mPlot->legend->setVisible(true);
    mPlot->replot();
    const auto extent = [this]()
    {
        QImage image(200, 40, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QCPPainter painter(&image);
        for (const qcp::QCPDrawCommand& command : Internals::iconRecordedList(mField->mCore).commands)
            if (const auto* paint = std::get_if<qcp::PainterCmd>(&command))
                (*paint->callback)(painter, QCPTransform::fitted(QCPDataBox { 0.0, 1.0, 0.0, 1.0 },
                                                                  QRectF(0, 0, 200, 40)));
        painter.end();
        return paintedExtentX(image);
    };
    const int wide = extent();
    QVERIFY(wide >= 48 && wide <= 52);
    mField->setUnitsPerPixel(0.2);
    mPlot->replot();
    const int narrow = extent();
    QVERIFY(narrow >= 23 && narrow <= 27);
}

void TestVectorField::arrowReachesIntoTheViewFromOutside()
{
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { 2.05 }, std::vector<double> { 0.0 },
                          std::vector<double> { -1.0 }, std::vector<double> { 0.0 },
                          { .unitsPerPixel = 0.1 })
                 .get();
    QVERIFY(mField);
    mPlot->replot();
    QCOMPARE(lineDeltas(Internals::recordedList(mField->mCore).commands).size(), std::size_t(1));
}

void TestVectorField::clickSelectsTheArrowRow()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    mPlot->setInteractions(QCP::iSelectPlottables);
    mPlot->replot();
    const QPointF tail = mField->coordsToPixels(0.0, 0.0);
    const QPointF pixel = tail + QPointF(5.0, 0.0);
    QTest::mouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, pixel.toPoint());
    QVERIFY(mField->selected());
    QVERIFY(mField->selection().contains(0));
}

void TestVectorField::rectangleSelectsRowsInTheRect()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    mPlot->replot();
    const QPointF topLeft = mField->coordsToPixels(0.8, 1.2);
    const QPointF bottomRight = mField->coordsToPixels(1.2, 0.8);
    const QCPDataSelection selection
        = mField->interface1D()->selectTestRect(QRectF(topLeft, bottomRight), false);
    QVERIFY(selection.contains(1));
    QVERIFY(!selection.contains(0));
}

void TestVectorField::rangesCoverTheDrawableArrows()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    bool found = false;
    QCOMPARE(mField->getKeyRange(found), QCPRange(0, 1));
    QVERIFY(found);
    QCOMPARE(mField->getValueRange(found), QCPRange(0, 1));
    QVERIFY(found);
}

void TestVectorField::emptyDataHasNoRange()
{
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { }, std::vector<double> { },
                          std::vector<double> { }, std::vector<double> { })
                 .get();
    QVERIFY(mField);
    bool found = true;
    (void)mField->getKeyRange(found);
    QVERIFY(!found);
    found = true;
    (void)mField->getValueRange(found);
    QVERIFY(!found);
}

void TestVectorField::oneArrowHasItsPointRange()
{
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { 1.0 }, std::vector<double> { 2.0 },
                          std::vector<double> { 3.0 }, std::vector<double> { 4.0 },
                          { .unitsPerPixel = 0.1 })
                 .get();
    QVERIFY(mField);
    bool found = false;
    QCOMPARE(mField->getKeyRange(found), QCPRange(1, 1));
    QVERIFY(found);
    QCOMPARE(mField->getValueRange(found), QCPRange(2, 2));
    QVERIFY(found);
    mPlot->replot();
}

void TestVectorField::logAxisRangeStaysPositive()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(0.1, 100);
    mPlot->yAxis->setScale(QCPScale::log());
    mPlot->yAxis->setRange(0.1, 100);
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { 1.0, 10.0 }, std::vector<double> { 2.0, 20.0 },
                          std::vector<double> { 1.0, 1.0 }, std::vector<double> { 0.0, 0.0 },
                          { .unitsPerPixel = 0.1 })
                 .get();
    QVERIFY(mField);
    bool found = false;
    const QCPRange keys = mField->getKeyRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(keys.lower > 0.0);
    const QCPRange values = mField->getValueRange(found, QCP::sdPositive);
    QVERIFY(found);
    QVERIFY(values.lower > 0.0);
    mPlot->replot();
}

void TestVectorField::feedReplacesRows()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    const QCPVectorFieldFeed feed = mField->feed();
    feed.setData(std::vector<double> { 0.0 }, std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
                 std::vector<double> { 1.0 });
    QCOMPARE(mField->dataCount(), 2);
    QCoreApplication::processEvents();
    QCOMPARE(mField->dataCount(), 1);
    QCOMPARE(mField->at(0).v, 1.0);
}

void TestVectorField::setDataReplacesRows()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    mField->setData(std::vector<double> { 5.0 }, std::vector<double> { 6.0 }, std::vector<double> { 7.0 },
                    std::vector<double> { 8.0 });
    QCOMPARE(mField->dataCount(), 1);
    QCOMPARE(mField->at(0).key, 5.0);
    QCOMPARE(mField->at(0).u, 7.0);
}

void TestVectorField::aPanKeepsTheRecording()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    mPlot->replot();
    mPlot->replot();
    const int recorded = mField->mCore.recordingCount();
    mPlot->xAxis->setRange(-0.9, 2.1);
    mPlot->replot();
    QCOMPARE(mField->mCore.recordingCount(), recorded);
}

void TestVectorField::aZoomRecordsAgain()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    mPlot->replot();
    mPlot->replot();
    const int recorded = mField->mCore.recordingCount();
    mPlot->xAxis->setRange(-1, 1);
    mPlot->replot();
    QVERIFY(mField->mCore.recordingCount() > recorded);
}

void TestVectorField::mismatchedDataIsRefusedAndChangesNothing()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    const test_misuse::Scoped misuse;
    mField->setData(QVector<double> { 0.0, 1.0 }, QVector<double> { 0.0 }, QVector<double> { 1.0 },
                    QVector<double> { 1.0 });
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mField->dataCount(), 2);
    QCOMPARE(mField->at(0).u, 1.0);
}

void TestVectorField::mismatchedShortcutColumnsAreRefused()
{
    const test_misuse::Scoped misuse;
    const int before = mPlot->plottableCount();
    const auto field = mPlot->axisRect()->quiver(
        std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
        std::vector<double> { 1.0 });
    QVERIFY(!field);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(mPlot->plottableCount(), before);
}

void TestVectorField::invalidOptionsAreRefused()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    const test_misuse::Scoped misuse;
    mField->setUnitsPerPixel(0.0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(*mField->unitsPerPixel(), 0.1);
    const auto bad = mPlot->axisRect()->quiver(
        std::vector<double> { 0.0 }, std::vector<double> { 0.0 }, std::vector<double> { 1.0 },
        std::vector<double> { 0.0 }, { .unitsPerPixel = -1.0 });
    QVERIFY(!bad);
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
}

void TestVectorField::settersHavePropertiesAndNotify()
{
    const auto field = fieldSample(mPlot->axisRect());
    QVERIFY(field);
    mField = field.get();
    const QMetaObject* meta = mField->metaObject();
    for (const char* name : { "pivot", "unitsPerPixel", "keyArrowLength", "keyArrowText" })
    {
        const int index = meta->indexOfProperty(name);
        QVERIFY2(index >= 0, name);
        QVERIFY(meta->property(index).hasNotifySignal());
    }
    QSignalSpy pivotSpy(mField, &QCPVectorField::pivotChanged);
    QSignalSpy unitsSpy(mField, &QCPVectorField::unitsPerPixelChanged);
    QSignalSpy arrowSpy(mField, &QCPVectorField::keyArrowChanged);
    QVERIFY(mField->setProperty("pivot", QVariant::fromValue(QCPVectorField::Pivot::Tip)));
    QVERIFY(mField->setProperty("keyArrowLength", 3.0));
    QVERIFY(mField->setProperty("keyArrowText", QStringLiteral("3 m/s")));
    mField->setUnitsPerPixel(0.2);
    QCOMPARE(pivotSpy.count(), 1);
    QCOMPARE(arrowSpy.count(), 2);
    QCOMPARE(unitsSpy.count(), 1);
    QCOMPARE(mField->property("pivot").value<QCPVectorField::Pivot>(),
             QCPVectorField::Pivot::Tip);
    QCOMPARE(mField->property("keyArrowLength").toDouble(), 3.0);
    QCOMPARE(mField->property("keyArrowText").toString(), QStringLiteral("3 m/s"));
    QCOMPARE(*mField->unitsPerPixel(), 0.2);
}

void TestVectorField::aZoomOfEitherAxisFitsTheArrowsAgain()
{
    const std::vector<double> x { 0.0, 1.0, 0.0, 1.0 }, y { 0.0, 0.0, 1.0, 1.0 };
    const std::vector<double> u { 1.0, 1.0, 1.0, 1.0 }, v { 1.0, 1.0, 1.0, 1.0 };
    mField = mPlot->axisRect()->quiver(x, y, u, v).get();
    QVERIFY(mField);
    mPlot->replot();
    for (QCPAxis* axis : { mPlot->yAxis, mPlot->xAxis })
    {
        const auto before = lineDeltas(Internals::recordedList(mField->mCore).commands);
        QVERIFY(!before.empty());
        axis->setRange(axis->range().lower / 2.0, axis->range().upper / 2.0);
        mPlot->replot();
        const auto after = lineDeltas(Internals::recordedList(mField->mCore).commands);
        QCOMPARE(after.size(), before.size());
        // An arrow is as long as the mean spacing of the four rows, which spread over a unit square.
        const double width = std::abs(mPlot->xAxis->coordToPixel(1.0) - mPlot->xAxis->coordToPixel(0.0));
        const double height = std::abs(mPlot->yAxis->coordToPixel(1.0) - mPlot->yAxis->coordToPixel(0.0));
        QVERIFY(std::abs(std::hypot(after[0].dx, after[0].dy) - std::sqrt(width * height / 4.0)) < 1e-6);
        QVERIFY(after[0].dx > 1.3 * before[0].dx);
    }
}

void TestVectorField::arrowsKeepTheirLengthOverALogPan()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(1.0, 100.0);
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { 1.0, 10.0, 100.0 }, std::vector<double> { 0.0, 0.0, 0.0 },
                          std::vector<double> { 1.0, 1.0, 1.0 }, std::vector<double> { 0.0, 0.0, 0.0 })
                 .get();
    QVERIFY(mField);
    mPlot->replot();
    const auto before = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(before.size(), std::size_t(3));
    mPlot->xAxis->setRange(1000.0, 100000.0); // far beyond the window that was recorded
    mPlot->replot();
    mPlot->xAxis->setRange(2.0, 200.0);
    mPlot->replot();
    const auto after = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(after.size(), std::size_t(3));
    QVERIFY(std::abs(after[0].dx - before[0].dx) < 1e-6);
}

void TestVectorField::aNegativeLogAxisPlacesItsArrows()
{
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->xAxis->setRange(-100.0, -1.0);
    // The row at +5 has no place on this axis: it must not stretch the box of the default scale.
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { -100.0, -1.0, 5.0 }, std::vector<double> { 0.0, 0.0, 0.0 },
                          std::vector<double> { 1.0, 1.0, 1.0 }, std::vector<double> { 0.0, 0.0, 0.0 })
                 .get();
    QVERIFY(mField);
    mPlot->replot();
    const auto deltas = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(deltas.size(), std::size_t(2));
    QVERIFY(std::abs(deltas[0].dx - mPlot->axisRect()->width()) <= 1.0);
}

void TestVectorField::aPolarAreaRefusesTheField()
{
    QCustomPlot plot;
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    const test_misuse::Scoped misuse;
    QVERIFY(!area->add<QCPVectorField>());
    QVERIFY(!test_misuse::calls.empty());
}

void TestVectorField::theLegendFollowsTheKeyArrow()
{
    const auto field = mPlot->axisRect()->quiver(
        std::vector<double> { 0.0, 1.0 }, std::vector<double> { 0.0, 1.0 },
        std::vector<double> { 1.0, 0.0 }, std::vector<double> { 0.0, 1.0 });
    QVERIFY(field);
    mPlot->legend->setVisible(true);
    mPlot->xAxis->setTickLabels(false); // wider ones move the rect, and the legend with it
    mPlot->layer("legend")->setMode(QCPLayer::lmBuffered); // not painted with the axes
    const auto repaintsTheLegend = [&](const std::function<void()>& change)
    {
        mPlot->replot();
        const auto buffer = mPlot->layer("legend")->mPaintBuffer.toStrongRef();
        const bool clean = buffer && !buffer->contentDirty();
        change();
        return clean && buffer->contentDirty();
    };
    QVERIFY(repaintsTheLegend([&] { field->setKeyArrow(1.0, QStringLiteral("1 m/s")); }));
    QVERIFY(repaintsTheLegend([&] { mPlot->xAxis->setRange(-2, 4); }));
    QVERIFY(repaintsTheLegend([&] { field->setUnitsPerPixel(0.1); }));
    QVERIFY(!repaintsTheLegend([&] { mPlot->xAxis->setRange(-3, 6); })); // the scale is fixed now
}

void TestVectorField::arrowsInOneRowAreAsLongAsTheirSpacing()
{
    const std::vector<double> x { 0.0, 1.0, 2.0, 3.0, 4.0 }, zero(5, 0.0), one(5, 1.0);
    mField = mPlot->axisRect()->quiver(x, zero, one, zero).get();
    QVERIFY(mField);
    mPlot->replot();
    const double spacing = std::abs(mPlot->xAxis->coordToPixel(1.0) - mPlot->xAxis->coordToPixel(0.0));
    const auto deltas = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(deltas.size(), std::size_t(5));
    for (const QCP::PixelOffset& delta : deltas)
        QVERIFY(std::abs(std::hypot(delta.dx, delta.dy) - spacing) < 1e-6);
}

void TestVectorField::arrowsAtOnePlaceHaveALength()
{
    mField = mPlot->axisRect()
                 ->quiver(std::vector<double> { 1.0, 1.0 }, std::vector<double> { 2.0, 2.0 },
                          std::vector<double> { 3.0, 0.0 }, std::vector<double> { 4.0, 2.5 })
                 .get();
    QVERIFY(mField);
    mPlot->replot();
    const auto deltas = lineDeltas(Internals::recordedList(mField->mCore).commands);
    QCOMPARE(deltas.size(), std::size_t(2));
    const double longest = std::hypot(deltas[0].dx, deltas[0].dy);
    QVERIFY(longest > 10.0 && longest < mPlot->axisRect()->width() / 2.0);
    QVERIFY(std::abs(std::hypot(deltas[1].dx, deltas[1].dy) - longest / 2.0) < 1e-6);
}
