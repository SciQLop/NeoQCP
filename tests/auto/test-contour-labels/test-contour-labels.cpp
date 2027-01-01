#include "test-contour-labels.h"
#include "internals.h"

#include "../misuse-recorder.h"
#include "contour-reference.h"
#include "datasource/soa-datasource-2d.h"
#include "painting/contour-extractor.h"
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
        if (map.pipeline().result() && !map.busy())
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
using Points = std::shared_ptr<const std::vector<QPointF>>;

//! What the last recording draws, one entry per level.
std::vector<Points> recordedLines(const QCPDrawnCore& core)
{
    std::vector<Points> lines;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(core).commands)
        if (const auto* line = std::get_if<qcp::PolylineDataCmd>(&command))
            lines.push_back(line->points);
    return lines;
}

using Line = std::vector<QPointF>;

std::vector<Line> piecesOf(const std::vector<QPointF>& points)
{
    std::vector<Line> pieces(1);
    for (const QPointF& point : points)
        if (std::isnan(point.x()))
            pieces.emplace_back();
        else
            pieces.back().push_back(point);
    return pieces;
}

// Two tracers start a line at either end, and a ring anywhere: each line becomes its sorted points.
std::vector<std::vector<std::pair<double, double>>> comparable(const std::vector<Line>& lines)
{
    const auto rounded = [](double value) { return std::round(value * 1e9) / 1e9 + 0.0; };
    std::vector<std::vector<std::pair<double, double>>> result;
    for (const Line& line : lines)
    {
        auto& points = result.emplace_back();
        for (const QPointF& point : line)
            points.emplace_back(rounded(point.x()), rounded(point.y()));
        std::ranges::sort(points);
        points.erase(std::ranges::unique(points).begin(), points.end());
        if (points.size() < 2)
            result.pop_back();
    }
    std::ranges::sort(result);
    return result;
}

double hills(double x, double y)
{
    return std::sin(1.3 * x) * std::cos(0.9 * y) + 0.1 * x * y;
}

struct Surface
{
    QVector<double> x, y, z;
};

Surface surface(int columns, int rows, auto&& value)
{
    Surface made;
    for (int i = 0; i < columns; ++i)
        made.x << 4.0 * i / (columns - 1);
    for (int j = 0; j < rows; ++j)
        made.y << 4.0 * j / (rows - 1);
    for (const double x : std::as_const(made.x))
        for (const double y : std::as_const(made.y))
            made.z << value(x, y);
    return made;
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
            QVERIFY(std::holds_alternative<QCP::Data>(text->at)); // it moves with the data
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
            << name << QStringLiteral("styles") << QStringLiteral("QCPContoured::setContourStyles");
        QTest::newRow(qPrintable(name + " precision"))
            << name << QStringLiteral("precision")
            << QStringLiteral("QCPContoured::setContourLabelFormat");
        QTest::newRow(qPrintable(name + " format"))
            << name << QStringLiteral("format")
            << QStringLiteral("QCPContoured::setContourLabelFormat");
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
    histogram->setContourLevels({ 0.5 }); // around 1.0 the rings are smaller than a label
    histogram->setContourLabelEnabled(true);
    QTRY_VERIFY(!histogram->busy());
    mPlot->xAxis->setRange(0, 1);
    mPlot->yAxis->setRange(0, 1);
    mPlot->replot();
    QVERIFY(histogram->lastContourLabels().isEmpty());
    mPlot->xAxis->setRange(100, 200);
    mPlot->yAxis->setRange(100, 200);
    QTRY_VERIFY(!histogram->busy());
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

void TestContourLabels::linesAreThoseOfMatplotlib_data()
{
    QTest::addColumn<int>("index");
    for (int i = 0; i < int(kContourReferences.size()); ++i)
        QTest::newRow(kContourReferences[size_t(i)].name) << i;
}

// Made once with contourpy: see make-contour-reference.py.
void TestContourLabels::linesAreThoseOfMatplotlib()
{
    QFETCH(int, index);
    const ContourReference& reference = kContourReferences[size_t(index)];
    const QCPSoADataSource2D source(reference.x, reference.y, reference.z);
    const QVector<double> levels(reference.levels.begin(), reference.levels.end());
    const auto traced
        = QCPContourExtractor::extract(source, levels, QCPContourExtractor::wholeView(source));
    for (size_t k = 0; k < reference.levels.size(); ++k)
    {
        std::vector<Line> expected;
        for (const auto& numbers : reference.lines[k])
        {
            Line& line = expected.emplace_back();
            for (size_t i = 0; i < numbers.size(); i += 2)
                line.emplace_back(numbers[i], numbers[i + 1]);
        }
        const auto found = std::ranges::find(traced, reference.levels[k], &QCPContourExtractor::ContourLine::level);
        const auto lines = found != traced.end() ? piecesOf(*found->points) : std::vector<Line>();
        QCOMPARE(comparable(lines).size(), comparable(expected).size());
        QVERIFY2(comparable(lines) == comparable(expected),
                 qPrintable(QStringLiteral("level %1 differs").arg(reference.levels[k])));
    }
}

// The lines went around the pixel blocks of the resampled picture. They cross the cells where the
// value between two centres is the level.
void TestContourLabels::coarseCellsGiveStraightLinesNotStairs()
{
    const Surface grid = surface(20, 15, hills);
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 0.3 });
    settle(*mPlot, *map);
    const auto lines = recordedLines(map->mCore);
    QCOMPARE(lines.size(), size_t(1));
    const double dx = 4.0 / 19, dy = 4.0 / 14;
    int points = 0;
    for (const QPointF& point : *lines[0])
    {
        if (std::isnan(point.x()))
            continue;
        ++points;
        const double i = point.x() / dx, j = point.y() / dy;
        const int left = std::min(int(i + 1e-9), 18), low = std::min(int(j + 1e-9), 13);
        const double u = i - left, v = j - low;
        const auto z = [&](int a, int b) { return grid.z[(left + a) * 15 + low + b]; };
        const double value = (1 - u) * (1 - v) * z(0, 0) + u * (1 - v) * z(1, 0) + (1 - u) * v * z(0, 1)
            + u * v * z(1, 1);
        QVERIFY2(std::abs(value - 0.3) < 1e-9,
                 qPrintable(QStringLiteral("%1 at (%2, %3)").arg(value).arg(point.x()).arg(point.y())));
    }
    QVERIFY(points > 20);
}

