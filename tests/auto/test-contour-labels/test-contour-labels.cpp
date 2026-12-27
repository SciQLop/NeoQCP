#include "test-contour-labels.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "painting/draw-commands.h"
#include "qcustomplot.h"

#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using qcp::detail::Internals;

namespace
{
void settle(QCustomPlot& plot, QCPColorMap& map)
{
    for (int i = 0; i < 300; ++i)
    {
        plot.replot();
        QCoreApplication::processEvents();
        if (map.pipeline().result() && !map.pipeline().isBusy())
            break;
        QTest::qWait(1);
    }
    plot.replot();
    QCoreApplication::processEvents();
}

double distanceToSegment(const QPointF& point, const QPointF& a, const QPointF& b)
{
    const double dx = b.x() - a.x(), dy = b.y() - a.y();
    const double length2 = dx * dx + dy * dy;
    double t = 0.0;
    if (length2 > 0.0)
        t = qBound(0.0, ((point.x() - a.x()) * dx + (point.y() - a.y()) * dy) / length2, 1.0);
    return std::hypot(a.x() + t * dx - point.x(), a.y() + t * dy - point.y());
}

template <typename Plottable>
void checkContourRefusal(Plottable& plottable, const QString& setter, const QString& expected)
{
    const test_misuse::Scoped misuse;
    QSignalSpy stylesSpy(&plottable, &Plottable::contourStylesChanged);
    QSignalSpy labelFormatSpy(&plottable, &Plottable::contourLabelFormatChanged);
    QSignalSpy levelsSpy(&plottable, &Plottable::contourLevelsChanged);
    QSignalSpy penSpy(&plottable, &Plottable::contourPenChanged);
    QSignalSpy labelEnabledSpy(&plottable, &Plottable::contourLabelEnabledChanged);
    const QVector<QCPContourStyle> stylesBefore = plottable.contourStyles();
    const QCPContourLabelFormat formatBefore = plottable.contourLabelFormat();
    if (setter == "styles")
        plottable.setContourStyles({ { .level = std::numeric_limits<double>::quiet_NaN() } });
    else if (setter == "precision")
        plottable.setContourLabelFormat({ .format = 'f', .precision = 100 });
    else
        plottable.setContourLabelFormat({ .format = 'x', .precision = 1 });
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(test_misuse::calls[0].where.find(expected.toStdString()) != std::string::npos,
             test_misuse::calls[0].where.c_str());
    QCOMPARE(plottable.contourStyles(), stylesBefore);
    QCOMPARE(plottable.contourLabelFormat(), formatBefore);
    QCOMPARE(stylesSpy.count(), 0);
    QCOMPARE(labelFormatSpy.count(), 0);
    QCOMPARE(levelsSpy.count(), 0);
    QCOMPARE(penSpy.count(), 0);
    QCOMPARE(labelEnabledSpy.count(), 0);
}
} // namespace

void TestContourLabels::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 4);
}

void TestContourLabels::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

QCPColorMap* TestContourLabels::mapWithData(const QVector<double>& x, const QVector<double>& y,
                                            const QVector<double>& z)
{
    auto* map = mPlot->add<QCPColorMap>().get();
    map->setData(x, y, z);
    settle(*mPlot, *map);
    return map;
}

