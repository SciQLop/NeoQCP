#include "test-categories.h"

#include "qcustomplot.h"

#include <vector>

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
    QCOMPARE(bars->at(0).key, 2.0);
    QCOMPARE(bars->at(1).key, 1.0);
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
