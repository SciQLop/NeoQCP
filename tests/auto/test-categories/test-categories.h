#pragma once

#include <QtTest/QtTest>

class QCustomPlot;

class TestCategories : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void tickerLabelsEachCategory();
    void setCategoriesInstallsTickerAndRange();
    void categoryIndexFindsNames();
    void unknownCategoryIsMinusOne();
    void barTakesCategoryNames();
    void lineTakesCategoryNames();
    void scatterTakesCategoryNames();
    void boxplotTakesCategoryNames();
    void unknownNamesAreAppended();
    void oneCategoryHasItsRange();
    void emptyCategoriesKeepTheRange();
    void hugeRangesClampBeforeCasting();
    void crowdedLabelsKeepARegularStep();
    void crowdedPlainAxisKeepsGreedyRule();
    void pannedCategoriesKeepTheirNames();
    void thinnedNamesNeverOverlap();
    void anAxisWithoutCategoriesSaysSo();
    void aRepeatedNameIsOneCategory();
    void aRangePastTheLastNameHasNoTick();
    void aNewNameKeepsTheZoom();

private:
    QCustomPlot* mPlot = nullptr;
};