void TestContourLabels::labelsAreTextCommandsAndLineIsCut()
{
    const QVector<double> x { 0, 1, 2, 3, 4 };
    const QVector<double> y { 0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0 };
    QVector<double> z(x.size() * y.size());
    for (int ki = 0; ki < x.size(); ++ki)
        for (int vi = 0; vi < y.size(); ++vi)
            z[ki * y.size() + vi] = y[vi];
    QCPColorMap* map = mapWithData(x, y, z);
    map->setContourLevels({ 2.5 });
    map->setContourPen(QPen(Qt::red, 1));
    map->setContourLabelEnabled(true);
    settle(*mPlot, *map);
    QCOMPARE(map->lastContourLabels().size(), 1);
    const QPointF labelPosition = map->lastContourLabels().first().position;

    int textCommands = 0;
    int imageCommands = 0;
    int lineCommands = 0;
    double minDistance = std::numeric_limits<double>::infinity();
    bool sawBefore = false, sawAfter = false;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
    {
        if (const auto* text = std::get_if<qcp::TextCmd>(&command))
        {
            ++textCommands;
            QCOMPARE(text->text, QStringLiteral("2.5"));
            QVERIFY(std::holds_alternative<QCP::Pixels>(text->at));
            QVERIFY(std::abs(text->style->rotation.degrees) <= 90.0);
        }
        else if (std::get_if<qcp::ImageCmd>(&command))
            ++imageCommands;
        else if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
        {
            ++lineCommands;
            QPointF previous;
            bool hasPrevious = false;
            for (const QPointF& point : *line->points)
            {
                if (std::isnan(point.x()) || std::isnan(point.y()))
                {
                    hasPrevious = false;
                    continue;
                }
                const QPointF pixel(mPlot->xAxis->coordToPixel(point.x()),
                                    mPlot->yAxis->coordToPixel(point.y()));
                if (pixel.x() < labelPosition.x())
                    sawBefore = true;
                if (pixel.x() > labelPosition.x())
                    sawAfter = true;
                if (hasPrevious)
                {
                    minDistance = std::min(minDistance,
                                           distanceToSegment(labelPosition, previous, pixel));
                }
                previous = pixel;
                hasPrevious = true;
            }
        }
    }
    QCOMPARE(textCommands, 1);
    QCOMPARE(imageCommands, 1);
    QCOMPARE(lineCommands, 1);
    QVERIFY(sawBefore && sawAfter);
    QVERIFY2(minDistance > 4.0,
             qPrintable(QStringLiteral("the line was not cut under the label: %1 px")
                            .arg(minDistance)));
}

void TestContourLabels::stylesGiveEachLevelItsPenAndText()
{
    const QVector<double> x { 0, 0.4, 0.8, 1.2, 1.6, 2.0, 2.4, 2.8, 3.2, 3.6, 4.0 };
    const QVector<double> y { 0, 1, 2, 3, 4 };
    QVector<double> z(x.size() * y.size());
    for (int ki = 0; ki < x.size(); ++ki)
        for (int vi = 0; vi < y.size(); ++vi)
            z[ki * y.size() + vi] = x[ki];
    QCPColorMap* map = mapWithData(x, y, z);
    map->setContourLevels({ 1.0, 2.0, 3.0 });
    map->setContourPen(QPen(Qt::green, 1));
    map->setContourStyles({ { .level = 1.0, .pen = QPen(Qt::red, 3), .label = QStringLiteral("one") },
                            { .level = 2.0, .pen = QPen(Qt::blue, 2) } });
    map->setContourLabelFormat({ .format = 'f', .precision = 1 });
    map->setContourLabelEnabled(true);
    settle(*mPlot, *map);

    QMap<double, QPen> linePens;
    QStringList texts;
    QMap<QString, QColor> textColours;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
    {
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
        {
            const QVector<double> levels = map->lastContourLevels();
            const qsizetype index = linePens.size();
            if (index < levels.size())
                linePens.insert(levels[index], line->pen);
        }
        else if (const auto* text = std::get_if<qcp::TextCmd>(&command))
        {
            texts << text->text;
            textColours.insert(text->text, text->style->color);
        }
    }
    QCOMPARE(linePens.size(), 3);
    QCOMPARE(linePens.value(1.0).color(), QColor(Qt::red));
    QCOMPARE(linePens.value(1.0).width(), 3);
    QCOMPARE(linePens.value(2.0).color(), QColor(Qt::blue));
    QCOMPARE(linePens.value(2.0).width(), 2);
    QCOMPARE(linePens.value(3.0).color(), QColor(Qt::green));
    texts.sort();
    QCOMPARE(texts, (QStringList { QStringLiteral("2.0"), QStringLiteral("3.0"),
                                   QStringLiteral("one") }));
    QCOMPARE(textColours.value(QStringLiteral("one")), QColor(Qt::red));
    QCOMPARE(textColours.value(QStringLiteral("2.0")), QColor(Qt::blue));
    QCOMPARE(textColours.value(QStringLiteral("3.0")), QColor(Qt::green));
}

