#ifndef TEST_COORDS_H
#define TEST_COORDS_H

#include <QtTest/QtTest>

class TestCoords : public QObject
{
    Q_OBJECT
private slots:
    void mapMatchesCoordToPixel();
    void batchMatchesScalar();
    void interleavedBatchMatchesScalar();
    void translationDetected();
    void dragPanOnATimeRangeIsATranslation();
    void panDeltaIsMeasuredInsideTheRange();
    void aLogScaleZoomIsNotATranslation();
    void positionSetMatchesSetters();
    void refusedAnchorLeavesPositionUntouched();
    void anchorOffsetIsPixelsWhateverTheOldType();
    void pixelLengthLiteralIsAPixelLength();
    void offsetsAddUp();
    void dataOffsetRecordingFollowsTheData();
    void dataOffsetItemPositionFollowsTheData();
    void dataOffsetSurvivesAwkwardAxes();
    void offsetOnlyChangeRepaintsTheItem();
    void mixedImageCornersAreClassifiedOnce();
    void aPointThatMapsNowhereLandsAtTheOrigin();
    void vector2dToPointStaysInThePixelRange();
    void ratioTransformMatchesPixels();
    void aRatioItemOnAnUnsizedPlotDoesNotAbort();
    void aRatioOverAnEmptyRectMapsItsCorner();
    void aPlotWithNoSizeDrawsNoData();
    void mixingSpacesDoesNotCompile();
    void valueTypesConstructAndCompare();
    void valueTypeArithmetic();
    void valueTypesPrint();
    void valueTypesEnforceUnits();
    void positionHandlesTakeTypedPositions();
    void viewportRatioAndRatioOffsetResolve();
};

#endif // TEST_COORDS_H
