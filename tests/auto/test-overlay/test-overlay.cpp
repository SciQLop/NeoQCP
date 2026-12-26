#include "test-overlay.h"
#include <QtWidgets/qtestsupport_widgets.h> // QTest::qWaitForWindowExposed

void TestOverlay::init()
{
    mPlot = new QCustomPlot();
    mPlot->resize(400, 300);
    mPlot->show();
    QVERIFY(QTest::qWaitForWindowExposed(mPlot));
}

void TestOverlay::cleanup()
{
    delete mPlot;
}

void TestOverlay::showMessageStoresText()
{
    QCPOverlay* ov = mPlot->overlay();
    QVERIFY(ov != nullptr);
    ov->showMessage("hello", QCPOverlay::Level::Info);
    QCOMPARE(ov->text(), QString("hello"));
    QCOMPARE(ov->level(), QCPOverlay::Level::Info);
    QVERIFY(ov->visible());
}

void TestOverlay::clearMessageHidesOverlay()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("hello", QCPOverlay::Level::Error);
    ov->clearMessage();
    QCOMPARE(ov->text(), QString());
    QVERIFY(!ov->visible());
}

void TestOverlay::showMessageEmitsSignal()
{
    QCPOverlay* ov = mPlot->overlay();
    QSignalSpy spy(ov, &QCPOverlay::messageChanged);
    ov->showMessage("test", QCPOverlay::Level::Warning);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toString(), QString("test"));
}

void TestOverlay::compactRectIsSingleLine()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("test", QCPOverlay::Level::Info, QCPOverlay::SizeMode::Compact, QCPOverlay::Position::Top);
    QApplication::processEvents();
    QApplication::processEvents();
    QRect r = ov->overlayRect();
    QFontMetrics fm(ov->font());
    QCOMPARE(r.height(), fm.height() + 8);
    QCOMPARE(r.width(), mPlot->width());
}

void TestOverlay::fitContentRectFitsText()
{
    QCPOverlay* ov = mPlot->overlay();
    QString longText = "Line one\nLine two\nLine three";
    ov->showMessage(longText, QCPOverlay::Level::Info, QCPOverlay::SizeMode::FitContent, QCPOverlay::Position::Top);
    QApplication::processEvents();
    QApplication::processEvents();
    QRect r = ov->overlayRect();
    QFontMetrics fm(ov->font());
    QVERIFY(r.height() > fm.height() + 8);
    QCOMPARE(r.width(), mPlot->width());
}

void TestOverlay::fullWidgetRectCoversWidget()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("error", QCPOverlay::Level::Error, QCPOverlay::SizeMode::FullWidget);
    QApplication::processEvents();
    QApplication::processEvents();
    QRect r = ov->overlayRect();
    QCOMPARE(r, mPlot->rect());
}

void TestOverlay::positionTop()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("top", QCPOverlay::Level::Info, QCPOverlay::SizeMode::Compact, QCPOverlay::Position::Top);
    QApplication::processEvents();
    QApplication::processEvents();
    QCOMPARE(ov->overlayRect().top(), 0);
}

void TestOverlay::positionBottom()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("bot", QCPOverlay::Level::Info, QCPOverlay::SizeMode::Compact, QCPOverlay::Position::Bottom);
    QApplication::processEvents();
    QApplication::processEvents();
    QCOMPARE(ov->overlayRect().bottom(), mPlot->height() - 1);
}

void TestOverlay::positionLeft()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("left", QCPOverlay::Level::Info, QCPOverlay::SizeMode::Compact, QCPOverlay::Position::Left);
    QApplication::processEvents();
    QApplication::processEvents();
    QRect r = ov->overlayRect();
    QCOMPARE(r.left(), 0);
    QFontMetrics fm(ov->font());
    QCOMPARE(r.width(), fm.height() + 8);
}

void TestOverlay::positionRight()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("right", QCPOverlay::Level::Info, QCPOverlay::SizeMode::Compact, QCPOverlay::Position::Right);
    QApplication::processEvents();
    QApplication::processEvents();
    QCOMPARE(ov->overlayRect().right(), mPlot->width() - 1);
}

void TestOverlay::opacityRoundtrip()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->setOpacity(0.75);
    QCOMPARE(ov->opacity(), 0.75);
    ov->setOpacity(-0.5);
    QCOMPARE(ov->opacity(), 0.0);
    ov->setOpacity(1.5);
    QCOMPARE(ov->opacity(), 1.0);
}

void TestOverlay::showMessageTriggersReplot()
{
    QCPOverlay* ov = mPlot->overlay();
    QSignalSpy spy(mPlot, &QCustomPlot::afterReplot);
    ov->showMessage("trigger", QCPOverlay::Level::Info);
    QApplication::processEvents();
    QApplication::processEvents();
    QVERIFY(spy.count() >= 1);
}

