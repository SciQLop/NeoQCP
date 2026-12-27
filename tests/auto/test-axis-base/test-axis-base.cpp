#include "test-axis-base.h"
#include "misuse-recorder.h"
#include "polar/angularaxis.h"
#include "polar/polar-area.h"
#include "polar/radialaxis.h"
#include <cmath>
#include <memory>
#include "misuse.h"

namespace
{
void settle(QCustomPlot& plot)
{
    plot.resize(400, 300);
    plot.replot();
    for (int i = 0; i < 10 && plot.isRepaintQueued(); ++i)
        QCoreApplication::processEvents();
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

//! The area alone in the layout, with its one radial axis spanning [0, 1].
QCPPolarArea* polarArea(QCustomPlot& plot)
{
    plot.plotLayout()->clear();
    auto* area = new QCPPolarArea(&plot);
    QCP_CHECK(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)),
              "the layout cannot take the element");
    area->angularAxis()->setRange(0, 360);
    area->radialAxis()->setRange(0, 1);
    settle(plot);
    return area;
}
//! Range, and one known value with the fraction of the axis it lands at, per scale kind.
struct ScaleCase
{
    QCPScale scale;
    QCPRange range;
    double knownValue;
    double knownFraction;
};

//! matplotlib's symlog with the QCPScale defaults (threshold 2, base 10, linear scale 1), as the
//! formula in scale.h states it. Independent of QCPScale::toScale, so the expected fraction is not
//! computed by the code under test.
double symlogScaled(double value)
{
    const double linearSlope = 1.0 / (1.0 - 1.0 / 10.0);
    if (qAbs(value) <= 2.0)
        return value * linearSlope;
    const double magnitude = 2.0 * (linearSlope + std::log10(qAbs(value) / 2.0));
    return value < 0.0 ? -magnitude : magnitude;
}

ScaleCase scaleCase(const QString& name)
{
    if (name == QLatin1String("log"))
        return {QCPScale::log(), QCPRange(1, 100), qSqrt(10.0), 0.25};
    if (name == QLatin1String("symlog"))
    {
        // Not the centre: a symmetric value maps to the same pixel reversed or not.
        const QCPRange range(-100, 100);
        const double fraction = (symlogScaled(10.0) - symlogScaled(range.lower))
            / (symlogScaled(range.upper) - symlogScaled(range.lower));
        return {QCPScale::symlog(), range, 10.0, fraction};
    }
    return {QCPScale::linear(), QCPRange(-10, 30), 0.0, 0.25};
}

bool nearly(double a, double b)
{
    return qAbs(a - b) <= 1e-9 * qMax(1.0, qAbs(b));
}
} // namespace

void TestAxisBase::init()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
}

void TestAxisBase::cleanup()
{
    qcp::setMisuseHandler(nullptr);
    QCOMPARE(test_misuse::calls.size(), std::size_t(0));
}

void TestAxisBase::everyAxisSharesTheRangeModel_data()
{
    QTest::addColumn<QString>("kind");
    QTest::addColumn<bool>("logarithmic");
    QTest::newRow("cartesian") << QStringLiteral("cartesian") << true;
    // The ring places an angle by its fraction of the range whatever the scale, so it refuses one.
    QTest::newRow("angular") << QStringLiteral("angular") << false;
    QTest::newRow("radial") << QStringLiteral("radial") << true;
}