void TestContourLabels::twoPiecesOfOneLevelEachGetALabel()
{
    const int nx = 21, ny = 5;
    QVector<double> x(nx), y(ny), z(nx * ny);
    for (int i = 0; i < nx; ++i)
        x[i] = 4.0 * i / (nx - 1);
    for (int j = 0; j < ny; ++j)
        y[j] = 4.0 * j / (ny - 1);
    for (int i = 0; i < nx; ++i)
        for (int j = 0; j < ny; ++j)
            z[i * ny + j] = i == nx / 2 ? std::numeric_limits<double>::quiet_NaN() : y[j];
    QCPColorMap* map = mapWithData(x, y, z);
    map->setContourLevels({ 2.5 });
    map->setContourPen(QPen(Qt::red, 1));
    map->setContourLabelEnabled(true);
    settle(*mPlot, *map);
    QCOMPARE(map->lastContourLabels().size(), 2);
    int textCommands = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
        if (std::get_if<qcp::TextCmd>(&command))
            ++textCommands;
    QCOMPARE(textCommands, 2);
    const auto& labels = map->lastContourLabels();
    QCOMPARE(labels[0].level, 2.5);
    QCOMPARE(labels[1].level, 2.5);
    QVERIFY(QLineF(labels[0].position, labels[1].position).length()
            >= QCPColorMap::kContourLabelSpacing);
}

void TestContourLabels::labelFormatChangesTheText()
{
    const QVector<double> x { 0, 1, 2, 3, 4 };
    const QVector<double> y { 0, 1, 2, 3, 4 };
    QVector<double> z(x.size() * y.size());
    for (int ki = 0; ki < x.size(); ++ki)
        for (int vi = 0; vi < y.size(); ++vi)
            z[ki * y.size() + vi] = x[ki];
    QCPColorMap* map = mapWithData(x, y, z);
    map->setContourLevels({ 2.0 });
    map->setContourLabelEnabled(true);
    map->setContourLabelFormat({ .format = 'f', .precision = 1 });
    settle(*mPlot, *map);
    QString text;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
        if (const auto* cmd = std::get_if<qcp::TextCmd>(&command))
            text = cmd->text;
    QCOMPARE(text, QStringLiteral("2.0"));
}

void TestContourLabels::labelsAreNeverUpsideDown()
{
    const int n = 21;
    QVector<double> x(n), y(n), z(n * n);
    for (int i = 0; i < n; ++i)
    {
        x[i] = 4.0 * i / (n - 1);
        y[i] = 4.0 * i / (n - 1);
    }
    for (int ki = 0; ki < n; ++ki)
        for (int vi = 0; vi < n; ++vi)
            z[ki * n + vi] = (x[ki] + y[vi]) * 0.5;
    QCPColorMap* map = mapWithData(x, y, z);
    map->setContourLevels({ 2.0 });
    map->setContourLabelEnabled(true);
    settle(*mPlot, *map);
    QVERIFY(!map->lastContourLabels().isEmpty());
    bool sawText = false;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
        if (const auto* text = std::get_if<qcp::TextCmd>(&command))
        {
            sawText = true;
            QVERIFY(text->style->rotation.degrees > -90.0);
            QVERIFY(text->style->rotation.degrees <= 90.0);
        }
    QVERIFY(sawText);
}

