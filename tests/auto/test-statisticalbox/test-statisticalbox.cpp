#include "test-statisticalbox.h"
#include "internals.h"
#include "painting/draw-commands.h"
#include "reference-image.h"
#include <QImage>
#include <algorithm>
#include <functional>
#include <variant>

using qcp::detail::Internals;

namespace
{
const QString kDir = QStringLiteral("test-reference-m4e");

//! The statistical box of the reference scenes, with what it recorded: the recording is what these
//! tests hold to the reference images.
class RecordingBox : public QCPStatisticalBox
{
public:
    using QCPStatisticalBox::QCPStatisticalBox;

    [[nodiscard]] int recordings() const { return mCore.recordingCount(); }

    [[nodiscard]] int recordedCommands() const { return Internals::recordedCommandCount(mCore); }

    [[nodiscard]] int recordedMarkers() const
    {
        return int(std::ranges::count_if(Internals::recordedList(mCore).commands, [](const auto& command)
                                         { return std::holds_alternative<qcp::MarkersCmd>(command); }));
    }

    [[nodiscard]] const QCPDrawList& iconList() const { return Internals::iconRecordedList(mCore); }
};

struct Scene
{
    QImage image;
    int commands = 0;
};

QImage imageOf(QCustomPlot& plot)
{
    return plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
}

//! The pixels around \a at that are mostly red: what a marker in a red pen leaves.
int redPixelsNear(const QImage& image, const QPointF& at, int radius)
{
    int red = 0;
    for (int y = int(at.y()) - radius; y <= int(at.y()) + radius; ++y)
        for (int x = int(at.x()) - radius; x <= int(at.x()) + radius; ++x)
        {
            if (!image.valid(x, y))
                continue;
            const QColor colour = image.pixelColor(x, y);
            if (colour.red() > 150 && colour.red() > colour.blue() + 60)
                ++red;
        }
    return red;
}

//! The scene the reference suite renders: the same three boxes, width and axes, through a plottable
//! that says what it recorded.
Scene statisticalBoxScene(bool verticalKey, bool selected)
{
    QCustomPlot plot;
    plot.resize(400, 300);
    QFont font = qcp::test::referenceFont();
    font.setPixelSize(10);
    plot.setFont(font);
    for (QCPAxis* axis : plot.axisRect()->axes())
    {
        axis->setTickLabelFont(font);
        axis->setLabelFont(font);
    }
    QCPAxis* key = verticalKey ? plot.yAxis : plot.xAxis;
    QCPAxis* value = verticalKey ? plot.xAxis : plot.yAxis;
    key->setRange(0, 4);
    value->setRange(0, 10);
    auto* box
        = key->axisRect()
              ->add<RecordingBox>(QCPHandle<QCPAxis>(key), QCPHandle<QCPAxis>(value))
              .get();
    box->addData(QCPStatisticalBoxData { .key = 0.8, .minimum = 1.0, .lowerQuartile = 2.5, .median = 4.0, .upperQuartile = 6.0, .maximum = 8.5 });
    box->addData(QCPStatisticalBoxData { .key = 1.8, .minimum = 0.5, .lowerQuartile = 3.0, .median = 5.2, .upperQuartile = 7.0, .maximum = 9.5 });
    box->addData(QCPStatisticalBoxData { .key = 2.8, .minimum = 2.0, .lowerQuartile = 3.5, .median = 5.5, .upperQuartile = 7.5, .maximum = 9.0 });
    box->setWidth(0.5);
    box->setWhiskerWidth(0.3);
    if (selected)
    {
        box->setSelectable(QCP::stDataRange);
        box->setSelection(QCPDataSelection(QCPDataRange(1, 2)));
    }
    plot.replot();
    return { imageOf(plot), box->recordedCommands() };
}

//! A plot to poke at: three boxes with outliers, so every part of the drawing is recorded.
RecordingBox* makeBoxPlot(QCustomPlot& plot)
{
    plot.resize(400, 300);
    plot.xAxis->setRange(0, 4);
    plot.yAxis->setRange(0, 10);
    auto* box = plot.add<RecordingBox>().get();
    box->addData(QCPStatisticalBoxData { .key = 0.8, .minimum = 1.0, .lowerQuartile = 2.5, .median = 4.0, .upperQuartile = 6.0, .maximum = 8.5 });
    box->addData(QCPStatisticalBoxData { .key = 1.8, .minimum = 0.5, .lowerQuartile = 3.0, .median = 5.2, .upperQuartile = 7.0, .maximum = 9.5 });
    box->addData(QCPStatisticalBoxData { .key = 2.8, .minimum = 2.0, .lowerQuartile = 3.5, .median = 5.5, .upperQuartile = 7.5, .maximum = 9.0 });
    box->setOutliers(QVector<double> { 0.8, 0.8 }, QVector<double> { 0.6, 9.2 });
    box->setWidth(0.5);
    box->setWhiskerWidth(0.3);
    plot.replot();
    return box;
}
} // namespace