void TestContourLabels::aClosedLineEndsOnItsFirstPoint()
{
    const Surface grid = surface(41, 41, [](double x, double y) { return std::hypot(x - 2, y - 2); });
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 1.0 });
    settle(*mPlot, *map);
    const auto lines = recordedLines(map->mCore);
    QCOMPARE(lines.size(), size_t(1));
    const auto pieces = piecesOf(*lines[0]);
    QCOMPARE(pieces.size(), size_t(1));
    QCOMPARE(pieces[0].front(), pieces[0].back());
}

void TestContourLabels::aPanTracesNothingAgain()
{
    const Surface grid = surface(60, 40, hills);
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 0.3 });
    settle(*mPlot, *map);
    const auto before = recordedLines(map->mCore);
    QCOMPARE(before.size(), size_t(1));
    mPlot->xAxis->setRange(0.5, 4.5);
    settle(*mPlot, *map);
    QCOMPARE(recordedLines(map->mCore), before);
    mPlot->xAxis->setRange(1, 2);
    mPlot->yAxis->setRange(1, 2);
    settle(*mPlot, *map);
    QCOMPARE(recordedLines(map->mCore), before);
}

// A pan moved no line, yet it placed every label again, each at a slightly other angle: every letter
// was made again in every frame.
void TestContourLabels::aPanKeepsTheLabelsInTheirPlaces()
{
    const Surface grid = surface(60, 40, hills);
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 0.3, 0.7 });
    map->setContourLabelEnabled(true);
    mPlot->xAxis->setRange(1, 3);
    mPlot->yAxis->setRange(1, 3);
    settle(*mPlot, *map);
    settle(*mPlot, *map); // the first pan after a zoom makes the wide window
    mPlot->xAxis->setRange(1.01, 3.01);
    settle(*mPlot, *map);
    const auto before = recordedLines(map->mCore);
    const QPointF first = map->lastContourLabels().first().position;
    mPlot->xAxis->setRange(1.21, 3.21);
    settle(*mPlot, *map);
    QCOMPARE(recordedLines(map->mCore), before);
    const double moved = mPlot->xAxis->coordToPixel(1.0) - mPlot->xAxis->coordToPixel(1.2);
    const auto& labels = map->lastContourLabels();
    QVERIFY(std::ranges::any_of(labels, [&](const auto& label)
            { return QLineF(label.position, first + QPointF(moved, 0)).length() < 0.5; }));
    mPlot->xAxis->setRange(-3, -1); // out of the window: nothing there
    settle(*mPlot, *map);
    QVERIFY(map->lastContourLabels().isEmpty());
}