void TestContourLabels::invalidStylesAndFormatAreRefused()
{
    const QVector<double> x { 0, 1, 2 };
    const QVector<double> y { 0, 1 };
    const QVector<double> z { 0, 1, 2, 3, 4, 5 };
    QCPColorMap* map = mapWithData(x, y, z);
    const test_misuse::Scoped misuse;
    map->setContourStyles({ { .level = std::numeric_limits<double>::quiet_NaN() } });
    QVERIFY(!test_misuse::calls.empty());
    QVERIFY(map->contourStyles().isEmpty());
    const QCPContourLabelFormat before = map->contourLabelFormat();
    map->setContourLabelFormat({ .format = 'x', .precision = 1 });
    map->setContourLabelFormat({ .format = 'f', .precision = -1 });
    QVERIFY(test_misuse::calls.size() >= 2);
    QVERIFY(map->contourLabelFormat() == before);
}

void TestContourLabels::refusedContourValuesNameTheSetter_data()
{
    QTest::addColumn<QString>("plottable");
    QTest::addColumn<QString>("setter");
    QTest::addColumn<QString>("expected");
    for (const QString& name : { QStringLiteral("QCPColorMap"),
                                 QStringLiteral("QCPHistogram2D") })
    {
        QTest::newRow(qPrintable(name + " styles"))
            << name << QStringLiteral("styles") << name + QStringLiteral("::setContourStyles");
        QTest::newRow(qPrintable(name + " precision"))
            << name << QStringLiteral("precision")
            << name + QStringLiteral("::setContourLabelFormat");
        QTest::newRow(qPrintable(name + " format"))
            << name << QStringLiteral("format")
            << name + QStringLiteral("::setContourLabelFormat");
    }
}

void TestContourLabels::refusedContourValuesNameTheSetter()
{
    QFETCH(QString, plottable);
    QFETCH(QString, setter);
    QFETCH(QString, expected);
    if (plottable == QStringLiteral("QCPColorMap"))
    {
        QCPColorMap* const map = mPlot->add<QCPColorMap>().get();
        checkContourRefusal(*map, setter, expected);
    }
    else
    {
        QCPHistogram2D* const histogram = mPlot->add<QCPHistogram2D>().get();
        checkContourRefusal(*histogram, setter, expected);
    }
}

void TestContourLabels::zoomedViewKeepsALabelOnTheVisiblePart()
{
    const QVector<double> x { 0, 1, 2, 3, 4 };
    const QVector<double> y { 0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0 };
    QVector<double> z(x.size() * y.size());
    for (int ki = 0; ki < x.size(); ++ki)
        for (int vi = 0; vi < y.size(); ++vi)
            z[ki * y.size() + vi] = y[vi];
    QCPColorMap* map = mapWithData(x, y, z);
    map->setContourLevels({ 2.5 });
    map->setContourLabelEnabled(true);
    mPlot->xAxis->setRange(0, 1.5);
    settle(*mPlot, *map);
    QCOMPARE(map->lastContourLabels().size(), 1);
    const QPointF position = map->lastContourLabels().first().position;
    const double left = mPlot->xAxis->coordToPixel(0);
    const double right = mPlot->xAxis->coordToPixel(1.5);
    QVERIFY(position.x() >= left && position.x() <= right);
}

void TestContourLabels::untouchedSegmentsKeepExactDataPoints()
{
    const double base = 1.7e9;
    const QVector<double> x { base, base + 1, base + 2, base + 3, base + 4 };
    const QVector<double> y { 0, 1, 2, 3, 4 };
    QVector<double> z(x.size() * y.size());
    for (int ki = 0; ki < x.size(); ++ki)
        for (int vi = 0; vi < y.size(); ++vi)
            z[ki * y.size() + vi] = x[ki];
    QCPColorMap* map = mapWithData(x, y, z);
    mPlot->xAxis->setRange(base, base + 4);
    map->setContourLevels({ base + 2 });
    const auto linePoints = [&]
    {
        settle(*mPlot, *map);
        QVector<QPointF> found;
        for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
            if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
                for (const QPointF& point : *line->points)
                    if (std::isfinite(point.x()))
                        found << point;
        return found;
    };
    const QVector<QPointF> uncut = linePoints();
    QVERIFY(!uncut.isEmpty());
    map->setContourLabelEnabled(true);
    const QVector<QPointF> cut = linePoints();
    QCOMPARE(map->lastContourLabels().size(), 1);
    // The two segments that are cut have new ends, and no pixel was turned back into data elsewhere.
    const auto isNew = [&](const QPointF& point)
    { return std::none_of(uncut.begin(), uncut.end(), [&](const QPointF& old)
                          { return old.x() == point.x() && old.y() == point.y(); }); };
    const auto renewed = std::count_if(cut.begin(), cut.end(), isNew);
    QVERIFY(renewed >= 2 && renewed <= 4);
}

