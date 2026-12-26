#include "test-categories.h"

#include "qcustomplot.h"

#include <QImage>
#include <QPainter>
#include <cmath>
#include <vector>

namespace
{
class RecordingAxisPainter : public QCPAxisPainterPrivate
{
public:
    explicit RecordingAxisPainter(QCustomPlot* plot) : QCPAxisPainterPrivate(plot) { }

    struct Drawn
    {
        double position = 0;
        QString text;
    };
    std::vector<Drawn> drawn;

    struct Extent
    {
        double from = 0;
        double length = 0;
    };

    [[nodiscard]] Extent extentOf(const QString& text)
    {
        const TickLabelData data = getTickLabelData(tickLabelFont, text);
        const QPointF offset = getTickLabelDrawOffset(data);
        const bool horizontal = QCPAxis::orientation(type) == Qt::Horizontal;
        return { horizontal ? offset.x() + data.rotatedTotalBounds.left()
                            : offset.y() + data.rotatedTotalBounds.top(),
                 double(horizontal ? data.rotatedTotalBounds.width()
                                   : data.rotatedTotalBounds.height()) };
    }

protected:
    void placeTickLabel(QCPPainter*, double position, int, const QString& text, QSize*) override
    {
        drawn.push_back({ position, text });
    }
};

void configurePainter(RecordingAxisPainter& painter)
{
    painter.type = QCPAxis::atBottom;
    painter.axisRect = QRect(20, 20, 300, 100);
    painter.viewportRect = QRect(0, 0, 400, 300);
    painter.offset = 0;
    painter.tickLabelSide = QCPAxis::lsOutside;
    painter.tickLabelPadding = 3;
    painter.tickLabelFont = QFont();
    painter.tickLabelColor = Qt::black;
    painter.tickLabelRotation = 0.0;
    painter.tickLengthIn = 0;
    painter.tickLengthOut = 4;
    painter.subTickLengthIn = 0;
    painter.subTickLengthOut = 0;
    painter.tickPen = Qt::black;
    painter.subTickPen = Qt::black;
    painter.basePen = Qt::black;
    painter.labelRenderer = &QCPLabelRenderer::defaultRenderer();
    painter.labelPadding = 0;
    painter.substituteExponent = false;
    painter.numberMultiplyCross = false;
    painter.abbreviateDecimalPowers = false;
    painter.reversedEndings = false;
}

void paint(RecordingAxisPainter& painter, QCPPainter& qpainter)
{
    QImage image(400, 300, QImage::Format_ARGB32);
    image.fill(Qt::white);
    if (!qpainter.begin(&image))
        return;
    painter.draw(&qpainter);
    qpainter.end();
}
} // namespace

void TestCategories::init()
{
    mPlot = new QCustomPlot;
    mPlot->resize(400, 300);
}

void TestCategories::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestCategories::tickerLabelsEachCategory()
{
    const auto ticker = QSharedPointer<QCPAxisTickerCategory>::create(
        QStringList { QStringLiteral("apple"), QStringLiteral("pear") });
    QVector<double> ticks;
    QVector<double> subTicks;
    QVector<QString> labels;
    ticker->generate(QCPRange(-0.5, 1.5), QLocale(), QLatin1Char('g'), 6, ticks, &subTicks,
                     &labels);
    QCOMPARE(ticks, QVector<double>({ 0.0, 1.0 }));
    QCOMPARE(labels, QVector<QString>({ QStringLiteral("apple"), QStringLiteral("pear") }));
}

void TestCategories::setCategoriesInstallsTickerAndRange()
{
    mPlot->xAxis->setCategories({ QStringLiteral("apple"), QStringLiteral("pear") });
    QVERIFY(qSharedPointerDynamicCast<QCPAxisTickerCategory>(mPlot->xAxis->ticker()));
    QCOMPARE(mPlot->xAxis->range(), QCPRange(-0.5, 1.5));
    QCOMPARE(mPlot->xAxis->categories(),
             QStringList({ QStringLiteral("apple"), QStringLiteral("pear") }));
}

void TestCategories::categoryIndexFindsNames()
{
    mPlot->xAxis->setCategories({ QStringLiteral("apple"), QStringLiteral("pear"),
                                  QStringLiteral("fig") });
    QCOMPARE(mPlot->xAxis->categoryIndex(QStringLiteral("pear")), 1);
}