void TestStatisticalBox::recordedBoxesMatchTheirReferences_data()
{
    QTest::addColumn<bool>("verticalKey");
    QTest::addColumn<bool>("selected");
    QTest::addColumn<QString>("name");
    QTest::newRow("plain") << false << false << QStringLiteral("statbox-plain.png");
    QTest::newRow("vertical-key") << true << false << QStringLiteral("statbox-vertical-key.png");
    QTest::newRow("selected") << false << true << QStringLiteral("statbox-selected.png");
}

void TestStatisticalBox::recordedBoxesMatchTheirReferences()
{
    QFETCH(bool, verticalKey);
    QFETCH(bool, selected);
    QFETCH(QString, name);
    const Scene scene = statisticalBoxScene(verticalKey, selected);
    QVERIFY2(scene.commands > 0, "the statistical box recorded nothing");
    QString why;
    QVERIFY2(qcp::test::matchesReference(scene.image, kDir, name, &why),
             qPrintable(QStringLiteral("%1: %2").arg(name, why)));
}

void TestStatisticalBox::everyStyleSetterReRecords()
{
    QCustomPlot plot;
    RecordingBox* box = makeBoxPlot(plot);
    QVERIFY2(box->recordedCommands() > 0, "the statistical box recorded nothing");
    const auto reRecords = [&](const std::function<void()>& change)
    {
        const int before = box->recordings();
        change();
        plot.replot();
        return box->recordings() == before + 1;
    };
    QVERIFY2(reRecords([&] { box->setWidth(0.3); }), "setWidth did not remake the recording");
    QVERIFY2(reRecords([&] { box->setWhiskerWidth(0.1); }),
             "setWhiskerWidth did not remake the recording");
    QVERIFY2(reRecords([&] { box->setWhiskerPen(QPen(Qt::red)); }),
             "setWhiskerPen did not remake the recording");
    QVERIFY2(reRecords([&] { box->setWhiskerBarPen(QPen(Qt::blue)); }),
             "setWhiskerBarPen did not remake the recording");
    QVERIFY2(reRecords([&] { box->setWhiskerAntialiased(true); }),
             "setWhiskerAntialiased did not remake the recording");
    QVERIFY2(reRecords([&] { box->setMedianPen(QPen(Qt::green)); }),
             "setMedianPen did not remake the recording");
    QVERIFY2(reRecords([&] { box->setOutlierStyle(QCPScatterStyle(QCPScatterStyle::ssCross,QCP::PixelLength { 8 })); }),
             "setOutlierStyle did not remake the recording");
    QVERIFY2(reRecords([&] { box->setPen(QPen(Qt::darkCyan)); }),
             "setPen did not remake the recording");
    QVERIFY2(reRecords([&] { box->setBrush(QBrush(Qt::yellow)); }),
             "setBrush did not remake the recording");
    box->setSelectable(QCP::stDataRange);
    QVERIFY2(reRecords([&] { box->setSelection(QCPDataSelection(QCPDataRange(1, 2))); }),
             "a selection change did not remake the recording");
}

// 2.x applied the box's pen to an outlier style that carries none of its own.
void TestStatisticalBox::anUnstyledOutlierMarkerTakesTheBoxPen()
{
    QCustomPlot plot;
    RecordingBox* box = makeBoxPlot(plot);
    box->setPen(QPen(Qt::red, 2));
    box->setOutlierStyle(QCPScatterStyle(QCPScatterStyle::ssDisc,QCP::PixelLength { 5 }));
    plot.replot();
    const QPointF outlier(plot.xAxis->coordToPixel(0.8), plot.yAxis->coordToPixel(9.2));
    QVERIFY2(redPixelsNear(imageOf(plot), outlier, 6) > 0,
             "the outlier marker is not drawn in the box's pen");
}