void TestContourLabels::colorMapOptionsCarryContours()
{
    const QVector<double> x { 0, 1, 2, 3, 4 };
    const QVector<double> y { 0, 1, 2, 3, 4 };
    QVector<double> z(x.size() * y.size());
    for (int ki = 0; ki < x.size(); ++ki)
        for (int vi = 0; vi < y.size(); ++vi)
            z[ki * y.size() + vi] = x[ki];
    const auto map = mPlot->axisRect()->colorMap(
        x, y, z, { .colorBar = false, .contours = { .levels = { 1.0, 2.0, 3.0 } } });
    QVERIFY(map);
    QCOMPARE(map->contourLevels(), (QVector<double> { 1.0, 2.0, 3.0 }));
    QVERIFY(map->imageVisible());
    settle(*mPlot, *map.get());
    int lines = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
        if (std::get_if<qcp::PolylineDataCmd>(&command))
            ++lines;
    QCOMPARE(lines, 3);

    const auto automatic = mPlot->axisRect()->colorMap(
        x, y, z, { .colorBar = false, .contours = { .levels = 4 } });
    QVERIFY(automatic);
    settle(*mPlot, *automatic.get());
    QCOMPARE(automatic->lastContourLevels().size(), 4);
}

void TestContourLabels::theColumnsFormCarriesContoursToo()
{
    const std::vector<double> x { 0, 1, 2 };
    const std::vector<double> y { 0, 1 };
    const std::vector<std::vector<double>> columns { { 0, 0 }, { 1, 1 }, { 2, 2 } };
    const auto map = mPlot->axisRect()->colorMap(
        x, y, columns, { .colorBar = false, .contours = { .levels = { 0.5, 1.5 }, .labels = true } });
    QVERIFY(map);
    QCOMPARE(map->contourLevels(), (QVector<double> { 0.5, 1.5 }));
    QVERIFY(map->contourLabelEnabled());
}

void TestContourLabels::rectContourDrawsLinesWithoutColours()
{
    const QVector<double> x { 0, 1, 2, 3, 4 };
    const QVector<double> y { 0, 1, 2, 3, 4 };
    QVector<double> z(x.size() * y.size());
    for (int ki = 0; ki < x.size(); ++ki)
        for (int vi = 0; vi < y.size(); ++vi)
            z[ki * y.size() + vi] = x[ki];
    const auto map = mPlot->axisRect()->contour(x, y, z, { .levels = { 1.0, 2.0, 3.0 } });
    QVERIFY(map);
    QVERIFY(!map->imageVisible());
    QVERIFY(!map->colorScale());
    QCOMPARE(map->contourLevels(), (QVector<double> { 1.0, 2.0, 3.0 }));
    map->setContourPen(QPen(Qt::red, 2));
    map->setContourStyles({ { .level = 2.0, .pen = QPen(Qt::blue, 3), .label = "two" } });
    map->setContourLabelEnabled(true);
    settle(*mPlot, *map.get());
    int images = 0, lines = 0, texts = 0, styled = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
    {
        if (std::get_if<qcp::ImageCmd>(&command))
            ++images;
        else if (std::get_if<qcp::PolylineDataCmd>(&command))
            ++lines;
        else if (const auto* text = std::get_if<qcp::TextCmd>(&command))
        {
            ++texts;
            styled += text->text == QStringLiteral("two");
        }
    }
    QCOMPARE(images, 0);
    QCOMPARE(lines, 3);
    QCOMPARE(texts, 3);
    QCOMPARE(styled, 1);

    const test_misuse::Scoped misuse;
    const auto bad = mPlot->axisRect()->contour(x, y, z, { .levels = std::vector<double> {} });
    QVERIFY(!bad);
    QVERIFY(!test_misuse::calls.empty());
}

