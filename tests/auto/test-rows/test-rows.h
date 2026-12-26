#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestRows : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void rowsReadBackSortedAndWhole();
    void equalSortKeysStayInTheirOrder();
    void searchesAndRangesMatchAPlainScan_data();
    void searchesAndRangesMatchAPlainScan();
    void rowsStayAsTheyWereRead();
    void anEmptyPlottableAnswersDefaults();
    void removalsTakeTheirBounds();

    void everyDataCallIsAnnouncedAndDrawn_data();
    void everyDataCallIsAnnouncedAndDrawn();
    void aSortKeyThatIsNotFiniteChangesNothing();
    void rowsOfSomebodyElseCannotBeEdited();
    void aSourceOfAnotherShapeIsRefused();
    void viewedArraysAreReadInPlace();

    void outliersBelongToTheirBox();
    void theValueRangeOfABoxHoldsItsOutliers();
    void outliersGoWithTheirBox();
    void anOutlierWithoutABoxIsNotShown();

private:
    QCustomPlot* mPlot = nullptr;
};
