#include "test-plottable-group.h"
#include <chrono>

#include "misuse-recorder.h"

void TestPlottableGroup::init()
{
    mPlot = new QCustomPlot(nullptr);
    mPlot->legend->setVisible(true);
}

void TestPlottableGroup::cleanup()
{
    delete mPlot;
}

QCPPlottableGroupLegendItem* TestPlottableGroup::groupRow() const
{
    for (int i = 0; i < mPlot->legend->itemCount(); ++i)
        if (auto* row = qobject_cast<QCPPlottableGroupLegendItem*>(mPlot->legend->item(i)))
            return row;
    return nullptr;
}

int TestPlottableGroup::plottableRows() const
{
    int n = 0;
    for (int i = 0; i < mPlot->legend->itemCount(); ++i)
        if (!qobject_cast<QCPPlottableGroupLegendItem*>(mPlot->legend->item(i)))
            ++n;
    return n;
}

void TestPlottableGroup::groupHasOneLegendRow()
{
    QCPGraph* centre = mPlot->addGraph();
    QCPGraph* low = mPlot->addGraph();
    QCPGraph* high = mPlot->addGraph();
    QCOMPARE(mPlot->legend->itemCount(), 3);

    QCPPlottableGroup* group = mPlot->addPlottableGroup("Shue");
    group->addMember(QCPHandle<QCPPlottable>(centre));
    group->addMember(QCPHandle<QCPPlottable>(low));
    group->addMember(QCPHandle<QCPPlottable>(high));

    QCOMPARE(mPlot->legend->itemCount(), 1);
    QVERIFY(groupRow());
    QCOMPARE(groupRow()->group(), group);
    QCOMPARE(group->members().size(), 3);
    QCOMPARE(centre->group(), group);
    QCOMPARE(qcp::pointers(mPlot->plottableGroups()), QList<QCPPlottableGroup*> { group });
}

void TestPlottableGroup::groupedPlottableCannotRejoinTheLegend()
{
    QCPGraph* graph = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(graph));

    {
        test_misuse::Scoped misuse;
        graph->addToLegend();
        QCOMPARE(test_misuse::calls.size(), size_t(1));
        QCOMPARE(plottableRows(), 0);
    }
    QCOMPARE(plottableRows(), 0);
}

void TestPlottableGroup::doubleClickOnTheRowIsReportedOnce()
{
    QCPGraph* outside = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(mPlot->addGraph());
    group->addMember(mPlot->addGraph());
    QSignalSpy spy(group, &QCPPlottableGroup::doubleClicked);

    emit mPlot->legendDoubleClick(QCPHandle<QCPLegend>(mPlot->legend), QCPHandle<QCPLegendItem>(groupRow()), nullptr);
    QCOMPARE(spy.count(), 1);

    emit mPlot->legendDoubleClick(
        QCPHandle<QCPLegend>(mPlot->legend),
        mPlot->legend->itemWithPlottable(QCPHandle<QCPPlottable>(outside)), nullptr);
    QCOMPARE(spy.count(), 1);
}

void TestPlottableGroup::visibleWhenAnyMemberIsVisible()
{
    QCPGraph* a = mPlot->addGraph();
    QCPGraph* b = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(a));
    group->addMember(QCPHandle<QCPPlottable>(b));
    QVERIFY(group->visible());

    a->setVisible(false);
    QVERIFY(group->visible());

    b->setVisible(false);
    QVERIFY(!group->visible());

    group->setVisible(true);
    QVERIFY(a->visible());
    QVERIFY(b->visible());
}

void TestPlottableGroup::removedPlottableLeavesTheGroup()
{
    QCPGraph* a = mPlot->addGraph();
    QCPGraph* b = mPlot->addGraph();
    QCPGraph* c = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(a));
    group->addMember(QCPHandle<QCPPlottable>(b));
    group->addMember(QCPHandle<QCPPlottable>(c));

    mPlot->removePlottable(QCPHandle<QCPPlottable>(a));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QCOMPARE(qcp::pointers(group->members()), (QList<QCPPlottable*> { b, c }));
    QCOMPARE(mPlot->legend->itemCount(), 1);
}