void TestAxisBase::everyAxisSharesTheRangeModel()
{
    QFETCH(QString, kind);
    QFETCH(bool, logarithmic);

    QCustomPlot plot;
    QCPAxisBase* axis = nullptr;
    QCPPolarArea* area = nullptr;
    QCPPolarAxisRadial* radial = nullptr;
    if (kind == QLatin1String("cartesian"))
        axis = plot.xAxis;
    else
    {
        area = polarArea(plot);
        radial = area->radialAxis();
        axis = kind == QLatin1String("angular") ? static_cast<QCPAxisBase*>(area->angularAxis())
                                                : static_cast<QCPAxisBase*>(radial);
    }

    const QCPRange initial = axis->range();
    int changes = 0;
    QCPRange lastNew, lastOld;
    connect(axis, &QCPAxisBase::rangeChanged, &plot,
            [&changes, &lastNew, &lastOld](const QCPRange& newRange, const QCPRange& oldRange)
            {
                ++changes;
                lastNew = newRange;
                lastOld = oldRange;
            });

    axis->setRange(0, 10);
    QCOMPARE(axis->range(), QCPRange(0, 10));
    QCOMPARE(changes, 1);
    QCOMPARE(lastNew, QCPRange(0, 10));
    QCOMPARE(lastOld, initial);

    axis->moveRange(2);
    QCOMPARE(axis->range(), QCPRange(2, 12));
    QCOMPARE(changes, 2);

    axis->scaleRange(2);
    QCOMPARE(axis->range(), QCPRange(-3, 17));
    QCOMPARE(changes, 3);

    // The area moves an axis only while that axis allows it.
    QCPRange beforeDrag = axis->range();
    QPoint from, to;
    if (kind == QLatin1String("cartesian"))
    {
        from = QPoint(qRound(plot.xAxis->coordToPixel(5)), 150);
        to = from + QPoint(60, 0);
    }
    else
    {
        area->angularAxis()->setRange(0, 360);
        radial->setRange(0, 1);
        settle(plot);
        if (kind == QLatin1String("angular"))
        {
            from = radial->coordToPixel(20, 0.5).toPoint();
            to = radial->coordToPixel(120, 0.5).toPoint();
        }
        else
        {
            from = radial->coordToPixel(0, 0.3).toPoint();
            to = radial->coordToPixel(0, 0.6).toPoint();
        }
    }
    plot.setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
    settle(plot);
    beforeDrag = axis->range();
    axis->setRangeDraggable(false);
    dragFromTo(&plot, from, to);
    QCOMPARE(axis->range(), beforeDrag);
    axis->setRangeDraggable(true);
    dragFromTo(&plot, from, to);
    QVERIFY2(axis->range() != beforeDrag, qPrintable(kind));
    axis->setRange(1, 2);

    axis->setRangeReversed(true);
    QVERIFY(axis->rangeReversed());

    const int before = changes;
    axis->setRange(4, 5);
    QCOMPARE(changes, before + 1);

    // Queued emissions report the latest range once, and a superseded one is dropped.
    const int queuedBefore = changes;
    {
        const QCPEmissionScope scope;
        axis->setRange(3, 4);
        axis->setRange(5, 6);
    }
    QCOMPARE(axis->range(), QCPRange(5, 6));
    QCOMPARE(changes, queuedBefore + 1);
    QCOMPARE(lastNew, QCPRange(5, 6));
    QCOMPARE(lastOld, QCPRange(3, 4));

    if (logarithmic)
    {
        // A log scale sanitises a range that reaches through zero.
        axis->setScale(QCPScale::log());
        QCOMPARE(axis->scale(), QCPScale::log());
        axis->setRange(-1, 10);
        QVERIFY2(axis->range().lower > 0.0 && axis->range().upper > 0.0,
                 qPrintable(QStringLiteral("%1..%2")
                                .arg(axis->range().lower)
                                .arg(axis->range().upper)));
        QVERIFY(QCPRange::validRange(axis->range()));
    }
}

