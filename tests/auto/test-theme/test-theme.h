#include <QtTest/QtTest>
#include "qcustomplot.h"

class TestTheme : public QObject
{
    Q_OBJECT
private slots:
    void lightFactoryDefaults();
    void createGivesAnOwnedHandle();
    void aThemeFactoryNeedsAnOwner();
    void darkFactoryColors();
    void changedSignalEmitted();
    void init();
    void cleanup();
    void applyThemePropagatesBackground();
    void applyThemePropagatesAxisColors();
    void applyThemePropagatesGridColors();
    void applyThemePropagatesLegendColors();
    void applyThemePropagatesTextElementColor();
    void applyThemePreservesPenStyle();
    void perElementOverrideAfterTheme();
    void themeSharing();
    void setThemeNull_revertsToOwned();
    void qssProxyProperties();
    void themeShortcutOnSharedThemeCopiesOwn();
    void coalescing();
    void applyThemePropagatesColorScaleAxis();
    void applyThemeReachesTheRectsOwnScale();
    void itemColorsGivenBeforeTheAdd();
    void textColourSurvivesSetTheme();
    void unsetTextColourFollowsTheTheme();
    void textColourOffAPlot();
    void aTextColourReachesThePicture();
    void aRichTextFollowsTheColour();
    void anInvalidTextColourFollowsTheThemeAgain();
    void aColourGivenOffAPlotIsKeptWhenPlaced();
    void aColourEqualToTheThemeIsKeptAcrossASwitch();
    void aDeletedThemeLeavesBlackText();
    void aColourNobodySetFollowsTheTheme_data();
    void aColourNobodySetFollowsTheTheme();
    void axisSetColorKeepsEveryColourItWrites();
    void aColourSetInAConstructorIsTheUsers();
    void theBackgroundFollowsUntilTheUserSetsIt();
    void anInsetTakesTheBackgroundOfThePlotItJoins();
    void aPartOfAShortcutFollowsTheTheme_data();
    void aPartOfAShortcutFollowsTheTheme();
    void aTitleFollowsUntilItsElementIsGivenAColour();
    void legendRowsFollowTheirLegend();
    void aThemeSignalsOnlyWhatItMoves();
    void anAreaMadeWithoutAPlotKeepsFollowingTheTheme();
    void aSlotOnATitleMayDeleteThePlot();
    void busyIndicatorDefaults();
    void busyIndicatorLightFactory();

private:
    QCustomPlot* mPlot;
};