void TestContourLabels::aReversedAxisTurnsTheLabels()
{
    const Surface grid = surface(30, 30, [](double x, double y) { return x + 0.5 * y; });
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 3.0 });
    map->setContourLabelEnabled(true);
    settle(*mPlot, *map);
    const auto angle = [&]
    {
        for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
            if (const auto* text = std::get_if<qcp::TextCmd>(&command))
                return text->style->rotation.degrees;
        return 0.0;
    };
    const double before = angle();
    QVERIFY(std::abs(before) > 10);
    mPlot->xAxis->setRangeReversed(true);
    settle(*mPlot, *map);
    QVERIFY(std::abs(angle() + before) < 1);
}

namespace
{
//! Counts the values read on the thread that made it, which a replot must not ask for.
class WatchedSource final : public QCPDataSource2D
{
public:
    explicit WatchedSource(const Surface& grid) : mGrid(grid) { }
    [[nodiscard]] qsizetype xSize() const override { return mGrid.x.size(); }
    [[nodiscard]] qsizetype ySize() const override { return mGrid.y.size(); }
    [[nodiscard]] bool yIs2D() const override { return false; }
    [[nodiscard]] double xAt(qsizetype i) const override { return mGrid.x[i]; }
    [[nodiscard]] double yAt(qsizetype, qsizetype j) const override { return mGrid.y[j]; }
    [[nodiscard]] double zAt(qsizetype i, qsizetype j) const override
    {
        if (QThread::currentThread() == mHome)
            ++readsAtHome;
        else
            ++readsElsewhere;
        return mGrid.z[i * ySize() + j];
    }
    [[nodiscard]] QCPRange xRange(bool& found, QCP::SignDomain) const override { found = true; return { 0, 4 }; }
    [[nodiscard]] QCPRange yRange(bool& found, QCP::SignDomain) const override { found = true; return { 0, 4 }; }
    [[nodiscard]] QCPRange zRange(bool& found, qsizetype, qsizetype) const override { found = true; return { -1, 3 }; }
    [[nodiscard]] qsizetype findXBegin(double) const override { return 0; }
    [[nodiscard]] qsizetype findXEnd(double) const override { return xSize(); }

    mutable std::atomic<int> readsAtHome = 0;
    mutable std::atomic<int> readsElsewhere = 0;

private:
    Surface mGrid;
    QThread* mHome = QThread::currentThread();
};
}

void TestContourLabels::tracingRunsOffTheGuiThread()
{
    const auto source = std::make_shared<WatchedSource>(surface(50, 50, hills));
    auto* map = mPlot->add<QCPColorMap>().get();
    map->setDataSource(source);
    settle(*mPlot, *map);
    source->readsAtHome = 0;
    source->readsElsewhere = 0;
    map->setContourLevels({ 0.3, 0.7 });
    map->setContourLabelEnabled(true);
    settle(*mPlot, *map);
    QCOMPARE(recordedLines(map->mCore).size(), size_t(2));
    QCOMPARE(source->readsAtHome.load(), 0);
    QVERIFY(source->readsElsewhere.load() >= 2500); // the source's own cells, not the picture's
}

void TestContourLabels::moreCellsThanPixelsAreJoinedUntilAZoom()
{
    const int n = 3000;
    const Surface grid = surface(n, 40, [](double x, double y) { return x + 0.01 * y; });
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 2.0 });
    settle(*mPlot, *map);
    const auto joined = recordedLines(map->mCore);
    QCOMPARE(joined.size(), size_t(1));
    for (const QPointF& point : *joined[0])
        QVERIFY(std::abs(point.x() + 0.01 * point.y() - 2.0) < 1e-6);

    mPlot->xAxis->setRange(1.95, 2.05);
    settle(*mPlot, *map);
    const auto zoomed = recordedLines(map->mCore);
    QCOMPARE(zoomed.size(), size_t(1));
    QVERIFY2(zoomed[0]->size() > joined[0]->size(), "a zoom shows each cell");
}