void TestCategories::unknownCategoryIsMinusOne()
{
    QCOMPARE(mPlot->xAxis->categoryIndex(QStringLiteral("pear")), -1);
    mPlot->xAxis->setCategories({ QStringLiteral("apple") });
    QCOMPARE(mPlot->xAxis->categoryIndex(QStringLiteral("pear")), -1);
}

void TestCategories::barTakesCategoryNames()
{
    const QCPHandle<QCPBars> bars = mPlot->axisRect()->bar(
        QStringList { QStringLiteral("apple"), QStringLiteral("pear") },
        std::vector<double> { 3.0, 5.0 });
    QVERIFY(bars);
    QCOMPARE(bars->dataCount(), 2);
    QCOMPARE(bars->at(0).key, 0.0);
    QCOMPARE(bars->at(1).key, 1.0);
    QCOMPARE(mPlot->xAxis->categories(),
             QStringList({ QStringLiteral("apple"), QStringLiteral("pear") }));
}

void TestCategories::lineTakesCategoryNames()
{
    const QCPHandle<QCPGraph> line = mPlot->axisRect()->line(
        QStringList { QStringLiteral("apple"), QStringLiteral("pear") },
        std::vector<double> { 1.0, 2.0 });
    QVERIFY(line);
    QCOMPARE(line->dataCount(), 2);
    QCOMPARE(line->dataMainKey(1), 1.0);
}

void TestCategories::scatterTakesCategoryNames()
{
    const QCPHandle<QCPGraph> points = mPlot->axisRect()->scatter(
        QStringList { QStringLiteral("apple"), QStringLiteral("pear") },
        std::vector<double> { 1.0, 2.0 });
    QVERIFY(points);
    QCOMPARE(points->dataCount(), 2);
    QCOMPARE(points->dataMainKey(0), 0.0);
}

void TestCategories::boxplotTakesCategoryNames()
{
    const QCPHandle<QCPStatisticalBox> box = mPlot->axisRect()->boxplot(
        QStringList { QStringLiteral("apple"), QStringLiteral("pear") },
        std::vector<std::vector<double>> { { 1.0, 2.0, 3.0 }, { 2.0, 4.0 } });
    QVERIFY(box);
    QCOMPARE(box->dataCount(), 2);
    QCOMPARE(box->at(1).key, 1.0);
}

void TestCategories::unknownNamesAreAppended()
{
    mPlot->xAxis->setCategories({ QStringLiteral("apple"), QStringLiteral("pear") });
    const QCPHandle<QCPBars> bars = mPlot->axisRect()->bar(
        QStringList { QStringLiteral("pear"), QStringLiteral("fig") },
        std::vector<double> { 1.0, 2.0 });
    QVERIFY(bars);
    QCOMPARE(mPlot->xAxis->categories(),
             QStringList({ QStringLiteral("apple"), QStringLiteral("pear"), QStringLiteral("fig") }));
    QCOMPARE(bars->at(0).key, 1.0); // sorted by key
    QCOMPARE(bars->at(1).key, 2.0);
    QCOMPARE(bars->at(1).value, 2.0);
}

void TestCategories::oneCategoryHasItsRange()
{
    mPlot->xAxis->setCategories({ QStringLiteral("only") });
    QCOMPARE(mPlot->xAxis->range(), QCPRange(-0.5, 0.5));
    QVector<double> ticks;
    mPlot->xAxis->ticker()->generate(mPlot->xAxis->range(), QLocale(), QLatin1Char('g'), 6, ticks,
                                     nullptr, nullptr);
    QCOMPARE(ticks, QVector<double>({ 0.0 }));
}

void TestCategories::emptyCategoriesKeepTheRange()
{
    mPlot->xAxis->setRange(0, 10);
    mPlot->xAxis->setCategories({ });
    QVERIFY(mPlot->xAxis->categories().isEmpty());
    QCOMPARE(mPlot->xAxis->range(), QCPRange(0, 10));
}