void TestContourLabels::rectContourTakesItsOptions_data()
{
    QTest::addColumn<bool>("inColumns");
    QTest::newRow("a flat z") << false;
    QTest::newRow("a z in columns") << true;
}

void TestContourLabels::rectContourTakesItsOptions()
{
    QFETCH(bool, inColumns);
    const std::vector<double> x { 0, 1, 2 };
    const std::vector<double> y { 0, 1 };
    const std::vector<double> flat { 0, 0, 1, 1, 2, 2 };
    const std::vector<std::vector<double>> columns { { 0, 0 }, { 1, 1 }, { 2, 2 } };
    QCPAxisRect* rect = mPlot->axisRect();
    const QCPContourPlotOptions options {
        .levels = { 0.5, 1.5 },
        .pen = QPen(Qt::red, 2),
        .styles = { { .level = 0.5, .pen = QPen(Qt::blue, 3), .label = "low" } },
        .labelFormat = { .format = 'f', .precision = 3 },
        .labels = true,
        .name = "lines",
        .keyAxis = rect->axis(QCPAxis::atTop),
        .valueAxis = rect->axis(QCPAxis::atRight),
    };
    const auto map
        = inColumns ? rect->contour(x, y, columns, options) : rect->contour(x, y, flat, options);
    QVERIFY(map);
    QCOMPARE(map->contourLevels(), (QVector<double> { 0.5, 1.5 }));
    QCOMPARE(map->contourPen(), QPen(Qt::red, 2));
    QCOMPARE(map->contourStyles().size(), 1);
    QCOMPARE(map->contourLabelFormat().precision, 3);
    QVERIFY(map->contourLabelEnabled());
    QCOMPARE(map->name(), QStringLiteral("lines"));
    QVERIFY(map->keyAxis() == rect->axis(QCPAxis::atTop));
    QVERIFY(map->valueAxis() == rect->axis(QCPAxis::atRight));

    const auto plain = inColumns ? rect->contour(x, y, columns) : rect->contour(x, y, flat);
    QVERIFY(plain);
    QCOMPARE(plain->autoContourLevelCount(), 5);
    QVERIFY(plain->keyAxis() == rect->axis(QCPAxis::atBottom));
}

void TestContourLabels::colorMapsTakeTheirAxes()
{
    QCPAxisRect* rect = mPlot->axisRect();
    const std::vector<double> x { 0, 1 }, y { 0, 1 };
    const QCPColorMapOptions options { .keyAxis = rect->axis(QCPAxis::atTop),
                                       .valueAxis = rect->axis(QCPAxis::atRight) };
    for (const auto& map : { rect->colorMap(x, y, std::vector<double> { 1, 2, 3, 4 }, options),
                             rect->colorMap(x, y, std::vector<std::vector<double>> { { 1, 2 }, { 3, 4 } },
                                            options) })
    {
        QVERIFY(map);
        QVERIFY(map->keyAxis() == rect->axis(QCPAxis::atTop));
        QVERIFY(map->valueAxis() == rect->axis(QCPAxis::atRight));
    }
}