void TestContourLabels::aZoomBetweenTwoRowsKeepsTheLine()
{
    const Surface grid = surface(30, 5000, [](double, double y) { return y; });
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    const double step = 4.0 / 4999;
    map->setContourLevels({ 2000.5 * step });
    mPlot->yAxis->setRange(2000.4 * step, 2000.6 * step);
    settle(*mPlot, *map);
    const auto lines = recordedLines(map->mCore);
    QCOMPARE(lines.size(), size_t(1));
    QVERIFY(std::abs(lines[0]->front().y() - 2000.5 * step) < 1e-9);
}

void TestContourLabels::noLineCrossesAGap()
{
    Surface grid = surface(20, 5, [](double, double y) { return y; });
    for (int i = 10; i < 20; ++i)
        grid.x[i] += 3;
    mPlot->xAxis->setRange(0, 7);
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 1.5 });
    settle(*mPlot, *map);
    const auto lines = recordedLines(map->mCore);
    QCOMPARE(lines.size(), size_t(1));
    QCOMPARE(piecesOf(*lines[0]).size(), size_t(2));
    map->setGapThreshold(0);
    settle(*mPlot, *map);
    QCOMPARE(piecesOf(*recordedLines(map->mCore)[0]).size(), size_t(1));
}

void TestContourLabels::joinedColumnsStopAtAGap()
{
    Surface grid = surface(4001, 5, [](double, double y) { return y; });
    for (int i = 2001; i < 4001; ++i) // no multiple of the step
        grid.x[i] += 3;
    mPlot->xAxis->setRange(0, 7);
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 1.5 });
    settle(*mPlot, *map);
    const auto pieces = piecesOf(*recordedLines(map->mCore).at(0));
    QCOMPARE(pieces.size(), size_t(2));
    for (const Line& piece : pieces)
        for (const QPointF& point : piece)
            QVERIFY(point.x() <= 2.0 + 1e-9 || point.x() >= 5.0);
}

// They came from the visible part, so each pan moved every line to another level.
void TestContourLabels::automaticLevelsStayDuringAPan()
{
    const Surface grid = surface(50, 50, [](double x, double y) { return x * y; });
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setAutoContourLevels(4);
    settle(*mPlot, *map);
    const QVector<double> levels = map->lastContourLevels();
    QCOMPARE(levels.size(), 4);
    QCOMPARE(levels.first(), 16.0 / 5);
    mPlot->xAxis->setRange(-2, 2);
    settle(*mPlot, *map);
    QCOMPARE(map->lastContourLevels(), levels);
}

void TestContourLabels::newCellsGiveNewLines()
{
    const Surface grid = surface(20, 20, [](double x, double) { return x; });
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 1.0 });
    settle(*mPlot, *map);
    QVERIFY(std::abs(recordedLines(map->mCore).at(0)->front().x() - 1.0) < 1e-9);
    QVector<double> lower = grid.z;
    for (double& value : lower)
        value -= 2;
    map->setData(grid.x, grid.y, lower);
    settle(*mPlot, *map);
    QVERIFY(std::abs(recordedLines(map->mCore).at(0)->front().x() - 3.0) < 1e-9);
}

void TestContourLabels::anExportTracesWhatTheScreenHasNot()
{
    const Surface grid = surface(30, 30, [](double x, double) { return x; });
    auto* map = mPlot->add<QCPColorMap>().get();
    map->setData(grid.x, grid.y, grid.z);
    map->setImageVisible(false);
    map->setContourLevels({ 2.0 });
    map->setContourPen(QPen(Qt::red, 3));
    const QImage picture = mPlot->toPixmap().toImage();
    int red = 0;
    for (int y = 0; y < picture.height(); ++y)
        for (int x = 0; x < picture.width(); ++x)
            red += picture.pixelColor(x, y) == QColor(Qt::red);
    QVERIFY2(red > 100, qPrintable(QString::number(red)));
}

void TestContourLabels::contoursTurnedOffDrawNothing()
{
    const Surface grid = surface(20, 20, hills);
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 0.3 });
    settle(*mPlot, *map);
    QCOMPARE(recordedLines(map->mCore).size(), size_t(1));
    map->setContourLevels({});
    settle(*mPlot, *map);
    QVERIFY(recordedLines(map->mCore).empty());
    QVERIFY(map->lastContourLevels().isEmpty());
    QVERIFY(!map->busy());
}