void TestPlottableGroup::emptyGroupStaysWithoutARow()
{
    QCPGraph* a = mPlot->addGraph();
    QPointer<QCPPlottableGroup> group(mPlot->addPlottableGroup("g"));
    group->addMember(QCPHandle<QCPPlottable>(a));

    group->removeMember(QCPHandle<QCPPlottable>(a));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(group);
    QVERIFY(!groupRow());
    QCOMPARE(plottableRows(), 1); // a got its row back

    group->addMember(QCPHandle<QCPPlottable>(a));
    QVERIFY(groupRow());
    QCOMPARE(plottableRows(), 0);
}

void TestPlottableGroup::removingTheGroupGivesRowsBack()
{
    QCPGraph* a = mPlot->addGraph();
    QCPGraph* b = mPlot->addGraph();
    b->setWantsLegend(false);
    QCOMPARE(plottableRows(), 1);
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(a));
    group->addMember(QCPHandle<QCPPlottable>(b));

    mPlot->removePlottableGroup(QCPHandle<QCPPlottableGroup>(group));
    QVERIFY(!groupRow());
    QCOMPARE(plottableRows(), 1);
    QVERIFY(mPlot->legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(a)));
    QCOMPARE(a->group(), nullptr);
    QVERIFY(mPlot->plottableGroups().isEmpty());
}

void TestPlottableGroup::unwantedLegendStaysOutAfterTheGroup()
{
    QCPGraph* a = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(a));
    a->setWantsLegend(false);

    group->removeMember(QCPHandle<QCPPlottable>(a));
    QCOMPARE(plottableRows(), 0);

    a->setWantsLegend(true);
    QCOMPARE(plottableRows(), 1);
}

void TestPlottableGroup::multiGraphUnwantedLegendStaysOut()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    QCOMPARE(mPlot->legend->itemCount(), 1);

    mg->setWantsLegend(false);
    QCOMPARE(mPlot->legend->itemCount(), 0);
    {
        test_misuse::Scoped misuse;
        mg->addToLegend();
        QCOMPARE(test_misuse::calls.size(), size_t(1));
        QCOMPARE(mPlot->legend->itemCount(), 0);
    }

    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(mg));
    QCOMPARE(mPlot->legend->itemCount(), 1);
    group->removeMember(QCPHandle<QCPPlottable>(mg));
    QCOMPARE(mPlot->legend->itemCount(), 0);
}

void TestPlottableGroup::memberMovesToItsNewGroup()
{
    QCPGraph* a = mPlot->addGraph();
    QCPPlottableGroup* first = mPlot->addPlottableGroup("first");
    QCPPlottableGroup* second = mPlot->addPlottableGroup("second");
    first->addMember(QCPHandle<QCPPlottable>(a));

    second->addMember(QCPHandle<QCPPlottable>(a));
    QVERIFY(first->members().isEmpty());
    QCOMPARE(qcp::pointers(second->members()), QList<QCPPlottable*> { a });
    QCOMPARE(a->group(), second);
    QCOMPARE(mPlot->legend->itemCount(), 1);
}

void TestPlottableGroup::memberFromAnotherPlotIsRefused()
{
    QCustomPlot other;
    QCPGraph* foreign = other.addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");

    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    const auto restore = qScopeGuard([] { qcp::setMisuseHandler(nullptr); });

    group->addMember(QCPHandle<QCPPlottable>(foreign));
    group->addMember(nullptr);
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
    QCOMPARE(QString::fromStdString(test_misuse::calls[0].what),
             QStringLiteral("the plottable is in another plot"));
    QCOMPARE(QString::fromStdString(test_misuse::calls[1].what),
             QStringLiteral("no plottable given"));
    QVERIFY(group->members().isEmpty());
    QCOMPARE(foreign->group(), nullptr);
}

