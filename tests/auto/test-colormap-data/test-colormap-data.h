#pragma once
#include "qcustomplot.h"
#include <QtTest/QtTest>

class TestColorMapData : public QObject
{
    Q_OBJECT
private slots:
    void aCopySharesItsCells();
    void anEditOfACopyLeavesTheOriginal_data();
    void anEditOfACopyLeavesTheOriginal();
    void anEditOfTheOriginalLeavesTheCopy();
    void readingDoesNotCopyTheCells();
    void aCopyRepaintsNoMap();
    void assigningToTheCellsOfAMapRepaintsIt();
    void cellsGivenToTheConstructorAreTheGrid();
    void theCellsAreNotTheBufferOfTheCaller_data();
    void theCellsAreNotTheBufferOfTheCaller();
    void aWrongNumberOfCellsIsAMisuse();
    void aNegativeSizeIsEmpty();
    void coordToCellAnswersTheNearestCell();
    void coordToCellAnswersNoCellForNoPlace_data();
    void coordToCellAnswersNoCellForNoPlace();
    void theHandleHasEveryCallOfTheCells();
    void typedCellsAndBins();
};