void TestContourLabels::deletingTheMapWhileItTracesIsSafe()
{
    const Surface grid = surface(800, 800, hills);
    for (int i = 0; i < 5; ++i)
    {
        auto* map = mPlot->add<QCPColorMap>().get();
        map->setData(grid.x, grid.y, grid.z);
        map->setAutoContourLevels(10);
        mPlot->replot();
        connect(map, &QCPPlottable::busyChanged, mPlot, [this] { mPlot->removePlottable(0); });
        map->setContourLevels({ 0.3 });
        QTRY_COMPARE(mPlot->plottableCount(), 0);
    }
    QTest::qWait(50);
}

// Nothing was wanted any more, as before the first data, so the lines on screen were left there.
void TestContourLabels::clearedDataClearsTheLines()
{
    const Surface grid = surface(60, 40, hills);
    QCPColorMap* map = mapWithData(grid.x, grid.y, grid.z);
    map->setContourLevels({ 0.3 });
    settle(*mPlot, *map);
    QCOMPARE(recordedLines(map->mCore).size(), std::size_t(1));
    map->setDataSource(std::shared_ptr<QCPDataSource2D>());
    QTRY_VERIFY(!map->busy());
    mPlot->replot();
    QVERIFY(recordedLines(map->mCore).empty());
    // Also while the lines are still being traced.
    map->setData(grid.x, grid.y, grid.z);
    map->setDataSource(std::shared_ptr<QCPDataSource2D>());
    QTRY_VERIFY(!map->busy());
    mPlot->replot();
    QVERIFY(recordedLines(map->mCore).empty());
}

// The range of the bins is that of their outer edges. The first and the last bin were put on them, so
// the lines were stretched by half a bin at each end.
void TestContourLabels::histogramLinesGoThroughTheBinCentres()
{
    // Counts 1, 1, 3, 1, 1 along the keys, in bins one wide from 0 to 5, on two rows of bins.
    QVector<double> keys, values;
    for (const double value : { 0.0, 2.0 })
        for (const double key : { 0.0, 1.5, 2.2, 2.5, 2.8, 3.5, 5.0 })
        {
            keys << key;
            values << value;
        }
    auto* histogram = mPlot->add<QCPHistogram2D>().get();
    histogram->setBins(QCP::GridSize { 5, 2 });
    histogram->setData(keys, values);
    histogram->setContourLevels({ 2.0, 2.0 });
    mPlot->xAxis->setRange(0, 5);
    mPlot->yAxis->setRange(0, 2);
    QTRY_VERIFY(!histogram->busy());
    mPlot->replot();
    const auto lines = recordedLines(histogram->mCore);
    QCOMPARE(lines.size(), std::size_t(1)); // a level given twice is drawn once
    QSet<double> places;
    for (const QPointF& point : *lines[0])
        if (!std::isnan(point.x()))
        {
            places << std::round(point.x() * 1e6) / 1e6;
            QVERIFY(point.y() > 0.5 - 1e-9 && point.y() < 1.5 + 1e-9);
        }
    QCOMPARE(places, (QSet<double> { 2.0, 3.0 })); // halfway between the centres 1.5, 2.5 and 3.5
}

void TestContourLabels::areasAreThoseOfMatplotlib()
{
    for (const ContourReference& reference : kContourReferences)
    {
        const QCPSoADataSource2D source(reference.x, reference.y, reference.z);
        const QVector<double> levels(reference.levels.begin(), reference.levels.end());
        const auto traced
            = QCPContourExtractor::trace(source, levels, levels, QCPContourExtractor::wholeView(source));
        for (qsizetype k = 0; k + 1 < levels.size(); ++k)
        {
            std::array<double, 3> found {}; // the area, and the integrals of x and of y over it
            for (const auto& area : traced.areas)
            {
                if (area.lower != levels[k])
                    continue;
                QCOMPARE(area.upper, levels[k + 1]);
                for (size_t i = 0; i < area.corners->size(); i += 3)
                {
                    const QPointF a = (*area.corners)[i], b = (*area.corners)[i + 1], c = (*area.corners)[i + 2];
                    const double size = std::abs((b - a).x() * (c - a).y() - (b - a).y() * (c - a).x()) / 2;
                    found[0] += size;
                    found[1] += size * (a + b + c).x() / 3;
                    found[2] += size * (a + b + c).y() / 3;
                }
            }
            for (size_t m = 0; m < 3; ++m)
                QVERIFY2(std::abs(found[m] - reference.areas[size_t(k)][m]) < 1e-9,
                         qPrintable(QStringLiteral("%1, band %2, moment %3: %4 and not %5")
                                        .arg(reference.name).arg(k).arg(m).arg(found[m])
                                        .arg(reference.areas[size_t(k)][m])));
        }
    }
}