void TestPlottableGroup::hiddenGroupStaysDimmedAfterTextColorChange()
{
    QCPGraph* a = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(a));
    QCOMPARE(groupRow()->effectiveTextColor().alpha(), 255);

    group->setVisible(false);
    mPlot->legend->setTextColor(Qt::white);
    QVERIFY(groupRow()->effectiveTextColor().alpha() < 255);

    group->setVisible(true);
    QCOMPARE(groupRow()->effectiveTextColor(), QColor(Qt::white));
}

void TestPlottableGroup::rowRepaintsWhenMembersHide()
{
    // The row lives on the legend layer, not the members' layers: hiding a member must dirty
    // the legend too, or the row keeps its old (undimmed) look until something else repaints it.
    QCPGraph* graph = mPlot->addGraph();
    auto* multiGraph = mPlot->add<QCPGraph>().get();
    multiGraph->setDataSource(
        std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
            std::vector<double> { 1.0, 2.0 }, std::vector<std::vector<double>> { { 1.0, 2.0 } }));
    QCOMPARE(multiGraph->componentCount(), 1);
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(graph));
    group->addMember(QCPHandle<QCPPlottable>(multiGraph));
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    const auto buffer = mPlot->layer("legend")->mPaintBuffer.toStrongRef();
    QVERIFY(buffer);
    QVERIFY(!buffer->contentDirty());
    graph->setVisible(false);
    QVERIFY(buffer->contentDirty());

    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(!buffer->contentDirty());
    multiGraph->setComponentVisible(0, false);
    QVERIFY(buffer->contentDirty());
    QVERIFY(!group->visible());
}

void TestPlottableGroup::busyMemberShowsTheBusySymbol()
{
    QCPGraph* a = mPlot->addGraph();
    a->setBusyShowDelay(std::chrono::milliseconds { 10 });
    QCPPlottableGroup* group = mPlot->addPlottableGroup("Shue");
    group->addMember(QCPHandle<QCPPlottable>(a));
    QCOMPARE(groupRow()->rowText(), QStringLiteral("Shue"));

    a->setBusy(true);
    QTRY_VERIFY_WITH_TIMEOUT(a->visuallyBusy(), 2000);
    QVERIFY(groupRow()->rowText().endsWith(QStringLiteral(" Shue")));
    QVERIFY(groupRow()->rowText() != QStringLiteral("Shue"));
}

void TestPlottableGroup::deletingThePlotWithGroupsIsSafe()
{
    auto* plot = new QCustomPlot(nullptr);
    QCPPlottableGroup* group = plot->addPlottableGroup("g");
    group->addMember(plot->addGraph());
    group->addMember(QCPHandle<QCPPlottable>(plot->add<QCPGraph>().get()));
    QVERIFY(plot->addPlottableGroup("empty"));
    plot->replot(QCustomPlot::rpImmediateRefresh);
    delete plot;
}

void TestPlottableGroup::membersChangedSlotMayRemoveAgain()
{
    // removePlottable used to emit membersChanged before deleting: a slot removing the same
    // plottable (or another one) re-entered it and the plottable was deleted twice. The re-entry
    // now hands a dead handle, which reports once and changes nothing.
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCPGraph* a = mPlot->addGraph();
    QCPGraph* b = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(a));
    group->addMember(QCPHandle<QCPPlottable>(b));
    const QCPHandle<QCPGraph> watched(a);
    connect(group, &QCPPlottableGroup::membersChanged, this,
            [this, watched] { mPlot->removePlottable(watched); });

    mPlot->removePlottable(watched);
    // The re-entry finds the plottable retired rather than half-deleted: a removal of something
    // already on its way out is quiet, so nothing is reported and nothing changes.
    QCOMPARE(test_misuse::calls.size(), size_t(0));
    QCOMPARE(mPlot->plottableCount(), 1);
    QCOMPARE(qcp::pointers(group->members()), QList<QCPPlottable*> { b });
    qcp::setMisuseHandler(nullptr);
}

void TestPlottableGroup::visibilitySlotMayRemoveALaterMember()
{
    QCPGraph* a = mPlot->addGraph();
    QCPGraph* b = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(a));
    group->addMember(QCPHandle<QCPPlottable>(b));
    connect(a, &QCPLayerable::visibleChanged, this,
            [this, b] { mPlot->removePlottable(QCPHandle<QCPPlottable>(b)); });

    group->setVisible(false); // must not touch the deleted b
    QCOMPARE(qcp::pointers(group->members()), QList<QCPPlottable*> { a });
}