// The legend row paints the icon from a recording of its own, boxed by the unit square, and not
// from the chart's data: the icon is drawn even with no data at all.
// Even when only one of them is selected: the two then draw apart.
void TestStatisticalBox::boxesAtOneKeyDrawTheirOutliersOnce()
{
    QCustomPlot plot;
    plot.xAxis->setRange(0, 2);
    plot.yAxis->setRange(0, 10);
    const auto boxes = plot.axisRect()->add<RecordingBox>();
    boxes->setSelectable(QCP::stMultipleDataRanges);
    boxes->addData(QCPStatisticalBoxData { .key = 1, .minimum = 1, .lowerQuartile = 2, .median = 3, .upperQuartile = 4, .maximum = 5 }, { 8 });
    boxes->addData(QCPStatisticalBoxData { .key = 1, .minimum = 2, .lowerQuartile = 3, .median = 4, .upperQuartile = 5, .maximum = 6 });
    const auto markersWith = [&](const QCPDataSelection& selection) {
        boxes->setSelection(selection);
        plot.replot();
        return boxes->recordedMarkers();
    };
    QCOMPARE(markersWith(QCPDataSelection()), 1);
    QCOMPARE(markersWith(QCPDataSelection(QCPDataRange(0, 1))), 1);
    QCOMPARE(markersWith(QCPDataSelection(QCPDataRange(1, 2))), 1);
}

void TestStatisticalBox::theLegendIconIsRecorded()
{
    QCustomPlot plot;
    auto* box = plot.add<RecordingBox>().get();
    plot.legend->setVisible(true);
    [[maybe_unused]] const QPixmap painted = plot.toPixmap(QCPExportOptions { .size = QSize(300, 200) });
    const QCPDrawList& icon = box->iconList();
    QVERIFY2(!icon.commands.empty(), "the legend icon was not recorded");
    // The icon names positions in the icon rect: no data box, or the replay would fit it.
    QVERIFY2(!icon.data.keyBounded && !icon.data.valueBounded,
    "the icon records in the icon rect, not in data coordinates");
}

namespace
{
//! Pixels of the first legend row's icon that are neither the background nor \a fill: the soft
//! edges antialiasing leaves.
int blendedIconPixels(QCustomPlot& plot, const QColor& fill)
{
    // The export paints half a pixel off the grid: a 20 px icon puts every edge between pixels.
    plot.legend->setIconSize(QSize(32, 20));
    // The plot's default forces antialiasing on every plottable: each layerable keeps its own here.
    plot.setAntialiasedElements(QCP::aeNone);
    plot.resize(400, 300);
    const QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300), .scale = 1.0 }).toImage();
    const QRect icon(plot.legend->item(0)->rect().topLeft(), plot.legend->iconSize());
    int blended = 0;
    for (int y = icon.top(); y <= icon.bottom(); ++y)
        for (int x = icon.left(); x <= icon.right(); ++x)
        {
            const QColor pixel = image.pixelColor(x, y);
            if (pixel != QColor(Qt::white) && pixel != fill)
                ++blended;
        }
    return blended;
}
} // namespace

// The icon is drawn with the plottable's antialiasing setting, not the legend row's: the box's
// fractional edges stay hard when the box is not antialiased, and soften when it is.
void TestStatisticalBox::theLegendIconKeepsTheAntialiasingSetting()
{
    const QColor fill(Qt::red);
    const auto blended = [&](bool antialiased)
    {
        QCustomPlot plot;
        auto* box = plot.add<QCPStatisticalBox>().get();
        box->setPen(Qt::NoPen);
        box->setBrush(fill);
        box->setAntialiased(antialiased);
        plot.legend->setVisible(true);
        return blendedIconPixels(plot, fill);
    };
    QCOMPARE(blended(false), 0);
    QVERIFY2(blended(true) > 0, "the icon of an antialiased box has hard edges");
}