void TestOverlay::collapseToggle()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("Line one\nLine two\nLine three",
                    QCPOverlay::Level::Info, QCPOverlay::SizeMode::FitContent, QCPOverlay::Position::Top);
    ov->setCollapsible(true);
    QVERIFY(!ov->isCollapsed());

    QSignalSpy spy(ov, &QCPOverlay::collapsedChanged);
    ov->setCollapsed(true);
    QVERIFY(ov->isCollapsed());
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toBool(), true);

    ov->setCollapsed(false);
    QVERIFY(!ov->isCollapsed());
    QCOMPARE(spy.count(), 2);
}

void TestOverlay::clickPassThroughCompact()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("status", QCPOverlay::Level::Info, QCPOverlay::SizeMode::Compact, QCPOverlay::Position::Top);
    QApplication::processEvents();
    QApplication::processEvents();

    QRect r = ov->overlayRect();
    QPointF center = r.center();
    QCPLayerable* layerable = ov;
    double dist = layerable->selectTest(center, false);
    QCOMPARE(dist, -1.0);
}

void TestOverlay::clickBlockedFullWidget()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("error", QCPOverlay::Level::Error, QCPOverlay::SizeMode::FullWidget);
    QApplication::processEvents();
    QApplication::processEvents();

    QPointF center = mPlot->rect().center();
    QCPLayerable* layerable = ov;
    double dist = layerable->selectTest(center, false);
    QCOMPARE(dist, 0.0);
}

void TestOverlay::overlayStaysTopmost()
{
    QVERIFY(mPlot->overlay());
    QVERIFY(mPlot->addLayer("userLayer"));
    mPlot->replot();
    QApplication::processEvents();

    QCPLayer* notifLayer = mPlot->layer("notification");
    QVERIFY(notifLayer != nullptr);
    QCOMPARE(notifLayer->index(), mPlot->layerCount() - 1);
}

void TestOverlay::overlaySurvivesClear()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("persist", QCPOverlay::Level::Info);
    const int plottablesBefore = mPlot->plottableCount();
    QCOMPARE(mPlot->clearPlottables(), plottablesBefore);
    const int itemsBefore = mPlot->itemCount();
    QCOMPARE(mPlot->clearItems(), itemsBefore);
    const int graphsBefore = mPlot->graphCount();
    QCOMPARE(mPlot->clearGraphs(), graphsBefore);
    QCOMPARE(ov->text(), QString("persist"));
    QVERIFY(ov->visible());
    QCOMPARE(mPlot->overlay(), ov);
}

void TestOverlay::overlayAccessorCreatesLazily()
{
    QCPOverlay* ov1 = mPlot->overlay();
    QCPOverlay* ov2 = mPlot->overlay();
    QVERIFY(ov1 != nullptr);
    QCOMPARE(ov1, ov2);
    QCOMPARE(ov1->layer()->name(), QString("notification"));
}

void TestOverlay::overlayExcludedFromExport()
{
    QCPOverlay* ov = mPlot->overlay();
    ov->showMessage("should not appear", QCPOverlay::Level::Error, QCPOverlay::SizeMode::FullWidget);
    QApplication::processEvents();
    QApplication::processEvents();

    QPixmap px = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) });
    QImage img = px.toImage();
    QColor centerColor = img.pixelColor(200, 150);
    QColor errorColor = QColor(178, 34, 34);
    QVERIFY(centerColor != errorColor);
}

void TestOverlay::updateWhileVisibleRedrawsLayer_data()
{
    QTest::addColumn<int>("change");
    QTest::newRow("showMessage") << 0;
    QTest::newRow("setOpacity") << 1;
    QTest::newRow("setFont") << 2;
    QTest::newRow("setCollapsed") << 3;
    QTest::newRow("setCollapsible") << 4;
}

// The notification layer is buffered: a change to a message already on screen must
// dirty that buffer, or the replot keeps painting the old message (SciQLop tutorial:
// an Info message followed by a Warning stayed green until cleared).
void TestOverlay::updateWhileVisibleRedrawsLayer()
{
    QFETCH(int, change);
    QCPOverlay* ov = mPlot->overlay();
    ov->setCollapsible(change == 3);
    ov->showMessage("Info first", QCPOverlay::Level::Info, QCPOverlay::SizeMode::FitContent);
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    auto buffer = ov->layer()->mPaintBuffer.toStrongRef();
    QVERIFY(buffer);
    QVERIFY(!buffer->contentDirty());

    switch (change)
    {
        case 0: ov->showMessage("Data gap detected", QCPOverlay::Level::Warning, QCPOverlay::SizeMode::FitContent); break;
        case 1: ov->setOpacity(0.5); break;
        case 2: { QFont f = ov->font(); f.setPointSize(f.pointSize() + 4); ov->setFont(f); break; }
        case 3: ov->setCollapsed(true); break;
        case 4: ov->setCollapsible(true); break;
    }
    QVERIFY(buffer->contentDirty());
}
