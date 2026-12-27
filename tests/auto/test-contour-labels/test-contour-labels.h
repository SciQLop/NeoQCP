#pragma once

#include <QtTest/QtTest>

class QCustomPlot;
class QCPColorMap;

class TestContourLabels : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void labelsAreTextCommandsAndLineIsCut();
    void stylesGiveEachLevelItsPenAndText();
    void twoPiecesOfOneLevelEachGetALabel();
    void labelFormatChangesTheText();
    void labelsAreNeverUpsideDown();
    void invalidStylesAndFormatAreRefused();
    void refusedContourValuesNameTheSetter_data();
    void refusedContourValuesNameTheSetter();
    void zoomedViewKeepsALabelOnTheVisiblePart();
    void untouchedSegmentsKeepExactDataPoints();
    void colorMapOptionsCarryContours();
    void theColumnsFormCarriesContoursToo();
    void rectContourDrawsLinesWithoutColours();
    void rectContourTakesItsOptions_data();
    void rectContourTakesItsOptions();
    void colorMapsTakeTheirAxes();
    void contoursOnNegativeLogRanges();
    void shortSegmentsUnderALabelAreNotDrawn();
    void histogramLabelsAppearAfterAZoom();
    void everyRingWithRoomGetsALabel();

private:
    QCPColorMap* mapWithData(const QVector<double>& x, const QVector<double>& y,
                             const QVector<double>& z);
    QCustomPlot* mPlot = nullptr;
};
