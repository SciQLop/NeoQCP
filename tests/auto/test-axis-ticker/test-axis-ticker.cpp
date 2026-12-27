#include "test-axis-ticker.h"
#include "../misuse-recorder.h"
#include "qcustomplot.h"
#include <memory>

namespace
{
struct Ticks
{
    QVector<double> major;
    QVector<QString> labels;
};

Ticks generate(QCPAxisTicker& ticker, const QCPRange& range)
{
    Ticks ticks;
    QVector<double> sub;
    ticker.generate(range, QLocale::c(), QLatin1Char('g'), 6, ticks.major, &sub, &ticks.labels);
    return ticks;
}

using TickerPtr = std::shared_ptr<QCPAxisTicker>;

template <typename Ticker>
std::shared_ptr<Ticker> withTickCount(int count)
{
    auto ticker = std::make_shared<Ticker>();
    ticker->setTickCount(count);
    return ticker;
}
} // namespace

Q_DECLARE_METATYPE(TickerPtr)

void TestAxisTicker::moreTicksThanAnAxisCanShowAreNone_data()
{
    QTest::addColumn<TickerPtr>("ticker");
    QTest::addColumn<QCPRange>("range");
    constexpr int tooMany = 100'000;
    const QCPRange decades(1, 1e9);
    auto fineLog = withTickCount<QCPAxisTickerLog>(tooMany);
    fineLog->setLogBase(1.0001);
    QTest::newRow("a million steps") << TickerPtr(new QCPAxisTickerFixed) << QCPRange(0, 1e6);
    QTest::newRow("more steps than an integer holds")
        << TickerPtr(new QCPAxisTickerFixed) << QCPRange(0, 1e20);
    QTest::newRow("numbers") << TickerPtr(withTickCount<QCPAxisTicker>(tooMany)) << decades;
    QTest::newRow("times") << TickerPtr(withTickCount<QCPAxisTickerTime>(tooMany)) << decades;
    QTest::newRow("dates") << TickerPtr(withTickCount<QCPAxisTickerDateTime>(tooMany)) << decades;
    QTest::newRow("pi") << TickerPtr(withTickCount<QCPAxisTickerPi>(tooMany)) << decades;
    QTest::newRow("powers") << TickerPtr(fineLog) << decades;
}

void TestAxisTicker::moreTicksThanAnAxisCanShowAreNone()
{
    QFETCH(TickerPtr, ticker);
    QFETCH(QCPRange, range);
    const test_misuse::Scoped reports;
    const Ticks ticks = generate(*ticker, range);
    QCOMPARE(ticks.major.size(), 0);
    QCOMPARE(ticks.labels.size(), 0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

void TestAxisTicker::theWarningComesOncePerTickerUntilTheRangeFits()
{
    const test_misuse::Scoped reports;
    QCPAxisTickerFixed ticker;
    for (int pan = 0; pan < 5; ++pan)
        QCOMPARE(generate(ticker, QCPRange(pan, 1e6 + pan)).major.size(), 0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(generate(ticker, QCPRange(0, 5)).major, (QVector<double> { 0, 1, 2, 3, 4, 5 }));
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(generate(ticker, QCPRange(0, 1e6)).major.size(), 0);
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
}

void TestAxisTicker::multiplesOfATinyStepStayFinite()
{
    const test_misuse::Scoped reports;
    QCPAxisTickerFixed ticker;
    ticker.setTickStep(1e-6);
    ticker.setScaleStrategy(QCPAxisTickerFixed::ssMultiples);
    QCOMPARE(generate(ticker, QCPRange(0, 5e20)).major.size(), 6);
    QCOMPARE(test_misuse::calls.size(), std::size_t(0));
}

void TestAxisTicker::powersOfOneAreTheStep()
{
    QCPAxisTickerFixed ticker;
    ticker.setScaleStrategy(QCPAxisTickerFixed::ssPowers);
    QCOMPARE(generate(ticker, QCPRange(0, 20)).major.size(), 21);
    ticker.setTickStep(10);
    QCOMPARE(generate(ticker, QCPRange(0, 200)).major, (QVector<double> { 0, 100, 200 }));
}

void TestAxisTicker::powersBelowOneAreTheNearest()
{
    QCPAxisTickerFixed ticker;
    ticker.setScaleStrategy(QCPAxisTickerFixed::ssPowers);
    ticker.setTickStep(2);
    QCOMPARE(generate(ticker, QCPRange(0, 0.75)).major,
             (QVector<double> { 0, 0.125, 0.25, 0.375, 0.5, 0.625, 0.75 }));
}

void TestAxisTicker::farDatesKeepTheirTicks()
{
    QCPAxisTickerDateTime ticker;
    const Ticks ticks = generate(ticker, QCPRange(0, 1e20));
    QVERIFY(ticks.major.size() >= 3);
    QVERIFY(std::is_sorted(ticks.major.cbegin(), ticks.major.cend()));
    QVERIFY(ticks.major.last() > 5e19);
    QCOMPARE(ticks.labels.size(), ticks.major.size());
}

void TestAxisTicker::farPiTicksKeepTheirSign()
{
    QCPAxisTickerPi ticker;
    const Ticks ticks = generate(ticker, QCPRange(1e7, 1e7 + 10));
    QVERIFY(!ticks.labels.isEmpty());
    for (const QString& label : ticks.labels)
        QVERIFY2(label.startsWith(QStringLiteral("3.1831e+06")), qPrintable(label));
}

void TestAxisTicker::longTimesFitTheirLabel()
{
    QCPAxisTickerTime ticker;
    const Ticks ticks = generate(ticker, QCPRange(1e13, 1e13 + 100));
    QVERIFY(!ticks.labels.isEmpty());
    for (const QString& label : ticks.labels)
        QVERIFY2(label.startsWith(QStringLiteral("2777777777:4")), qPrintable(label));
}

void TestAxisTicker::aFormatOfDaysStepsByDays_data()
{
    QTest::addColumn<QCPRange>("range");
    QTest::addColumn<QVector<double>>("expected");
    QTest::newRow("hours") << QCPRange(0, 5 * 3600) << QVector<double> { 0 };
    QTest::newRow("days") << QCPRange(0, 3 * 86400)
                          << QVector<double> { 0, 86400, 2 * 86400, 3 * 86400 };
}

void TestAxisTicker::aFormatOfDaysStepsByDays()
{
    QFETCH(QCPRange, range);
    QFETCH(QVector<double>, expected);
    QCPAxisTickerTime ticker;
    ticker.setTimeFormat(QStringLiteral("%d"));
    QCOMPARE(generate(ticker, range).major, expected);
}
