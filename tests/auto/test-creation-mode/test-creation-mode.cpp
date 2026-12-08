#include "test-creation-mode.h"
#include "../../../src/qcp.h"
#include "../../../src/item-creation-state.h"
#include "../misuse-recorder.h"
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPointer>
#include <functional>

Q_DECLARE_METATYPE(std::function<void(QCustomPlot*)>)

namespace {
void sendMouseClick(QWidget* w, Qt::MouseButton button, Qt::KeyboardModifiers mods, const QPoint& pos)
{
    QMouseEvent press(QEvent::MouseButtonPress, pos, w->mapToGlobal(pos), button, button, mods);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, w->mapToGlobal(pos), button, Qt::NoButton, mods);
    QApplication::sendEvent(w, &press);
    QApplication::sendEvent(w, &release);
}

void sendMouseMove(QWidget* w, const QPoint& pos)
{
    QMouseEvent move(QEvent::MouseMove, pos, w->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w, &move);
}

void sendKeyClick(QWidget* w, Qt::Key key)
{
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
    QApplication::sendEvent(w, &release);
}

const auto vspanPositioner = [](QCPItemSpan* span, double ak, double, double ck, double) {
    span->setRange(QCPRange(ak, ck));
};

void freeSpanPositioner(const qcp::HandleFor<QCPItemSpan>& span, double ak, double, double ck, double)
{
    span->setRange(QCPRange(ak, ck));
}

const auto hspanPositioner = [](QCPItemSpan* span, double, double av, double, double cv) {
    span->setRange(QCPRange(av, cv));
};

const auto rspanPositioner = [](QCPItemRSpan* rs, double ak, double av, double ck, double cv) {
    rs->setKeyRange(QCPRange(ak, ck));
    rs->setValueRange(QCPRange(av, cv));
};
} // namespace

void TestCreationMode::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();
}

void TestCreationMode::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestCreationMode::initialStateIsIdle()
{
    QVERIFY(!mPlot->creationModeEnabled());
}

void TestCreationMode::noCreatorSetClickDoesNothing()
{
    mPlot->setCreationModeEnabled(true);
    QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestCreationMode::vspanCreationClickMoveClick()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setItemPositioner(vspanPositioner);
    mPlot->setCreationModeEnabled(true);

    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    QPoint p1 = QPoint(mPlot->xAxis->coordToPixel(2), mPlot->axisRect()->center().y());
    QPoint p2 = QPoint(mPlot->xAxis->coordToPixel(6), mPlot->axisRect()->center().y());

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p1);
    QCOMPARE(mPlot->itemCount(), 1);

    sendMouseMove(mPlot, p2);
    QApplication::processEvents();

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);

    QCOMPARE(created.count(), 1);
    auto* span = qobject_cast<QCPItemSpan*>(created.at(0).at(0).value<QCPItem*>());
    QVERIFY(span);
    QVERIFY(qAbs(span->range().lower - 2.0) < 0.5);
    QVERIFY(qAbs(span->range().upper - 6.0) < 0.5);
}

void TestCreationMode::positionerTakesAHandle_data()
{
    using Installer = std::function<void(QCustomPlot*)>;
    QTest::addColumn<Installer>("install");
    QTest::newRow("by value") << Installer([](QCustomPlot* plot) {
        plot->setItemPositioner([](qcp::HandleFor<QCPItemSpan> span, double ak, double, double ck, double)
                                { span->setRange(QCPRange(ak, ck)); });
    });
    QTest::newRow("by const reference") << Installer([](QCustomPlot* plot) {
        plot->setItemPositioner([](const qcp::HandleFor<QCPItemSpan>& span, double ak, double, double ck,
                                   double) { span->setRange(QCPRange(ak, ck)); });
    });
    QTest::newRow("free function") << Installer([](QCustomPlot* plot) {
        plot->setItemPositioner(freeSpanPositioner);
    });
    QTest::newRow("generic lambda") << Installer([](QCustomPlot* plot) {
        plot->setItemPositioner([](auto* item, double ak, double, double ck, double) {
            qobject_cast<QCPItemSpan*>(item)->setRange(QCPRange(ak, ck));
        });
    });
}

