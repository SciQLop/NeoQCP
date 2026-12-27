#include "qcustomplot.h"
#include <QtTest/QtTest>

class TestMisuse : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void checkPassesSilently();
    void checkReportsWhereAndWhat();
    void checkOrReturnRefuses();
    void checkedIntRefusesTooLarge();
    void setMisuseHandlerReturnsPrevious();
    void textTickerRefusesUnequalLengths();
    void ohlcBinningRefusesUnequalLengths();

    void setLayerRefusesAnUnknownName();
    void setLayerRefusesALayerOfAnotherPlot();
    void setCurrentLayerRefusesAnUnknownName();
    void setCurrentLayerRefusesALayerOfAnotherPlot();
    void removePlottableRefusesAForeignPlottable();
    void setKeyAxisRefusesAForeignAxis();
    void setValueAxisRefusesAForeignAxis();
    void removePlottableByIndexRefusesOutOfRange();
    void removeGraphByIndexRefusesOutOfRange();
    void anIndexOutOfRangeIsRefused();
    void aPlotWithoutARectHasNoneAndSaysNothing();
    void addGraphRefusesTheAxesOfAnotherPlot();
    void addGraphRefusesAPlotWithoutAxes();
    void anInactivePainterIsRefused();
    void removeItemByIndexRefusesOutOfRange();
    void removePlottableGroupRefusesAForeignGroup();
    void removeItemRefusesAForeignItem();
    void removeAxisRefusesAForeignAxis();
    void legendRemoveItemRefusesAForeignItem();
    void setRangeRefusesTheRangeItCannotShow();
    void everyRangeSetterRefusesTheRangeItCannotShow();
    void anAxisRefusesAnEmptySpan();
    void anAxisRefusesANarrowSpan();
    void aColourScaleRefusesAnEmptySpan();
    void aColourMapRefusesAnEmptySpan();
    void wheelZoomPastTheBoundIsSilent();
    void aFitPastTheBoundIsSilent();
    void setComponentFillRefusesAnUnknownColumn();
    void setComponentErrorBarsRefusesBadColumns();
    void addMemberRefusesAForeignPlottable();
    void removeMemberRefusesANonMember();
    void setParentAnchorRefusesItselfOnce();
    void removeRadialAxisRefusesAForeignAxis();
    void addLayerRefusesADuplicateName();
    void moveLayerRefusesAForeignLayer();
    void moveLayerRefusesAForeignOtherLayer();
    void theLibraryKeepsQuietWhenAStandardLayerIsGone();
    void aJoiningRectKeepsQuietWhenAStandardLayerIsGone();
    void anInsetLeavingKeepsQuietWhenTheFallbackLayersAreGone();
    void removingAnItemMidDeletionKeepsQuiet();
    void removingAnAxisMidDeletionKeepsQuiet();
    void removingAGroupMemberMidDeletionKeepsQuiet();
    void removingARadialAxisMidDeletionKeepsQuiet();

    void addLayerHandsBackTheLayerItMade();

    void everyEntryPointRefusesAnotherThread_data();
    void everyEntryPointRefusesAnotherThread();
};