void TestContourLabels::roundLevelsAreThoseOfMatplotlib()
{
    for (const LevelsReference& reference : kLevelsReferences)
    {
        const QVector<double> levels
            = QCPContourExtractor::roundLevels(reference.lower, reference.upper, reference.count);
        QCOMPARE(levels.size(), qsizetype(reference.levels.size()));
        for (qsizetype i = 0; i < levels.size(); ++i)
            QVERIFY(std::abs(levels[i] - reference.levels[size_t(i)]) < 1e-12 * (std::abs(reference.levels[size_t(i)]) + 1e-6));
    }
}

// Each area has the colour of the middle of its levels, and the range goes from the lowest level to the highest.
void TestContourLabels::contourfFillsBetweenItsLevels()
{
    const std::vector<double> x { 0, 1, 2, 3, 4 }, y { 0, 1 }, z { 0, 0, 1, 1, 2, 2, 3, 3, 4, 4 };
    const auto map = mPlot->axisRect()->contourf(x, y, z, { .levels = { 1, 2, 3 }, .colorBar = false });
    mPlot->xAxis->setRange(0, 4);
    mPlot->yAxis->setRange(0, 1);
    settle(*mPlot, *map);
    QCOMPARE(map->dataRange(), QCPRange(1, 3));
    const auto colourAt = [&](double key)
    {
        const QPointF at(mPlot->xAxis->coordToPixel(key), mPlot->yAxis->coordToPixel(0.52));
        return mPlot->toPixmap().toImage().pixelColor(at.toPoint()).rgb();
    };
    QCPColorGradient gradient(QCPColorGradient::gpViridis);
    const auto expected = [&](double value) { return gradient.color(value, QCPRange(1, 3)); };
    QCOMPARE(colourAt(0.5), qRgb(255, 255, 255));
    QCOMPARE(colourAt(1.2), expected(1.5));
    QCOMPARE(colourAt(1.8), expected(1.5));
    QCOMPARE(colourAt(2.3), expected(2.5));
    QCOMPARE(colourAt(3.5), qRgb(255, 255, 255));
    map->setContourFill(QCP::ContourFill::Everywhere);
    settle(*mPlot, *map);
    QCOMPARE(colourAt(0.5), expected(1));
    QCOMPARE(colourAt(1.5), expected(1.5));
    QCOMPARE(colourAt(3.5), expected(3));
}

void TestContourLabels::flatValuesLieInAnArea()
{
    const std::vector<double> x { 0, 1, 2 }, y { 0, 1 }, z(6, 0.5);
    const auto map = mPlot->axisRect()->contourf(x, y, z, { .levels = { 0, 1 }, .colorBar = false });
    settle(*mPlot, *map);
    int triangles = 0;
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
        if (const auto* cmd = std::get_if<qcp::TrianglesCmd>(&command))
            triangles += int(cmd->colours->size());
    QCOMPARE(triangles, 4); // two rectangles
}

// The fill is traced when it is asked for, not at the next layout, and keeps the transparency of the gradient.
void TestContourLabels::aFillTracesAtOnceInItsOwnColours()
{
    const std::vector<double> x { 0, 1, 2 }, y { 0, 1 }, z { 0, 0, 1, 1, 2, 2 };
    const auto map = mPlot->axisRect()->contour(x, y, z, { .levels = { 0, 2 } });
    settle(*mPlot, *map);
    QCPColorGradient half;
    half.setColorStops({ { 0, QColor(200, 100, 50, 128) }, { 1, QColor(200, 100, 50, 128) } });
    map->setGradient(half);
    map->setContourFill(QCP::ContourFill::BetweenLevels);
    QVERIFY(map->busy());
    settle(*mPlot, *map);
    for (const qcp::QCPDrawCommand& command : Internals::recordedList(map->mCore).commands)
        if (const auto* cmd = std::get_if<qcp::TrianglesCmd>(&command))
        {
            const QColor colour = QColor::fromRgba(cmd->colours->front());
            QCOMPARE(colour.alpha(), 128);
            QVERIFY(std::abs(colour.red() - 200) <= 2 && std::abs(colour.blue() - 50) <= 2);
            return;
        }
    QFAIL("no area was drawn");
}