void TestCreationMode::positionerTakesAHandle()
{
    QFETCH(std::function<void(QCustomPlot*)>, install);
    test_misuse::Scoped misuse;
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    install(mPlot);
    mPlot->setCreationModeEnabled(true);
    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);
    const QPoint p1(mPlot->xAxis->coordToPixel(2), mPlot->axisRect()->center().y());
    const QPoint p2(mPlot->xAxis->coordToPixel(6), mPlot->axisRect()->center().y());

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p1);
    sendMouseMove(mPlot, p2);
    QApplication::processEvents();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);

    QCOMPARE(created.count(), 1);
    auto* span = qobject_cast<QCPItemSpan*>(created.at(0).at(0).value<QCPItem*>());
    QVERIFY(span);
    QVERIFY(qAbs(span->range().lower - 2.0) < 0.5);
    QVERIFY(qAbs(span->range().upper - 6.0) < 0.5);
    QCOMPARE(test_misuse::calls.size(), std::size_t(0));
}

void TestCreationMode::hspanCreationClickMoveClick()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Horizontal); });
    mPlot->setItemPositioner(hspanPositioner);
    mPlot->setCreationModeEnabled(true);

    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    QPoint p1 = QPoint(mPlot->axisRect()->center().x(), mPlot->yAxis->coordToPixel(3));
    QPoint p2 = QPoint(mPlot->axisRect()->center().x(), mPlot->yAxis->coordToPixel(7));

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p1);
    sendMouseMove(mPlot, p2);
    QApplication::processEvents();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);

    QCOMPARE(created.count(), 1);
    auto* span = qobject_cast<QCPItemSpan*>(created.at(0).at(0).value<QCPItem*>());
    QVERIFY(span);
    QVERIFY(qAbs(span->range().lower - 3.0) < 0.5);
    QVERIFY(qAbs(span->range().upper - 7.0) < 0.5);
}

void TestCreationMode::rspanCreationClickMoveClick()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemRSpan>(); });
    mPlot->setItemPositioner(rspanPositioner);
    mPlot->setCreationModeEnabled(true);

    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    QPoint p1 = QPoint(mPlot->xAxis->coordToPixel(2), mPlot->yAxis->coordToPixel(3));
    QPoint p2 = QPoint(mPlot->xAxis->coordToPixel(8), mPlot->yAxis->coordToPixel(7));

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p1);
    sendMouseMove(mPlot, p2);
    QApplication::processEvents();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);

    QCOMPARE(created.count(), 1);
    auto* rspan = qobject_cast<QCPItemRSpan*>(created.at(0).at(0).value<QCPItem*>());
    QVERIFY(rspan);
    QVERIFY(qAbs(rspan->keyRange().lower - 2.0) < 0.5);
    QVERIFY(qAbs(rspan->keyRange().upper - 8.0) < 0.5);
}

void TestCreationMode::cancelWithEscape()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setCreationModeEnabled(true);

    QSignalSpy canceled(mPlot, &QCustomPlot::itemCanceled);

    QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(mPlot->itemCount(), 1);

    sendKeyClick(mPlot, Qt::Key_Escape);
    QCOMPARE(canceled.count(), 1);
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestCreationMode::cancelWithRightClick()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setCreationModeEnabled(true);

    QSignalSpy canceled(mPlot, &QCustomPlot::itemCanceled);

    QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(mPlot->itemCount(), 1);

    sendMouseClick(mPlot, Qt::RightButton, Qt::NoModifier, center);
    QCOMPARE(canceled.count(), 1);
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestCreationMode::cancelCleansUpItem()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setCreationModeEnabled(true);

    QSignalSpy canceled(mPlot, &QCustomPlot::itemCanceled);

    QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(mPlot->itemCount(), 1);

    mPlot->setCreationModeEnabled(false);
    QCOMPARE(canceled.count(), 1);
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestCreationMode::modifierTriggerCreatesItem()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    QVERIFY(!mPlot->creationModeEnabled());

    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    QPoint p1 = QPoint(mPlot->xAxis->coordToPixel(3), mPlot->axisRect()->center().y());
    QPoint p2 = QPoint(mPlot->xAxis->coordToPixel(7), mPlot->axisRect()->center().y());

    sendMouseClick(mPlot, Qt::LeftButton, Qt::ShiftModifier, p1);
    QCOMPARE(mPlot->itemCount(), 1);

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);
    QCOMPARE(created.count(), 1);
}