void TestAxisBase::linkingAPolarAxisIsRefused()
{
    QCustomPlot plot;
    auto* area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 1, std::unique_ptr<QCPPolarArea>(area)));

    std::size_t before = test_misuse::calls.size();
    area->angularAxis()->linkTo(plot.xAxis);
    QCOMPARE(test_misuse::calls.size(), before + 1);
    QVERIFY(!area->angularAxis()->link());
    QVERIFY(!plot.xAxis->link());

    // And a cartesian axis cannot be linked to a polar one.
    before = test_misuse::calls.size();
    plot.xAxis->linkTo(area->radialAxis());
    QCOMPARE(test_misuse::calls.size(), before + 1);
    QVERIFY(!plot.xAxis->link());
    QVERIFY(!area->radialAxis()->link());
    test_misuse::calls.clear(); // the two refusals above are the point of this test
}

void TestAxisBase::cartesianAxisApiStillCompiles()
{
    QCustomPlot plot;
    QCPAxis* axis = plot.xAxis;

    QCOMPARE(axis->scale(), QCPScale::linear());
    axis->setScale(QCPScale::log());
    QCOMPARE(axis->scale(), QCPScale::log());

    const QCPAxis::SelectableParts parts = QCPAxis::spAxis | QCPAxis::spTickLabels;
    QVERIFY(parts.testFlag(QCPAxis::spTickLabels));
    QVERIFY(parts.testFlag(QCPAxis::spAxisLabel) == false);

    int fired = 0;
    connect(axis, &QCPAxis::scaleChanged, &plot, [&fired](QCPScale) { ++fired; });
    axis->setScale(QCPScale::linear());
    QCOMPARE(fired, 1);

    // getPartAt is 2.x public API: hover cursors and context menus call it from outside.
    QCOMPARE(axis->getPartAt(QPointF(-100, -100)), QCPAxis::spNone);
}

void TestAxisBase::axisPropertiesStillNotify()
{
    QCustomPlot plot;
    QCPAxis* axis = plot.xAxis;
    const QMetaObject* meta = axis->metaObject();

    const QMetaProperty scale = meta->property(meta->indexOfProperty("scale"));
    QVERIFY(scale.isValid());
    QVERIFY(scale.hasNotifySignal());
    QVERIFY(scale.notifySignal() == QMetaMethod::fromSignal(&QCPAxis::scaleChanged));

    const QMetaProperty selectedParts = meta->property(meta->indexOfProperty("selectedParts"));
    QVERIFY(selectedParts.isValid());
    QVERIFY(selectedParts.hasNotifySignal());
    QVERIFY(selectedParts.notifySignal() == QMetaMethod::fromSignal(&QCPAxis::selectionChanged));

    int scaleTypes = 0, selections = 0;
    connect(axis, &QCPAxis::scaleChanged, &plot, [&scaleTypes] { ++scaleTypes; });
    connect(axis, &QCPAxis::selectionChanged, &plot, [&selections] { ++selections; });
    axis->setScale(QCPScale::log());
    QCOMPARE(scaleTypes, 1);
    axis->setSelectedParts(QCPAxis::spAxis);
    QVERIFY(axis->selectedParts().testFlag(QCPAxis::spAxis));
    QCOMPARE(selections, 1);
}

// A selected label is the axis font in bold: a pixel-sized font must stay its size (it fell back to
// the application's default point size), and its other settings must stay too.
void TestAxisBase::selectedFontsAreTheAxisFontInBold()
{
    QCustomPlot plot;
    QFont font(QStringLiteral("DejaVu Sans"));
    font.setPixelSize(10);
    font.setHintingPreference(QFont::PreferNoHinting);
    plot.setFont(font);
    auto* rect = new QCPAxisRect(&plot);
    auto* area = new QCPPolarArea(&plot);
    const QList<std::pair<const char*, QFont>> selected {
        { "axis label", rect->axis(QCPAxis::atBottom)->selectedLabelFont() },
        { "axis tick label", rect->axis(QCPAxis::atBottom)->selectedTickLabelFont() },
        { "radial label", area->radialAxis()->selectedLabelFont() },
        { "radial tick label", area->radialAxis()->selectedTickLabelFont() },
        { "angular label", area->angularAxis()->selectedLabelFont() },
        { "angular tick label", area->angularAxis()->selectedTickLabelFont() },
    };
    QFont bold = font;
    bold.setBold(true);
    for (const auto& [what, f] : selected)
        QVERIFY2(f == bold, qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(what), f.toString())));
    delete area;
    delete rect;
}