void TestContourLabels::contoursOnNegativeLogRanges()
{
    // z rises by one with each decade of the key, so the level 1.5 lies at -10^1.5.
    const QVector<double> x { -1000, -100, -10, -1 };
    const QVector<double> y { -100, -10, -1 };
    QVector<double> z(x.size() * y.size());
    for (int ki = 0; ki < x.size(); ++ki)
        for (int vi = 0; vi < y.size(); ++vi)
            z[ki * y.size() + vi] = std::log10(-x[ki]);
    mPlot->xAxis->setScale(QCPScale::log());
    mPlot->yAxis->setScale(QCPScale::log());
    QCPColorMap* map = mapWithData(x, y, z);
    mPlot->xAxis->setRange(QCPRange(-1000, -1));
    mPlot->yAxis->setRange(QCPRange(-100, -1));
    map->setContourLevels({ 1.5 });
    settle(*mPlot, *map);
    int points = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& point : *line->points)
                if (std::isfinite(point.x()))
                {
                    QVERIFY(std::abs(mPlot->xAxis->coordToPixel(point.x())
                                     - mPlot->xAxis->coordToPixel(-std::pow(10.0, 1.5)))
                            < 4.0);
                    ++points;
                }
    QVERIFY(points > 0);
}

void TestContourLabels::shortSegmentsUnderALabelAreNotDrawn()
{
    QVector<double> x, y, z;
    for (int i = 0; i <= 200; ++i)
        x << i / 50.0;
    y = x;
    for (int ki = 0; ki < x.size(); ++ki)
        for (int vi = 0; vi < y.size(); ++vi)
            z << y[vi];
    QCPColorMap* map = mapWithData(x, y, z);
    map->setContourLevels({ 2.5 });
    map->setContourLabelEnabled(true);
    settle(*mPlot, *map);
    QCOMPARE(map->lastContourLabels().size(), 1);
    const QPointF label = map->lastContourLabels().first().position;
    int points = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            for (const QPointF& point : *line->points)
            {
                if (!std::isfinite(point.x()))
                    continue;
                ++points;
                QVERIFY(std::abs(mPlot->xAxis->coordToPixel(point.x()) - label.x()) > 6.0);
            }
    QVERIFY(points > 100);
}

void TestContourLabels::histogramLabelsAppearAfterAZoom()
{
    QVector<double> keys, values;
    for (int i = 0; i < 4000; ++i)
    {
        const double angle = 0.1 * i, radius = 40.0 * std::sqrt((i % 97) / 97.0);
        keys << 150.0 + radius * std::cos(angle);
        values << 150.0 + radius * std::sin(angle);
    }
    auto* histogram = mPlot->add<QCPHistogram2D>().get();
    histogram->setData(keys, values);
    histogram->setContourLevels({ 1.0 });
    histogram->setContourLabelEnabled(true);
    QTRY_VERIFY(!histogram->pipeline().isBusy());
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setRange(0, 1);
    mPlot->replot();
    QVERIFY(histogram->lastContourLabels().isEmpty());
    mPlot->xAxis->setRange(100, 200);
    mPlot->yAxis->setRange(100, 200);
    mPlot->replot();
    QVERIFY(!histogram->lastContourLabels().isEmpty());
}

// Round hills: the straight places of all rings are above each other, so only the first ring had room
// at its best place. The others have room elsewhere. A ring smaller than its label gets none.
void TestContourLabels::everyRingWithRoomGetsALabel()
{
    QVector<double> x, y, z;
    for (int i = 0; i <= 120; ++i)
        x << i / 30.0;
    y = x;
    for (double key : std::as_const(x))
        for (double value : std::as_const(y))
            z << 4.0 - std::hypot(key - 2, value - 2);
    mPlot->resize(400, 400);
    QCPColorMap* map = mapWithData(x, y, z);
    map->setContourLevels({ 2.4, 2.6, 2.8, 3.0, 3.2, 3.9 });
    map->setContourLabelEnabled(true);
    settle(*mPlot, *map);
    QVector<double> labelled;
    for (const auto& label : map->lastContourLabels())
        labelled << label.level;
    std::ranges::sort(labelled);
    QCOMPARE(labelled, (QVector<double> { 2.4, 2.6, 2.8, 3.0, 3.2 }));
}
