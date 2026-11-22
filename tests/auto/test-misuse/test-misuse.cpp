#include "test-misuse.h"
#include "../misuse-recorder.h"

namespace
{
void other(const char*, const char*) {}

int guarded(bool ok)
{
    QCP_CHECK_OR_RETURN(ok, "no", -1);
    return 1;
}
} // namespace

void TestMisuse::init()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
}

void TestMisuse::cleanup() { qcp::setMisuseHandler(nullptr); }

void TestMisuse::checkPassesSilently()
{
    QCP_CHECK(true, "x");
    QVERIFY(test_misuse::calls.empty());
}

void TestMisuse::checkReportsWhereAndWhat()
{
    QCP_CHECK(false, "bad axis");
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what, std::string("bad axis"));
    QVERIFY(test_misuse::calls[0].where.find("checkReportsWhereAndWhat") != std::string::npos);
}

void TestMisuse::checkOrReturnRefuses()
{
    QCOMPARE(guarded(false), -1);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(guarded(true), 1);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
}

void TestMisuse::setMisuseHandlerReturnsPrevious()
{
    QVERIFY(qcp::setMisuseHandler(other) == test_misuse::record);
}

void TestMisuse::textTickerRefusesUnequalLengths()
{
    QCPAxisTickerText ticker;
    ticker.addTicks(QVector<double> { 1, 2, 3 }, QVector<QString> { "a", "b" });
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(ticker.ticks().isEmpty());

    ticker.addTick(1, "kept");
    ticker.setTicks(QVector<double> { 1, 2, 3 }, QVector<QString> { "a", "b" });
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QCOMPARE(ticker.ticks().value(1), QString("kept"));
}

void TestMisuse::ohlcBinningRefusesUnequalLengths()
{
    const QCPFinancialDataContainer binned
        = QCPFinancial::timeSeriesToOhlc(QVector<double> { 0, 1, 2 }, QVector<double> { 5, 6 }, 1);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY(binned.isEmpty());
}
