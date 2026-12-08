#pragma once
#include <QtTest/QtTest>

class QCustomPlot;

class TestCreationMode : public QObject {
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void itemDeletedByAPressSlotIsNotAnnounced();
    void aCreatorThatDeletesThePlotIsSurvived();
    void aPositionerThatDeletesTheItemIsSurvived();
    void aPositionerThatDeletesThePlotIsSurvived();

    // State machine basics
    void initialStateIsIdle();
    void noCreatorSetClickDoesNothing();

    // Click-move-click creation
    void vspanCreationClickMoveClick();
    void positionerTakesAHandle_data();
    void positionerTakesAHandle();
    void itemCreatedInASecondAxisRectIsClippedToIt();
    void hspanCreationClickMoveClick();
    void rspanCreationClickMoveClick();

    // Cancellation
    void cancelWithEscape();
    void cancelWithRightClick();
    void cancelCleansUpItem();

    // Modifier trigger and batch mode
    void modifierTriggerCreatesItem();
    void modifierNotHeldDoesNothing();
    void batchModeStaysActiveAfterCommit();

    // Priority and fallback
    void creationTakesPriorityOverSelectionRect();
    void fallbackTwoPositionItem();

    // Cursor and edge cases
    void cursorChangesInCreationMode();
    void clickOutsideAxisRectDoesNothing();
    void creatorReturnsNullDoesNotCrash();
    void disableCreationModeDuringDrawingCancels();
    void batchModeIgnoresExistingItems();
    void multiAxisRectCreation();

    // Typed creator and positioner
    void creatorReturnsAHandle();
    void positionerGetsTheTypedItem();
    void positionerTypeMismatchReportsOnce();
    void refusedCreatorCancels();

private:
    QCustomPlot* mPlot = nullptr;
};