void TestPlottableGroup::moveSurvivesASlotRemovingTheMember()
{
    QCPGraph* a = mPlot->addGraph();
    QCPPlottableGroup* first = mPlot->addPlottableGroup("first");
    QCPPlottableGroup* second = mPlot->addPlottableGroup("second");
    first->addMember(QCPHandle<QCPPlottable>(a));
    connect(first, &QCPPlottableGroup::membersChanged, this,
            [this, a] { mPlot->removePlottable(QCPHandle<QCPPlottable>(a)); });

    second->addMember(QCPHandle<QCPPlottable>(a));
    QCOMPARE(mPlot->plottableCount(), 0);
    QVERIFY(first->members().isEmpty());
    QVERIFY(second->members().isEmpty());
}

void TestPlottableGroup::leavingDoesNotAddARowNeverThere()
{
    mPlot->setAutoAddPlottableToLegend(false);
    QCPGraph* a = mPlot->addGraph();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(a));
    mPlot->removePlottableGroup(QCPHandle<QCPPlottableGroup>(group));
    QCOMPARE(mPlot->legend->itemCount(), 0);
}

void TestPlottableGroup::wantedWhileGroupedGetsARowOnLeaving()
{
    QCPGraph* a = mPlot->addGraph();
    a->setWantsLegend(false);
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(a));
    a->setWantsLegend(true);
    QCOMPARE(plottableRows(), 0); // still grouped: the group's row stands for it
    group->removeMember(QCPHandle<QCPPlottable>(a));
    QCOMPARE(plottableRows(), 1);
}

void TestPlottableGroup::showingRestoresHiddenComponents()
{
    auto* mg = mPlot->add<QCPGraph>().get();
    mg->setDataSource(
        std::make_shared<QCPSoADataSource<std::vector<double>, std::vector<double>>>(
            std::vector<double> { 1.0, 2.0 },
            std::vector<std::vector<double>> { { 1.0, 2.0 }, { 3.0, 4.0 } }));
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(mg));
    mg->setComponentVisible(0, false);
    mg->setComponentVisible(1, false);
    QVERIFY(!group->visible());

    group->setVisible(true);
    QVERIFY(group->visible());
    QVERIFY(mg->component(0).visible && mg->component(1).visible);
}

void TestPlottableGroup::intervalsCanBeGrouped()
{
    auto layout = mPlot->add<QCPLaneLayout>();
    auto* intervals = mPlot->add<QCPIntervals>(layout).get();
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(intervals));
    QCOMPARE(mPlot->legend->itemCount(), 1);
    QVERIFY(groupRow());
    {
        test_misuse::Scoped misuse;
        intervals->addToLegend();
        QCOMPARE(test_misuse::calls.size(), size_t(1));
        QCOMPARE(mPlot->legend->itemCount(), 1);
    }
    group->removeMember(QCPHandle<QCPPlottable>(intervals));
    QCOMPARE(mPlot->legend->itemCount(), 1);
    QVERIFY(!groupRow());
}

void TestPlottableGroup::clearPlottablesEmptiesGroups()
{
    QPointer<QCPPlottableGroup> group(mPlot->addPlottableGroup("g"));
    group->addMember(mPlot->addGraph());
    group->addMember(mPlot->addGraph());
    QVERIFY(mPlot->clearPlottables());
    mPlot->replot(QCustomPlot::rpImmediateRefresh);
    QVERIFY(group);
    QVERIFY(group->members().isEmpty());
    QCOMPARE(mPlot->legend->itemCount(), 0);
}

void TestPlottableGroup::foreignGroupIsNotRemoved()
{
    QCustomPlot other;
    QPointer<QCPPlottableGroup> foreign(other.addPlottableGroup("f"));
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    const auto restore = qScopeGuard([] { qcp::setMisuseHandler(nullptr); });

    mPlot->removePlottableGroup(QCPHandle<QCPPlottableGroup>(foreign.data()));

    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY(foreign);
}

