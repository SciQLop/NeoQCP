#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestGridRhi : public QObject {
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void theGridLayerIsMadeWithTheRhi();
    void rasterExportOfAShownPlotKeepsGpuLinesAndFills();
    void layerReplotDoesNotStackGpuGeometry();
    void gradientGraphFillLooksTheSameOnScreenAndInExports();
    void dashedGridPenIsDashedOnScreen();
    void zeroLineIsNotOverdrawnOnScreen();
    void theZeroLineIsDrawnBetweenTicks();
    void theZeroLineReplacesNoOtherTickOfASymlogAxis();
    void aSubTickAtZeroDoesNotHideTheZeroLineOnScreen();
    void theGridOnScreenFollowsItsTicksAndPen();
    void colorScaleTicksAreDrawnOnScreen();
    void aGpuGridOnSymlogMatchesThePainterGrid();
    void aZoomedSymlogGridKeepsTheTicksAligned();
    void thinLinesAreOneLogicalPixelOnScreen();
    void replotDoesNotCrash();
    void replotWithSubGridDoesNotCrash();
    void replotWithZeroLineDoesNotCrash();
    void replotWithLogAxisDoesNotCrash();
    void replotWithReversedAxisDoesNotCrash();
    void replotMultipleAxisRectsDoesNotCrash();
    void exportStillUsesQPainter();
    void noGpuLayerIsOfferedWhileExporting();
    void tickMarksFollowPanWithoutRebuild();
    void gridLinesStayAlignedWithTicksAtEpochScale();
    void deletedGridKeepsTickCache();

private:
    QCustomPlot* mPlot = nullptr;
};
