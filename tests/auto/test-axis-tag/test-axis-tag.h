#pragma once

#include <QtTest/QtTest>

class TestAxisTag : public QObject
{
    Q_OBJECT
private slots:
    void aTagFollowsItsValueOnItsAxis();
    void aTagWithoutTextUsesTheAxisTickerLabel();
    void aTagHidesOutOfRangeAndOnLogNonPositive();
    void aPanDoesNotRecordTheTagAgain();
    void aTagGoesWithItsAxis();
    void aTagWorksOnAColorScaleAxis();
    void aTagIsHitOnItsBodyAndMissesFarAway();
    void aTagStylesAndSignals();
    void aTagFormatsTheValue();
    void aTagOnAnInsetFollowsTheInset();
};