void TestPlottableGroup::iconIsTheFirstVisibleMembers()
{
    // A graph draws its legend icon per component: each has one column of data.
    QCPGraph* hidden = mPlot->addGraph();
    hidden->setData({ 0, 1 }, { 0, 1 });
    hidden->setPen(QPen(Qt::red, 6));
    QCPGraph* shown = mPlot->addGraph();
    shown->setData({ 0, 1 }, { 0, 1 });
    shown->setPen(QPen(Qt::blue, 6));
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(hidden));
    group->addMember(QCPHandle<QCPPlottable>(shown));
    hidden->setVisible(false);

    mPlot->resize(400, 300);
    const QImage img = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const QSize iconSize = mPlot->legend->iconSize();
    const QPoint iconCentre
        = groupRow()->rect().topLeft() + QPoint(iconSize.width() / 2, iconSize.height() / 2);
    QCOMPARE(img.pixelColor(iconCentre), QColor(Qt::blue));
}

void TestPlottableGroup::anEmptyGraphsIconIsItsPen()
{
    // 2.x drew an empty graph's pen line in the legend; data arrives later.
    QCPGraph* empty = mPlot->addGraph();
    empty->setPen(QPen(Qt::blue, 6));
    QCPPlottableGroup* group = mPlot->addPlottableGroup("g");
    group->addMember(QCPHandle<QCPPlottable>(empty));

    mPlot->resize(400, 300);
    const QImage img = mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    const QSize iconSize = mPlot->legend->iconSize();
    const QPoint iconCentre
        = groupRow()->rect().topLeft() + QPoint(iconSize.width() / 2, iconSize.height() / 2);
    QCOMPARE(img.pixelColor(iconCentre), QColor(Qt::blue));
}

// The two icons recorded as a bounding rect plus a painter callback (m5d D-1): a group row shows
// the same pixels as the plottable's own row.
void TestPlottableGroup::financialAndErrorBarIconsShowInTheGroupRow()
{
    const QList<std::function<QCPPlottable*(QCustomPlot&)>> makers {
        [](QCustomPlot& plot) -> QCPPlottable*
        {
            auto* financial = plot.add<QCPFinancial>().get();
            financial->setChartStyle(QCPFinancial::csOhlc);
            financial->setPen(QPen(Qt::darkGreen, 2));
            return financial;
        },
        [](QCustomPlot& plot) -> QCPPlottable*
        {
            auto* bars = plot.add<QCPErrorBars>().get();
            bars->setPen(QPen(Qt::darkRed, 2));
            return bars;
        },
    };
    for (const auto& make : makers)
    {
        QCustomPlot plot;
        plot.legend->setVisible(true);
        QCPPlottable* plottable = make(plot);
        plottable->setName("member");
        const QSize iconSize = plot.legend->iconSize();
        const auto iconAt = [&](const QCPLayoutElement* row)
        {
            const QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage(); // lays the legend out first
            return image.copy(QRect(row->rect().topLeft(), iconSize));
        };
        const QImage own
            = iconAt(plot.legend->itemWithPlottable(QCPHandle<QCPPlottable>(plottable)));

        QCPPlottableGroup* group = plot.addPlottableGroup("member");
        group->addMember(QCPHandle<QCPPlottable>(plottable));
        QCPPlottableGroupLegendItem* row = nullptr;
        for (int i = 0; i < plot.legend->itemCount(); ++i)
            if (auto* candidate = qobject_cast<QCPPlottableGroupLegendItem*>(plot.legend->item(i)))
                row = candidate;
        QVERIFY(row);
        const QImage grouped = iconAt(row);
        QVERIFY2(grouped == own, qPrintable(plottable->metaObject()->className()));
        bool drawn = false;
        for (int y = 0; y < own.height() && !drawn; ++y)
            for (int x = 0; x < own.width() && !drawn; ++x)
                drawn = own.pixelColor(x, y) != QColor(Qt::white);
        QVERIFY2(drawn, "the icon is blank");
    }
}
