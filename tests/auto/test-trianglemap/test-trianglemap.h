#pragma once

#include <QtTest/QtTest>
#include <vector>

class QCustomPlot;

class TestTriangleMap : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void trianglesAreThoseOfMatplotlib();
    void linesAndAreasAreThoseOfMatplotlib();
    void aGridHasTwoTrianglesPerSquare();
    void degeneratePointsGiveNoTriangle();
    void eachTriangleHasTheColourOfItsMean();
    void badPointsAreLeftOut();
    void aLogAxisLeavesOutWhatItCannotShow();
    void givenTrianglesMayHaveAHole();
    void badInputIsRefused();
    void tricontourShowsLinesOnly();
    void tricontourfFillsAndFitsItsColours();
    void anExportDrawsEverythingAtOnce();
    void aThreadFeedsNewData();
    void aSlotMayDeleteTheMap();
    void rangesSkipBadPoints();
    void settingsTellTheirChange();

private:
    //! The commands of one kind that the last drawing of \a plottable recorded.
    template <typename Command, typename Plottable>
    static std::vector<Command> recorded(const Plottable& plottable);

    QCustomPlot* mPlot = nullptr;
};