void TestCreationMode::modifierNotHeldDoesNothing()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    QVERIFY(!mPlot->creationModeEnabled());

    QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestCreationMode::batchModeStaysActiveAfterCommit()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setCreationModeEnabled(true);

    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    QPoint p1 = QPoint(mPlot->xAxis->coordToPixel(2), mPlot->axisRect()->center().y());
    QPoint p2 = QPoint(mPlot->xAxis->coordToPixel(4), mPlot->axisRect()->center().y());
    QPoint p3 = QPoint(mPlot->xAxis->coordToPixel(6), mPlot->axisRect()->center().y());
    QPoint p4 = QPoint(mPlot->xAxis->coordToPixel(8), mPlot->axisRect()->center().y());

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p1);
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);
    QCOMPARE(created.count(), 1);
    QCOMPARE(mPlot->itemCount(), 1);

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p3);
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p4);
    QCOMPARE(created.count(), 2);
    QCOMPARE(mPlot->itemCount(), 2);
}

void TestCreationMode::creationTakesPriorityOverSelectionRect()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setSelectionRectMode(QCP::srmZoom);
    mPlot->setCreationModeEnabled(true);

    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    QPoint p1 = QPoint(mPlot->xAxis->coordToPixel(3), mPlot->axisRect()->center().y());
    QPoint p2 = QPoint(mPlot->xAxis->coordToPixel(7), mPlot->axisRect()->center().y());

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p1);
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);

    QCOMPARE(created.count(), 1);
    QCOMPARE(mPlot->itemCount(), 1);
}

void TestCreationMode::fallbackTwoPositionItem()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemLine>(); });
    // No positioner — uses default 2-position fallback
    mPlot->setCreationModeEnabled(true);

    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    QPoint p1 = QPoint(mPlot->xAxis->coordToPixel(2), mPlot->yAxis->coordToPixel(3));
    QPoint p2 = QPoint(mPlot->xAxis->coordToPixel(8), mPlot->yAxis->coordToPixel(7));

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p1);
    sendMouseMove(mPlot, p2);
    QApplication::processEvents();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);

    QCOMPARE(created.count(), 1);
    auto* line = qobject_cast<QCPItemLine*>(created.at(0).at(0).value<QCPItem*>());
    QVERIFY(line);
}

void TestCreationMode::cursorChangesInCreationMode()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });

    mPlot->setCreationModeEnabled(true);
    QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor);

    QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor);

    QPoint p2 = QPoint(center.x() + 50, center.y());
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);
    QCOMPARE(mPlot->cursor().shape(), Qt::CrossCursor);

    mPlot->setCreationModeEnabled(false);
    QCOMPARE(mPlot->cursor().shape(), Qt::ArrowCursor);
}

void TestCreationMode::clickOutsideAxisRectDoesNothing()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setCreationModeEnabled(true);

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, QPoint(2, 2));
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestCreationMode::creatorReturnsNullDoesNotCrash()
{
    mPlot->setItemCreator([](QCustomPlot&, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return QCPHandle<QCPItemSpan>(); });
    mPlot->setCreationModeEnabled(true);

    QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestCreationMode::disableCreationModeDuringDrawingCancels()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setCreationModeEnabled(true);

    QSignalSpy canceled(mPlot, &QCustomPlot::itemCanceled);

    QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);
    QCOMPARE(mPlot->itemCount(), 1);

    mPlot->setCreationModeEnabled(false);
    QCOMPARE(canceled.count(), 1);
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestCreationMode::batchModeIgnoresExistingItems()
{
    auto existing = mPlot->add<QCPItemSpan>(Qt::Vertical);
    existing->setRange(QCPRange(4, 6));
    existing->setSelectable(QCP::stWhole);
    mPlot->replot();
    QCOMPARE(mPlot->itemCount(), 1);

    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setCreationModeEnabled(true);

    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    double midPx = mPlot->xAxis->coordToPixel(5);
    QPoint onExisting = QPoint(midPx, mPlot->axisRect()->center().y());
    QPoint p2 = QPoint(mPlot->xAxis->coordToPixel(8), mPlot->axisRect()->center().y());

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, onExisting);
    QCOMPARE(mPlot->itemCount(), 2);

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);
    QCOMPARE(created.count(), 1);
    QCOMPARE(mPlot->itemCount(), 2);
}

