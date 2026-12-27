#pragma once
#include <QtTest/QtTest>

class TestAxisTicker : public QObject
{
    Q_OBJECT
private slots:
    void moreTicksThanAnAxisCanShowAreNone_data();
    void moreTicksThanAnAxisCanShowAreNone();
    void theWarningComesOncePerTickerUntilTheRangeFits();
    void multiplesOfATinyStepStayFinite();
    void powersOfOneAreTheStep();
    void powersBelowOneAreTheNearest();
    void farDatesKeepTheirTicks();
    void farPiTicksKeepTheirSign();
    void longTimesFitTheirLabel();
    void aFormatOfDaysStepsByDays_data();
    void aFormatOfDaysStepsByDays();
};
