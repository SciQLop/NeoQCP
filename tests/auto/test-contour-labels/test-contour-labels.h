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
    void colorMapOptionsCarryContours();
    void rectContourDrawsLinesWithoutColours();

private:
    QCPColorMap* mapWithData(const QVector<double>& x, const QVector<double>& y,
                             const QVector<double>& z);
    QCustomPlot* mPlot = nullptr;
};
