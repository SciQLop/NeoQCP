#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestRSpan : public QObject {
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void createAndRanges();
    void selectTestEdges();
    void selectTestFill();
    void drawDoesNotCrash();
    void exportFallbackRendersSpan();
    void everyEditAsksForARepaint();
    void drawOnLogAxis();
    void edgesHonourTheirPositionType();
    void fillDragSlotDeletingTheSpanIsSafe();
    void pixelModeDragMovesByPixels();
    void dataDragMovesByMouseDelta();
    void severalMovesKeepTheWholeDrag_data();
    void severalMovesKeepTheWholeDrag();
    void logAxisDragFollowsTheMouseInPixels();
    void mixedEdgesEachMoveInTheirOwnUnit();
    void anEdgeWithAPixelOffsetIsRefused();
    void hoverCursorFollowsTheParts();

private:
    QCustomPlot* mPlot = nullptr;
};