void TestCategories::hugeRangesClampBeforeCasting()
{
    const auto ticker = QSharedPointer<QCPAxisTickerCategory>::create(
        QStringList { QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c") });
    QVector<double> ticks;
    QVector<QString> labels;
    ticker->generate(QCPRange(1e300, 1.5e300), QLocale(), QLatin1Char('g'), 6, ticks, nullptr,
                     &labels);
    QVERIFY(ticks.isEmpty());
    QVERIFY(labels.isEmpty());
    ticker->generate(QCPRange(-1e300, 1e300), QLocale(), QLatin1Char('g'), 6, ticks, nullptr,
                     &labels);
    QCOMPARE(ticks, QVector<double>({ 0.0, 1.0, 2.0 }));
    ticker->generate(QCPRange(-1e300, -1e200), QLocale(), QLatin1Char('g'), 6, ticks, nullptr,
                     &labels);
    QVERIFY(ticks.isEmpty());
    QVERIFY(labels.isEmpty());
    labels.clear();
    ticker->generate(QCPRange(0.2, 1.8), QLocale(), QLatin1Char('g'), 6, ticks, nullptr, &labels);
    QCOMPARE(ticks, QVector<double>({ 1.0 }));
    QCOMPARE(labels, QVector<QString>({ QStringLiteral("b") }));
}

void TestCategories::crowdedLabelsKeepARegularStep()
{
    RecordingAxisPainter painter(mPlot);
    configurePainter(painter);
    painter.numberedTicks = true;
    painter.firstTickIndex = 0;
    const QStringList names { QStringLiteral("i"), QStringLiteral("m"), QStringLiteral("W"),
                              QStringLiteral("l"), QStringLiteral("o") };
    for (int i = 0; i < 100; ++i)
    {
        painter.tickPositions.append(20.0 + 300.0 * i / 99.0);
        painter.tickLabels.append(names.at(i % names.size()));
    }
    QCPPainter qpainter;
    paint(painter, qpainter);
    QVERIFY(painter.drawn.size() > 1);
    QVERIFY(painter.drawn.size() < 50);
    const double step = painter.drawn[1].position - painter.drawn[0].position;
    QVERIFY(step > 3.0);
    for (std::size_t i = 1; i < painter.drawn.size(); ++i)
        QVERIFY(std::abs(painter.drawn[i].position - painter.drawn[i - 1].position - step) < 1e-6);
}

void TestCategories::crowdedPlainAxisKeepsGreedyRule()
{
    RecordingAxisPainter painter(mPlot);
    configurePainter(painter);
    const QStringList labels { QStringLiteral("11"), QStringLiteral("2000"),
                               QStringLiteral("3"),  QStringLiteral("4000"),
                               QStringLiteral("5"),  QStringLiteral("6000"),
                               QStringLiteral("7"),  QStringLiteral("8000"),
                               QStringLiteral("9"),  QStringLiteral("1000") };
    for (int i = 0; i < int(labels.size()); ++i)
    {
        painter.tickPositions.append(20.0 + 300.0 * i / double(labels.size() - 1));
        painter.tickLabels.append(labels.at(i));
    }
    std::vector<int> expected;
    std::pair<double, double> last;
    bool hasLast = false;
    for (int i = 0; i < int(labels.size()); ++i)
    {
        const auto extent = painter.extentOf(labels.at(i));
        const double from = painter.tickPositions.at(i) + extent.from;
        const double to = from + extent.length;
        if (hasLast && from < last.second && to > last.first)
            continue;
        expected.push_back(i);
        last = { from, to };
        hasLast = true;
    }
    QCPPainter qpainter;
    paint(painter, qpainter);
    QCOMPARE(int(painter.drawn.size()), int(expected.size()));
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        QCOMPARE(painter.drawn[i].position, painter.tickPositions.at(expected[i]));
        QCOMPARE(painter.drawn[i].text, labels.at(expected[i]));
    }
}

void TestCategories::pannedCategoriesKeepTheirNames()
{
    RecordingAxisPainter painter(mPlot);
    configurePainter(painter);
    painter.numberedTicks = true;
    const int count = 60;
    for (int i = 0; i < count; ++i)
    {
        painter.tickPositions.append(20.0 + 300.0 * i / double(count - 1));
        painter.tickLabels.append(QString::number(i));
    }
    std::vector<int> firstIndices;
    std::vector<int> secondIndices;
    QStringList firstTexts;
    for (const int origin : { 0, 2 })
    {
        painter.firstTickIndex = origin;
        painter.drawn.clear();
        QCPPainter qpainter;
        paint(painter, qpainter);
        QVERIFY(painter.drawn.size() > 1);
        auto& out = origin == 0 ? firstIndices : secondIndices;
        for (const auto& label : painter.drawn)
        {
            const int tick = label.text.toInt();
            QVERIFY(tick >= 0 && tick < count);
            out.push_back(origin + tick);
        }
        if (origin == 0)
        {
            for (const auto& label : painter.drawn)
                firstTexts.append(label.text);
        }
    }
    const int stride = firstIndices[1] - firstIndices[0];
    QVERIFY(stride > 1);
    for (const int index : firstIndices)
        QCOMPARE(index % stride, 0);
    for (const int index : secondIndices)
        QCOMPARE(index % stride, 0);
    QVERIFY(firstTexts.size() == qsizetype(firstIndices.size()));
}

void TestCategories::thinnedNamesNeverOverlap()
{
    RecordingAxisPainter painter(mPlot);
    configurePainter(painter);
    painter.numberedTicks = true;
    const int count = 24;
    QStringList names;
    for (int i = 0; i < count; ++i)
    {
        painter.tickPositions.append(20.0 + 300.0 * i / double(count - 1));
        // Every third name is long, so what fits depends on which names are shown.
        names.append(i % 3 == 1 ? QStringLiteral("a very long name %1").arg(i) : QString::number(i));
        painter.tickLabels.append(names.last());
    }
    for (int origin = -7; origin <= 7; ++origin)
    {
        painter.firstTickIndex = origin;
        painter.drawn.clear();
        QCPPainter qpainter;
        paint(painter, qpainter);
        QVERIFY(!painter.drawn.empty());
        double previousEnd = -1e9;
        for (const auto& label : painter.drawn)
        {
            const double centre = painter.tickPositions.at(names.indexOf(label.text));
            const double half = QCP::paintedMetrics(painter.tickLabelFont).horizontalAdvance(label.text) / 2.0;
            QVERIFY(centre - half >= previousEnd - 2.0);
            previousEnd = centre + half;
        }
    }
}

void TestCategories::anAxisWithoutCategoriesSaysSo()
{
    QCOMPARE(mPlot->xAxis->categories(), QStringList());
    QCOMPARE(mPlot->xAxis->categoryIndex(QStringLiteral("apple")), qsizetype(-1));
}

void TestCategories::aRepeatedNameIsOneCategory()
{
    const auto bars = mPlot->axisRect()->bar(
        QStringList { QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("a") },
        std::vector<double> { 1.0, 2.0, 3.0 });
    QVERIFY(bars);
    QCOMPARE(mPlot->xAxis->categories(), QStringList({ QStringLiteral("a"), QStringLiteral("b") }));
    QCOMPARE(bars->dataCount(), 3);
    QCOMPARE(bars->at(1).key, 0.0);
}

void TestCategories::aRangePastTheLastNameHasNoTick()
{
    const auto ticker = QSharedPointer<QCPAxisTickerCategory>::create(
        QStringList { QStringLiteral("a"), QStringLiteral("b") });
    QVector<double> ticks;
    ticker->generate(QCPRange(1.5, 10), QLocale(), QLatin1Char('g'), 6, ticks, nullptr, nullptr);
    QVERIFY(ticks.isEmpty());
    ticker->generate(QCPRange(-10, -0.5), QLocale(), QLatin1Char('g'), 6, ticks, nullptr, nullptr);
    QVERIFY(ticks.isEmpty());
}

void TestCategories::aNewNameKeepsTheZoom()
{
    const QStringList names { QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c") };
    mPlot->axisRect()->bar(names, std::vector<double> { 1.0, 2.0, 3.0 });
    mPlot->axisRect()->line({ QStringLiteral("d") }, std::vector<double> { 4.0 });
    QCOMPARE(mPlot->xAxis->range(), QCPRange(-0.5, 3.5)); // all were shown, all still are
    mPlot->xAxis->setRange(0.2, 1.8);
    mPlot->axisRect()->line({ QStringLiteral("a"), QStringLiteral("e") },
                            std::vector<double> { 1.0, 2.0 });
    QCOMPARE(mPlot->xAxis->categories().size(), qsizetype(5));
    QCOMPARE(mPlot->xAxis->range(), QCPRange(0.2, 1.8));
}