void TestAxisBase::coordToPixelRoundTrips_data()
{
    QTest::addColumn<QString>("scale");
    QTest::addColumn<bool>("reversed");
    QTest::addColumn<bool>("horizontal");
    for (const char* scale : {"linear", "log", "symlog"})
        for (bool reversed : {false, true})
            for (bool horizontal : {true, false})
                QTest::addRow("%s-%s-%s", scale, reversed ? "reversed" : "forward",
                              horizontal ? "bottom" : "left")
                    << QString::fromLatin1(scale) << reversed << horizontal;
}

void TestAxisBase::coordToPixelRoundTrips()
{
    QFETCH(QString, scale);
    QFETCH(bool, reversed);
    QFETCH(bool, horizontal);

    const ScaleCase expected = scaleCase(scale);
    QCustomPlot plot;
    settle(plot);
    QCPAxis* axis = horizontal ? plot.xAxis : plot.yAxis;
    axis->setScale(expected.scale);
    axis->setRange(expected.range);
    axis->setRangeReversed(reversed);
    settle(plot);

    const QRect area = axis->axisRect()->rect();
    const double span = expected.range.size();
    const QList<double> coords = {expected.range.lower, expected.range.upper,
                                  expected.range.lower + 0.3 * span,
                                  expected.range.upper + 0.5 * span};
    for (double coord : coords)
    {
        const double pixel = axis->coordToPixel(coord);
        QVERIFY2(nearly(axis->pixelToCoord(pixel), coord),
                 qPrintable(QStringLiteral("round trip of %1 gave %2")
                                .arg(coord)
                                .arg(axis->pixelToCoord(pixel))));
    }

    const double fraction = reversed ? 1.0 - expected.knownFraction : expected.knownFraction;
    const double knownPixel = horizontal ? area.left() + fraction * area.width()
                                         : area.bottom() - fraction * area.height();
    QVERIFY2(nearly(axis->coordToPixel(expected.knownValue), knownPixel),
             qPrintable(QStringLiteral("known value %1 maps to %2, expected %3")
                            .arg(expected.knownValue)
                            .arg(axis->coordToPixel(expected.knownValue))
                            .arg(knownPixel)));
}

void TestAxisBase::swappedBoundsAreToldAbout()
{
    QCustomPlot plot;
    QTest::ignoreMessage(QtWarningMsg, "setRange(10, 0): the bounds are swapped. For a reversed axis, "
                                       "call setRangeReversed(true)");
    plot.xAxis->setRange(10, 0);
    QCOMPARE(plot.xAxis->range(), QCPRange(0, 10));
    QVERIFY(!plot.xAxis->rangeReversed());
}

void TestAxisBase::aFactorWithoutALogRangeIsRefused_data()
{
    QTest::addColumn<double>("factor");
    QTest::newRow("zero") << 0.0;
    QTest::newRow("negative") << -2.0;
    QTest::newRow("infinite") << qInf();
    QTest::newRow("not a number") << qQNaN();
}

void TestAxisBase::aFactorWithoutALogRangeIsRefused()
{
    QFETCH(double, factor);
    QCustomPlot plot;
    plot.xAxis->setScale(QCPScale::log());
    plot.xAxis->setRange(1, 100);
    plot.xAxis->moveRange(factor);
    QCOMPARE(plot.xAxis->range(), QCPRange(1, 100));
    const std::size_t reports = test_misuse::calls.size();
    test_misuse::calls.clear();
    QCOMPARE(reports, std::size_t(1));
    plot.xAxis->moveRange(10);
    QCOMPARE(plot.xAxis->range(), QCPRange(10, 1000));
}