void TestCreationMode::multiAxisRectCreation()
{
    QCPLayoutGrid* layout = mPlot->plotLayout();
    auto* axisRect2 = new QCPAxisRect(mPlot);
    QVERIFY(layout->addElement(1, 0, std::unique_ptr<QCPAxisRect>(axisRect2)));
    axisRect2->axis(QCPAxis::atBottom)->setRange(0, 100);
    axisRect2->axis(QCPAxis::atLeft)->setRange(0, 100);
    mPlot->replot();

    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis> keyAxis, QCPHandle<QCPAxis>) {
        auto span = p.add<QCPItemSpan>(Qt::Vertical);
        span->setClipAxisRect(keyAxis->axisRect());
        span->setClipToAxisRect(true);
        return span;
    });
    mPlot->setItemPositioner(vspanPositioner);
    mPlot->setCreationModeEnabled(true);

    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    QPoint center2 = axisRect2->rect().center();
    QPoint right2 = QPoint(center2.x() + 50, center2.y());

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center2);
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, right2);

    QCOMPARE(created.count(), 1);
    auto* span = qobject_cast<QCPItemSpan*>(created.at(0).at(0).value<QCPItem*>());
    QVERIFY(span);
    QVERIFY(span->range().lower > 10);
}

// The creation state moved the new item's positions to the axis rect under the mouse, but not its
// clip rect: a span created in a second axis rect took the first rect's height.
void TestCreationMode::itemCreatedInASecondAxisRectIsClippedToIt()
{
    auto* second = new QCPAxisRect(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(second)));
    second->axis(QCPAxis::atBottom)->setRange(0, 10);
    mPlot->replot();
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setItemPositioner(vspanPositioner);
    mPlot->setCreationModeEnabled(true);

    const QPoint p1(second->axis(QCPAxis::atBottom)->coordToPixel(2), second->center().y());
    const QPoint p2(second->axis(QCPAxis::atBottom)->coordToPixel(6), second->center().y());
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p1);
    sendMouseMove(mPlot, p2);
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, p2);

    QCOMPARE(mPlot->itemCount(), 1);
    QCOMPARE(mPlot->item(0)->clipAxisRect(), second);
}

void TestCreationMode::itemDeletedByAPressSlotIsNotAnnounced()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setItemPositioner(vspanPositioner);
    mPlot->setCreationModeEnabled(true);
    int presses = 0;
    connect(mPlot, &QCustomPlot::mousePress, mPlot,
            [this, &presses]
            {
                if (++presses == 2)
                    QCOMPARE(mPlot->clearItems(), 1);
            });
    QList<QCPItem*> announced;
    connect(mPlot, &QCustomPlot::itemCreated, mPlot,
            [this, &announced](QCPItem* item) { announced << item; });

    const int y = mPlot->axisRect()->center().y();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, QPoint(mPlot->xAxis->coordToPixel(2), y));
    sendMouseMove(mPlot, QPoint(mPlot->xAxis->coordToPixel(6), y));
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, QPoint(mPlot->xAxis->coordToPixel(6), y));

    QCOMPARE(presses, 2);
    QCOMPARE(mPlot->itemCount(), 0);
    QVERIFY2(announced.isEmpty(), "itemCreated announced an item a mousePress slot had deleted");
}

void TestCreationMode::aCreatorThatDeletesThePlotIsSurvived()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) {
        delete &p;
        return QCPHandle<QCPItemSpan>();
    });
    mPlot->setCreationModeEnabled(true);
    QPointer<QCustomPlot> alive(mPlot);

    // Only the press: it deletes the plot, so there is no widget left to take the release.
    const QPoint pos = mPlot->axisRect()->rect().center();
    QMouseEvent press(QEvent::MouseButtonPress, pos, mPlot->mapToGlobal(pos), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(mPlot, &press);

    QVERIFY(alive.isNull());
    mPlot = nullptr; // cleanup must not delete it again
}

void TestCreationMode::aPositionerThatDeletesTheItemIsSurvived()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    mPlot->setItemPositioner([](QCPItem* item, double, double, double, double) {
        QCustomPlot* const plot = item->parentPlot().get();
        plot->removeItem(QCPHandle<QCPItem>(item));
    });
    mPlot->setCreationModeEnabled(true);

    const int y = mPlot->axisRect()->center().y();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, QPoint(mPlot->xAxis->coordToPixel(2), y));
    QCOMPARE(mPlot->itemCount(), 0);

    sendMouseMove(mPlot, QPoint(mPlot->xAxis->coordToPixel(6), y));
    sendMouseMove(mPlot, QPoint(mPlot->xAxis->coordToPixel(8), y));
    QCOMPARE(mPlot->itemCount(), 0);
}

