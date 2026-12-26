#pragma once

#include <QtTest/QtTest>

class TestAxisTag : public QObject
{
    Q_OBJECT
private slots:
    void aTagFollowsItsValueOnItsAxis();
    void aTagWithoutTextUsesTheAxisTickerLabel();
    void aTagHidesOutOfRangeAndOnLogNonPositive();
    void aNegativeLogAxisShowsNegativeTags();
    void aPanDoesNotRecordTheTagAgain();
    void aTinySpanChangeRecordsTheTagAgain();
    void aPanThatWidensTheTickLabelsRecordsTheTagAgain();
    void aTagGoesWithItsAxis();
    void aTagWorksOnAColorScaleAxis();
    void aTagIsHitOnItsBodyAndMissesFarAway();
    void aTagStylesAndSignals();
    void aTagFormatsTheValue();
    void aTagOnAnInsetFollowsTheInset();
};