void TestCreationMode::aPositionerThatDeletesThePlotIsSurvived()
{
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) { return p.add<QCPItemSpan>(Qt::Vertical); });
    QCustomPlot* const plot = mPlot;
    mPlot->setItemPositioner([plot](QCPItem*, double, double, double, double) { delete plot; });
    mPlot->setCreationModeEnabled(true);
    QPointer<QCustomPlot> alive(mPlot);

    // Only the press: the positioner deletes the plot, so no widget is left for the release.
    const QPoint pos = mPlot->axisRect()->rect().center();
    QMouseEvent press(QEvent::MouseButtonPress, pos, mPlot->mapToGlobal(pos), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(mPlot, &press);

    QVERIFY(alive.isNull());
    mPlot = nullptr; // cleanup must not delete it again
}

void TestCreationMode::creatorReturnsAHandle()
{
    QCPHandle<QCPAxis> keyGiven;
    QCPHandle<QCPAxis> valueGiven;
    mPlot->setItemCreator([&](QCustomPlot& p, QCPHandle<QCPAxis> key, QCPHandle<QCPAxis> value) {
        keyGiven = key;
        valueGiven = value;
        return p.add<QCPItemSpan>(Qt::Vertical);
    });
    mPlot->setCreationModeEnabled(true);
    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    const QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center);

    QCOMPARE(created.count(), 1);
    QCOMPARE(keyGiven.get(), mPlot->xAxis);
    QCOMPARE(valueGiven.get(), mPlot->yAxis);
}

void TestCreationMode::positionerGetsTheTypedItem()
{
    QCPItemSpan* seen = nullptr;
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) {
        return p.add<QCPItemSpan>(Qt::Vertical);
    });
    mPlot->setItemPositioner([&seen](QCPItemSpan* span, double ak, double, double ck, double) {
        seen = span;
        span->setRange(QCPRange(ak, ck));
    });
    mPlot->setCreationModeEnabled(true);
    QSignalSpy created(mPlot, &QCustomPlot::itemCreated);

    const int y = mPlot->axisRect()->center().y();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, QPoint(mPlot->xAxis->coordToPixel(2), y));
    sendMouseMove(mPlot, QPoint(mPlot->xAxis->coordToPixel(6), y));
    QApplication::processEvents();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, QPoint(mPlot->xAxis->coordToPixel(6), y));

    QCOMPARE(created.count(), 1);
    auto* span = qobject_cast<QCPItemSpan*>(created.at(0).at(0).value<QCPItem*>());
    QVERIFY(span);
    QCOMPARE(seen, span);
    QVERIFY(qAbs(span->range().upper - 6.0) < 0.5);
}

// A positioner for another item type is never called, and one creation reports once however many
// moves follow.
void TestCreationMode::positionerTypeMismatchReportsOnce()
{
    test_misuse::Scoped misuse;
    bool called = false;
    mPlot->setItemCreator([](QCustomPlot& p, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) {
        return p.add<QCPItemLine>();
    });
    mPlot->setItemPositioner([&called](QCPItemSpan*, double, double, double, double) { called = true; });
    mPlot->setCreationModeEnabled(true);

    const QPoint center = mPlot->axisRect()->rect().center();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center); // press: the item is created
    sendMouseMove(mPlot, center + QPoint(20, 0));
    QApplication::processEvents();
    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, center + QPoint(40, 0)); // commit

    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY(!called);
}

void TestCreationMode::refusedCreatorCancels()
{
    bool called = false;
    mPlot->setItemCreator([](QCustomPlot&, QCPHandle<QCPAxis>, QCPHandle<QCPAxis>) {
        return QCPHandle<QCPItemSpan>();
    });
    mPlot->setItemPositioner([&called](QCPItemSpan*, double, double, double, double) { called = true; });
    mPlot->setCreationModeEnabled(true);
    QSignalSpy canceled(mPlot, &QCustomPlot::itemCanceled);

    sendMouseClick(mPlot, Qt::LeftButton, Qt::NoModifier, mPlot->axisRect()->rect().center());

    QCOMPARE(canceled.count(), 1);
    QVERIFY(!called);
    QCOMPARE(mPlot->itemCount(), 0);
}
