#include "test-handle.h"
#include "expect-debug.h"
#include "retire-helper.h"
#include "misuse-recorder.h"
#include <QDebug>
#include <QFile>
#include <QProcess>
#include <QSet>
#include <QTemporaryDir>
#include <functional>
#include <memory>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

class TestHandleFwd;
QCPHandle<TestHandleFwd> forwardDeclaredHandle();

class TestHandleFwd : public QObject
{
};

QCPHandle<TestHandleFwd> forwardDeclaredHandle()
{
    return { };
}

namespace
{
int gMisuses = 0;

void record(const char*, const char*)
{
    ++gMisuses;
}

std::vector<std::string> gWhat;
std::vector<std::string> gWhere;

void recordWhat(const char* where, const char* what)
{
    gWhere.push_back(where);
    gWhat.emplace_back(what);
    ++gMisuses;
}

QString lastWhere()
{
    return gWhere.empty() ? QString() : QString::fromStdString(gWhere.back());
}

QString lastWhat()
{
    return gWhat.empty() ? QString() : QString::fromStdString(gWhat.back());
}

int gDebugMessages = 0;

void countDebug(QtMsgType, const QMessageLogContext&, const QString&)
{
    ++gDebugMessages;
}

// A handle is not implicitly built from a raw pointer: making one stays a deliberate act. The
// gcc/clang-friendly way to ask is a requires-expression on a by-value parameter.
template <typename T>
void takesAHandle(QCPHandle<T>);

template <typename T>
concept RawPointerMakesAHandle = requires(T* raw) { takesAHandle<T>(raw); };

// The other direction: a handle does not convert to a QPointer either (`QPointer<T> p = h;`).
template <typename P>
void takesAValue(P);

template <typename P, typename H>
concept CopyInitialisesFromHandle = requires(H h) { takesAValue<P>(h); };

enum class OverloadPicked
{
    none,
    pointer,
    object
};
OverloadPicked gPicked = OverloadPicked::none;

void pickOverload(QCPAxis*)
{
    gPicked = OverloadPicked::pointer;
}

[[maybe_unused]] void pickOverload(QObject*)
{
    gPicked = OverloadPicked::object;
}

template <typename H>
concept CallableWithTheOverloadSet = requires(H h) { pickOverload(h); };

// The library's own plumbing: a user's code must not be able to name it. The arguments are
// dependent, so a name that is not there is a substitution failure rather than an error.
template <typename Axis>
concept PublicSystemOfAxes = requires(Axis* key, Axis* value) { qcpSystemOfAxes(key, value); };

template <typename Area>
concept PublicSystemToAddTo = requires(Area& area) { area.systemToAddTo(); };

template <typename Plottable>
concept PublicDependentLayersRaw
    = requires(Plottable& plottable) { plottable.dependentLayersRaw(); };

// A pointer no longer reaches the plot's ownership functions: each of these takes a handle. The
// arguments are dependent, so a spelling that is gone is a substitution failure, not an error.
template <typename Plot>
constexpr bool aPlotTakesNoRawOwnershipArgument()
{
    return !requires(Plot& plot, QCPTheme* theme) { plot.setTheme(theme); }
    && !requires(Plot& plot, QCPSelectionRect* rect) { plot.setSelectionRect(rect); }
    && !requires(Plot& plot, QCPPlottable* plottable) { plot.removePlottable(plottable); }
    && !requires(Plot& plot, QCPPlottableGroup* group) { plot.removePlottableGroup(group); }
    && !requires(Plot& plot, QCPGraph* graph) { plot.removeGraph(graph); }
    && !requires(Plot& plot, QCPItem* item) { plot.removeItem(item); }
    && !requires(const Plot& plot, QCPPlottable* plottable) { plot.hasPlottable(plottable); }
    && !requires(const Plot& plot, QCPItem* item) { plot.hasItem(item); }
    && !requires(Plot& plot, QCPLayer* layer) { plot.setCurrentLayer(layer); }
    && !requires(Plot& plot, QCPLayer* layer) { plot.removeLayer(layer); }
    && !requires(Plot& plot, QCPLayer* layer, QCPLayer* other) { plot.moveLayer(layer, other); }
    && !requires(Plot& plot, QCPLayer* layer) { plot.addLayer(QStringLiteral("x"), layer); }
    && !requires(Plot& plot, QCPAxis* axis) { plot.addGraph(axis, axis); };
}

// The GPU layers, the frame counters and what a recording holds are the library's own business: they
// are reached through internals.h, which qcustomplot.h does not include.
template <typename Plot>
constexpr bool aPlotKeepsItsInsides()
{
    return !requires(Plot& plot, QCPLayer* layer) { plot.plottableRhiLayer(layer); }
    && !requires(Plot& plot, QCPLayer* layer) { plot.scatterRhiLayer(layer); }
    && !requires(Plot& plot, QCPLayer* layer) { plot.gpuContentBefore(layer); }
    && !requires(Plot& plot, QCPAxis* axis) { plot.gridLayerDraws(axis); }
    && !requires(Plot& plot) { plot.gridRhiLayer(); }
    && !requires(Plot& plot) { plot.gridRhiLayerIfExists(); }
    && !requires(Plot& plot) { plot.viewEpoch(); } && !requires(Plot& plot) { plot.itemsEpoch(); }
    && !requires(Plot& plot) { plot.frameEpoch(); };
}

template <typename Core>
constexpr bool aRecordingKeepsItsInsides()
{
    return !requires(const Core& core) { core.recordedList(); }
    && !requires(const Core& core) { core.iconRecordedList(); }
    && !requires(const Core& core) { core.recordedCommandCount(); }
    && !requires(const Core& core) { core.recordedPolylinePointCount(); }
    && !requires(const Core& core) { core.recordedPolylineNaNs(); }
    && !requires(const Core& core) { core.resolveRemapCount(); }
    && !requires(const Core& core) { core.rasterCount(); };
}

template <typename Axis>
concept CountsItsFits = requires(const Axis& axis) { axis.fitCount(); };

static_assert(aPlotKeepsItsInsides<QCustomPlot>());
static_assert(aRecordingKeepsItsInsides<QCPDrawnCore>());
static_assert(!CountsItsFits<QCPAxis> && !CountsItsFits<QCPPolarAxisRadial>);

// The plottable's wiring takes handles as well: the axes, the system, a dependent, the scheduler
// and the legend.
template <typename Plottable>
constexpr bool aPlottableTakesNoRawWiringArgument()
{
    return !requires(Plottable& plottable, QCPAxis* axis) { plottable.setKeyAxis(axis); }
    && !requires(Plottable& plottable, QCPAxis* axis) { plottable.setValueAxis(axis); }
    && !requires(Plottable& plottable, QCPCoordinateSystem* system) { plottable.setSystem(system); }
    && !requires(Plottable& plottable, QCPLayerable* dependent) {
           plottable.addDependent(dependent);
       } && !requires(Plottable& plottable, QCPLayerable* dependent) {
           plottable.removeDependent(dependent);
       } && !requires(Plottable& plottable, QCPLegend* legend) {
           plottable.addToLegend(legend);
       } && !requires(const Plottable& plottable, QCPLegend* legend) {
           plottable.removeFromLegend(legend);
       };
}

// The scheduler is a wiring hook the plot calls: public on the base, protected on the subclasses.
template <typename Plottable>
constexpr bool aPlottableTakesNoRawSchedulerArgument()
{
    return !requires(Plottable& plottable, QCPPipelineScheduler* scheduler) {
        plottable.setPipelineScheduler(scheduler);
    };
}

// An axis rect's drag and zoom axes, and the axis it removes, take handles.
template <typename Rect>
constexpr bool anAxisRectTakesNoRawInteractionArgument()
{
    return !requires(Rect& rect, QCPAxis* axis) { rect.setRangeDragAxes(axis, axis); }
    && !requires(Rect& rect, QList<QCPAxis*> axes) { rect.setRangeDragAxes(axes); }
    && !requires(Rect& rect, QList<QCPAxis*> axes) { rect.setRangeDragAxes(axes, axes); }
    && !requires(Rect& rect, QCPAxis* axis) { rect.setRangeZoomAxes(axis, axis); }
    && !requires(Rect& rect, QList<QCPAxis*> axes) { rect.setRangeZoomAxes(axes); }
    && !requires(Rect& rect, QList<QCPAxis*> axes) { rect.setRangeZoomAxes(axes, axes); }
    && !requires(Rect& rect, QCPAxis* axis) { rect.removeAxis(axis); };
}

// Placing a plottable by axis rect or by axis pair takes handles, in the ops behind the fluent
// handle and in the free functions below it.
template <typename Ops>
constexpr bool aPlottableOpsTakesNoRawPlacementArgument()
{
    return !requires(Ops ops, QCPAxisRect* rect) { ops.setAxisRect(rect); }
    && !requires(Ops ops, QCPAxis* key, QCPAxis* value) { ops.setAxes(key, value); };
}

// An axis link names its source through a handle, and so does the ratio it keeps to another axis.
template <typename Axis>
constexpr bool anAxisTakesNoRawLinkArgument()
{
    return !requires(Axis& axis, QCPAxisBase* source) { axis.linkTo(source); }
    && !requires(Axis& axis, const Axis* other) { axis.setScaleRatio(other); };
}

template <typename Ops>
constexpr bool axisOpsTakeNoRawLinkArgument()
{
    return !requires(Ops ops, QCPAxis* source) { ops.linkTo(source); };
}

template <typename Plottable>
constexpr bool theFreePlacementOpsTakeNoRawArgument()
{
    return !std::is_invocable_v<decltype(qcp::ops::setAxisRect), Plottable&, QCPAxisRect*>
        && !std::is_invocable_v<void (*)(Plottable&, const QCPHandle<QCPAxis>&,
                                         const QCPHandle<QCPAxis>&),
                                Plottable&, QCPAxis*, QCPAxis*>;
}

// A position names its frame, its area and its axis pair through handles, in the position itself
// and in the fluent setter behind its part handle.
template <typename Position>
constexpr bool aPositionTakesNoRawPlacementArgument()
{
    return !requires(Position& position, QCPAxis* key, QCPAxis* value) {
        position.setAxes(key, value);
    } && !requires(Position& position, QCPAxisRect* rect) { position.setAxisRect(rect); }
    && !requires(Position& position, QCPCoordinateSystem* system) { position.setSystem(system); }
    && !requires(Position& position, QCPArea* area) { position.setArea(area); };
}

template <typename Ops>
constexpr bool positionOpsTakeNoRawPlacementArgument()
{
    return !requires(Ops ops, QCPAxis* key, QCPAxis* value) { ops.setAxes(key, value); }
    && !requires(Ops ops, QCPAxisRect* rect) { ops.setAxisRect(rect); }
    && !requires(Ops ops, QCPCoordinateSystem* system) { ops.setSystem(system); }
    && !requires(Ops ops, QCPArea* area) { ops.setArea(area); };
}

// An item's clip names its rect and its area through handles.
template <typename Item>
constexpr bool anItemTakesNoRawClipArgument()
{
    return !requires(Item& item, QCPAxisRect* rect) { item.setClipAxisRect(rect); }
    && !requires(Item& item, QCPArea* area) { item.setClipArea(area); };
}

// The tracer follows its graph through a handle only: the raw twin is gone.
template <typename Tracer>
constexpr bool aTracerTakesNoRawGraphArgument()
{
    return !requires(Tracer& tracer, QCPGraph* graph) { tracer.follow(graph); };
}

// An alignment group names its members through handles, and the two hooks the layout calls on it
// (marginFor, edgeMoved) are its own business.
template <typename Element>
constexpr bool aGroupCreationTakesNoRawMemberList()
{
    return !requires(Element* element) { QCPAlignmentGroup::create({ element }); };
}

template <typename Group, typename Element>
constexpr bool anAlignmentGroupTakesNoRawMember()
{
    return !requires(Group& group, Element* element) {
        group.add(element);
        group.remove(element);
    } && aGroupCreationTakesNoRawMemberList<Element>()
        && !requires(Group& group, Element* element) {
               group.marginFor(element, QCP::msLeft);
               group.edgeMoved(element);
           };
}

// Bars name the bar they stack on, and the group they belong to, through handles; the group names
// its members through handles too.
template <typename Bars>
constexpr bool aBarsPlottableTakesNoRawBarsArgument()
{
    return !requires(Bars& bars, QCPBars* other, QCPBarsGroup* group) {
        bars.moveBelow(other);
        bars.moveAbove(other);
        bars.setBarsGroup(group);
    };
}

template <typename Group>
constexpr bool aBarsGroupTakesNoRawBarsArgument()
{
    return !requires(Group& group, QCPBars* bars) {
        group.append(bars);
        group.insert(0, bars);
        group.remove(bars);
        group.contains(bars);
    };
}

// The locator names its plottable through a handle, both to hold it and to ask about one key.
template <typename Locator>
constexpr bool aLocatorTakesNoRawPlottable()
{
    return !requires(Locator& locator, QCPPlottable* plottable) { locator.setPlottable(plottable); }
    && !requires(Locator& locator, QCPPlottable* plottable) {
           locator.locateAtKey(plottable, 1.0);
       };
}

// A layout gives an element a place by taking it over, and finds it again by handle.
template <typename Layout>
constexpr bool aLayoutTakesNoRawElement()
{
    return !requires(Layout& layout, QCPLayoutElement* element) { layout.remove(element); };
}

template <typename Grid>
constexpr bool aGridTakesNoRawElement()
{
    return !requires(Grid& grid, QCPLayoutElement* element) {
        grid.addElement(element);
        grid.addElement(0, 0, element);
    };
}

template <typename Inset>
constexpr bool anInsetTakesNoRawElement()
{
    return !requires(Inset& inset, QCPLayoutElement* element) {
        inset.addElement(element, Qt::AlignRight);
        inset.addElement(element, QRectF());
    };
}
} // namespace

static_assert(!RawPointerMakesAHandle<QCPAxis>);
static_assert(!RawPointerMakesAHandle<QCPGraph>);
static_assert(!CopyInitialisesFromHandle<QPointer<QCPAxis>, QCPHandle<QCPAxis>>);
static_assert(std::is_convertible_v<QCPHandle<QCPAxis>, QCPAxis*>);
static_assert(!std::is_convertible_v<QCPHandle<QCPAxis>, QPointer<QCPAxis>>);
static_assert(std::is_constructible_v<QPointer<QCPAxis>, QCPHandle<QCPAxis>>);
static_assert(std::is_constructible_v<bool, QCPHandle<QCPAxis>>);
static_assert(CallableWithTheOverloadSet<QCPHandle<QCPAxis>>);
static_assert(std::is_convertible_v<QCPHandle<QCPGraph>, QCPHandle<QCPPlottable>>);
// Assignments: a derived handle assigns to a base one, and nullptr copy-initialises a handle
// (Opus I1, opencode I-2, Opus M-1, M-2). `h = 0` and `h = {}` are pinned in the body below.
static_assert(std::is_assignable_v<QCPHandle<QCPPlottable>&, QCPHandle<QCPGraph>>);
static_assert(std::is_convertible_v<std::nullptr_t, QCPHandle<QCPAxis>>);
static_assert(!std::is_assignable_v<QCPHandle<QCPGraph>&, QCPHandle<QCPPlottable>>);
// A getter of one object, or of a list of one kind, hands out fluent handles; allAxes() mixes
// kinds.
static_assert(
    std::is_same_v<decltype(std::declval<QCPAxisRect&>().axes()), QList<qcp::HandleFor<QCPAxis>>>);
static_assert(std::is_same_v<decltype(std::declval<QCPAxisRect&>().axes(QCPAxis::atLeft)),
                             QList<qcp::HandleFor<QCPAxis>>>);
static_assert(std::is_same_v<decltype(std::declval<QCPAxisRect&>().addAxis(QCPAxis::atLeft)),
                             qcp::HandleFor<QCPAxis>>);
static_assert(std::is_same_v<decltype(std::declval<QCPAxisRect&>().addAxes(QCPAxis::atLeft)),
                             QList<qcp::HandleFor<QCPAxis>>>);
static_assert(std::is_same_v<decltype(std::declval<QCPAxisRect&>().allAxes()),
                             QList<QCPHandle<QCPAxisBase>>>);
static_assert(
    std::is_same_v<decltype(std::declval<QCustomPlot&>().axisRect()), qcp::HandleFor<QCPAxisRect>>);
static_assert(std::is_same_v<decltype(std::declval<QCustomPlot&>().axisRect(0, 0)),
                             qcp::HandleFor<QCPAxisRect>>);

void TestHandle::init()
{
    gMisuses = 0;
    gPicked = OverloadPicked::none;
    gWhat.clear();
    gWhere.clear();
    qcp::setMisuseHandler(recordWhat);
}

void TestHandle::cleanup()
{
    qcp::setMisuseHandler(nullptr);
}

void TestHandle::handleTestsFalseAfterDelete()
{
    QCustomPlot plot;
    QCPHandle<QCPGraph> h(plot.addGraph());
    auto copy = h;
    QVERIFY(h);
    QVERIFY(copy);
    delete h.get();
    QVERIFY(!h);
    QVERIFY(!copy);
    QVERIFY(h.get() == nullptr);
}

void TestHandle::handleOutlivesPlot()
{
    auto plot = std::make_unique<QCustomPlot>();
    QCPHandle<QCPGraph> h(plot->addGraph());
    std::function<bool()> alive = [h] { return static_cast<bool>(h); };
    QVERIFY(alive());
    plot.reset();
    QVERIFY(!alive());
}

void TestHandle::aHandleConnectsLikeTheObject()
{
    QCustomPlot plot;
    QCPHandle<QCPAxis> axis(plot.axisRect()->axis(QCPAxis::atBottom));
    int fired = 0;
    QCPRange seen;
    const auto connection = QObject::connect(axis, &QCPAxis::rangeChanged, &plot,
                                             [&fired, &seen](const QCPRange& range)
                                             {
                                                 ++fired;
                                                 seen = range;
                                             });
    QVERIFY(connection);
    axis->setRange(1.0, 5.0);
    QCOMPARE(fired, 1);
    QCOMPARE(seen.lower, 1.0);
    QCOMPARE(seen.upper, 5.0);
}

void TestHandle::connectingADeadHandleWarns()
{
    // QObject::connect on a null sender: Qt's warning, and an invalid connection (K10).
    QCustomPlot plot;
    QCPHandle<QCPAxis> dead;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid nullptr parameter"));
    QVERIFY(!QObject::connect(dead, &QCPAxis::rangeChanged, &plot, [](const QCPRange&) { }));

    auto extra = plot.axisRect()->addAxis(QCPAxis::atRight);
    QVERIFY(extra);
    extra.remove();
    QVERIFY(!extra);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("invalid nullptr parameter"));
    QVERIFY(!QObject::connect(extra, &QCPAxis::rangeChanged, &plot, [](const QCPRange&) { }));
}

void TestHandle::aHandleConvertsToItsPointer()
{
    QCustomPlot plot;
    QCPHandle<QCPGraph> handle(plot.addGraph());
    QCPGraph* raw = handle; // implicit, like QPointer
    QCOMPARE(raw, handle.get());
    QVERIFY(static_cast<QCPGraph*>(handle) == raw);

    delete raw;
    QVERIFY(static_cast<QCPGraph*>(handle) == nullptr);
    QVERIFY(!handle);

    QCOMPARE(gMisuses, 0);
}

namespace
{
template <typename H>
concept PointerArithmetic = requires(H h) { h + 1; } || requires(H h) { h - 1; }
    || requires(H a, H b) { a - b; } || requires(H h) { h++; };

template <typename H>
concept OrdersLikeAPointer = requires(H a, H b) { a < b; } || requires(H a, H b) { a >= b; };

template <typename H>
concept IndexesLikeAPointer = requires(H h) { h[0]; };

template <typename H>
constexpr bool isNoBarePointer
    = !PointerArithmetic<H> && !OrdersLikeAPointer<H> && !IndexesLikeAPointer<H>;

static_assert(isNoBarePointer<QCPHandle<QCPGraph>> && isNoBarePointer<qcp::HandleFor<QCPGraph>>);
static_assert(isNoBarePointer<QCPHandle<QCustomPlot>>);
static_assert(isNoBarePointer<QCPItemPositionOps> && isNoBarePointer<QCPItemAnchorOps>);

// GCC refuses `delete h` as well, but with an error that a requires-expression does not catch.
#ifdef __clang__
template <typename H>
concept Deletes = requires(H h) { delete h; } || requires(H h) { delete[] h; };

static_assert(!Deletes<QCPHandle<QCPGraph>> && !Deletes<qcp::HandleFor<QCPGraph>>);
static_assert(!Deletes<QCPItemPositionOps> && !Deletes<QCPItemAnchorOps>);
#endif

template <typename H>
void usesAHandleLikeItsPointer(const H& handle, const H& same, QCPGraph* raw)
{
    const QCPGraph* const constRaw = raw;
    QPointer<QCPGraph> guarded(handle);
    QCPPlottable* base = handle;
    QCOMPARE(guarded.data(), raw);
    QCOMPARE(base, raw);
    QCOMPARE(qobject_cast<QCPGraph*>(handle), raw);
    QCOMPARE(static_cast<QObject*>(handle), raw);
    QCOMPARE(&*handle, raw);

    QVERIFY(handle == raw && raw == handle && handle == constRaw && handle == same);
    QVERIFY(handle != nullptr && nullptr != handle && !(handle != raw));
    QVERIFY(handle ? true : false);
    QVERIFY(!!handle);
    QVERIFY(handle && same);

    QString printed;
    QDebug(&printed) << handle;
    QVERIFY(printed.startsWith(QStringLiteral("QCPHandle(")));

    int renamed = 0;
    const QMetaObject::Connection link
        = QObject::connect(handle, &QCPPlottable::nameChanged, handle, [&] { ++renamed; });
    handle->setName(handle->name() + QStringLiteral("x"));
    QCOMPARE(renamed, 1);
    QVERIFY(QObject::disconnect(link));
}
}

void TestHandle::aHandleIsUsedLikeItsPointerButNotDeletedLikeOne()
{
    QCustomPlot plot;
    const auto graph = plot.addGraph();
    usesAHandleLikeItsPointer(graph, graph, graph.get());
    const QCPHandle<QCPGraph> plain = graph;
    usesAHandleLikeItsPointer(plain, plain, graph.get());
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aDerivedHandleConvertsToABaseHandle()
{
    QCustomPlot plot;
    QCPHandle<QCPGraph> graph(plot.addGraph());
    QCPHandle<QCPPlottable> base = graph; // implicit converting constructor
    QVERIFY(base);
    QCOMPARE(base.get(), static_cast<QCPPlottable*>(graph.get()));

    const QCPHandle<QCPGraph>& cref = graph;
    QCPHandle<QCPPlottable> direct(cref);
    QVERIFY(direct);

    base.remove();
    runDeferredDeletes(); // the graph leaves at once and is freed after the removal
    QVERIFY(!base);
    QVERIFY(!graph);
    QVERIFY(!direct);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::handlesHashAndCompare()
{
    QCustomPlot plot;
    auto first = plot.axisRect()->addAxis(QCPAxis::atLeft);
    auto second = plot.axisRect()->addAxis(QCPAxis::atLeft);
    QVERIFY(first);
    QVERIFY(second);

    QCPHandle<QCPAxis> a(first.get());
    QCPHandle<QCPAxis> aCopy(first.get());
    QCPHandle<QCPAxis> b(second.get());
    QVERIFY(a == aCopy);
    QVERIFY(a != b);
    QCOMPARE(qHash(a), qHash(aCopy));

    QSet<QCPHandle<QCPAxis>> set;
    set.insert(a);
    set.insert(aCopy);
    set.insert(b);
    QCOMPARE(set.size(), 2);
    QVERIFY(set.contains(a));
    QVERIFY(!set.contains(QCPHandle<QCPAxis>()));

    std::unordered_set<QCPHandle<QCPAxis>> unordered;
    unordered.insert(a);
    unordered.insert(aCopy);
    unordered.insert(b);
    QCOMPARE(unordered.size(), std::size_t(2));
    QCOMPARE(unordered.count(a), std::size_t(1));
}

void TestHandle::aHandlePrintsToQDebug()
{
    QCustomPlot plot;
    QCPHandle<QCPAxis> axis(plot.axisRect()->axis(QCPAxis::atBottom));
    QString alive;
    QDebug(&alive) << axis;
    QVERIFY(alive.contains(QStringLiteral("QCPHandle")));
    QVERIFY(alive.contains(QString::number(reinterpret_cast<quintptr>(axis.get()), 16)));

    QCPHandle<QCPAxis> dead;
    QString text;
    QDebug(&text) << dead;
    QVERIFY(text.contains(QStringLiteral("QCPHandle")));
}

void TestHandle::ifOnAHandleIsNotAmbiguous()
{
    QCustomPlot plot;
    QCPHandle<QCPAxis> alive(plot.axisRect()->axis(QCPAxis::atBottom));
    if (alive)
    {
    }
    else
    {
        QFAIL("an alive handle does not test true in an if");
    }
    bool direct { alive };
    QVERIFY(direct);
    QVERIFY(static_cast<bool>(alive));

    QCPHandle<QCPAxis> dead;
    if (dead)
        QFAIL("a dead handle tests true in an if");
    bool deadDirect { dead };
    QVERIFY(!deadDirect);
}

void TestHandle::aRawPointerDoesNotMakeAHandleImplicitly()
{
    // The compile checks above are the test; the explicit constructor is deliberate.
    static_assert(std::is_constructible_v<QCPHandle<QCPAxis>, QCPAxis*>);
    static_assert(!std::is_convertible_v<QCPAxis*, QCPHandle<QCPAxis>>);
    QVERIFY(true);
}

void TestHandle::aHandleTakesPartInTheAmbiguityMatrix()
{
    QCustomPlot plot;
    QCPAxis* raw = plot.axisRect()->axis(QCPAxis::atBottom);
    QCPHandle<QCPAxis> handle(raw);

    QVERIFY(handle == raw);
    QVERIFY(raw == handle);
    QVERIFY(!(handle == nullptr));
    QVERIFY(handle != nullptr);
    QVERIFY(!(handle != raw));

    // A base handle against a const subclass pointer (`area() == this` in a const method): MSVC
    // found no operator for it before the handle had its own.
    const QCPHandle<QCPArea> area = plot.axisRect();
    const QCPAxisRect* rect = plot.axisRect();
    QVERIFY(area == rect);
    QVERIFY(rect == area);
    QVERIFY(!(area != rect));
    QVERIFY(!(area == static_cast<const QCPAxisRect*>(nullptr)));

    QCPHandle<QCPAxis> dead;
    QCOMPARE(handle ? 1 : 2, 1);
    QCOMPARE(dead ? 1 : 2, 2);

    gPicked = OverloadPicked::none;
    pickOverload(handle);
    QCOMPARE(gPicked, OverloadPicked::pointer);

    QCPHandle<QCPPlottable> plottable(plot.addGraph());
    QVERIFY(qobject_cast<QCPGraph*>(plottable));
    QVERIFY(!qobject_cast<QCPCurve*>(plottable));
    QVERIFY(!qobject_cast<QCPGraph*>(QCPHandle<QCPPlottable>()));

    {
        QSignalBlocker blocker(handle);
        QVERIFY(handle);
    }

    // Direct initialisation goes through QPointer(T*); copy-initialisation would need two
    // user-defined conversions and does not compile (checked above).
    QPointer<QCPAxis> tracked(handle);
    QCOMPARE(tracked.data(), raw);

    QCPHandle<QCPAxis> assigned;
    assigned = raw;
    QCOMPARE(assigned.get(), raw);
    assigned = nullptr;
    QVERIFY(!assigned);

    QCPHandle<QCPPlottable> baseAssigned;
    QCPGraph* graph = plot.addGraph();
    baseAssigned = graph;
    QCOMPARE(baseAssigned.get(), static_cast<QCPPlottable*>(graph));

    // A derived handle assigns to a base one, and a creator's handle assigns where a base handle is
    // expected (Opus I1).
    QCPHandle<QCPGraph> derived(graph);
    baseAssigned = derived;
    QCOMPARE(baseAssigned.get(), static_cast<QCPPlottable*>(graph));
    baseAssigned = plot.add<QCPBars>();
    QVERIFY(baseAssigned);

    // The zero, braced-empty and nullptr spellings all clear a handle (opencode I-2, Opus M-1,
    // M-2).
    assigned = 0;
    QVERIFY(!assigned);
    assigned = raw;
    QVERIFY(assigned);
    assigned = { };
    QVERIFY(!assigned);
    QCPHandle<QCPAxis> nullInitialised = nullptr;
    QVERIFY(!nullInitialised);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::pointerListHelper()
{
    QCustomPlot plot;
    auto first = plot.axisRect()->addAxis(QCPAxis::atLeft);
    auto second = plot.axisRect()->addAxis(QCPAxis::atLeft);
    QVERIFY(first);
    QVERIFY(second);

    const QList<QCPHandle<QCPAxis>> handles { first, second };
    const QList<QCPAxis*> raw = qcp::pointers(handles);
    QCOMPARE(raw.size(), 2);
    QCOMPARE(raw.at(0), first.get());
    QCOMPARE(raw.at(1), second.get());

    QCPHandle<QCPAxis> dead;
    const QList<QCPAxis*> withDead = qcp::pointers(QList<QCPHandle<QCPAxis>> { dead });
    QCOMPARE(withDead.size(), 1);
    QCOMPARE(withDead.at(0), nullptr);
}

void TestHandle::thePlotHandsOutHandles()
{
    using Plot = QCustomPlot;
    // QCustomPlot's getters (inventory §2.1): a plain QCPHandle<T> where no fluent one exists,
    // fluent handles for one object and for a list of one kind (K1, K5).
    static_assert(
        std::is_same_v<decltype(std::declval<Plot&>().plotLayout()), QCPHandle<QCPLayoutGrid>>);
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().theme()), QCPHandle<QCPTheme>>);
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().overlay()), QCPHandle<QCPOverlay>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().pipelineScheduler()),
                                 QCPHandle<QCPPipelineScheduler>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Plot&>().plottable(0)), qcp::HandleFor<QCPPlottable>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Plot&>().plottable()), qcp::HandleFor<QCPPlottable>>);
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().plottableGroups()),
                                 QList<qcp::HandleFor<QCPPlottableGroup>>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().selectedPlottables()),
                                 QList<QCPPlottableOps<QCPPlottable>>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().plottableAt(QPointF())),
                                 qcp::HandleFor<QCPPlottable>>);
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().plottableAt<QCPGraph>(QPointF())),
                       qcp::HandleFor<QCPGraph>>);
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().item(0)), qcp::HandleFor<QCPItem>>);
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().item()), qcp::HandleFor<QCPItem>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().selectedItems()),
                                 QList<QCPItemOps<QCPItem>>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().itemAt(QPointF())),
                                 qcp::HandleFor<QCPItem>>);
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().itemAt<QCPItemLine>(QPointF())),
                       qcp::HandleFor<QCPItemLine>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().layer(QString())),
                                 QCPHandle<QCPLayer>>);
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().layer(0)), QCPHandle<QCPLayer>>);
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().currentLayer()), QCPHandle<QCPLayer>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().axisRect(0)),
                                 qcp::HandleFor<QCPAxisRect>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().axisRects()),
                                 QList<qcp::HandleFor<QCPAxisRect>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().areas()), QList<QCPHandle<QCPArea>>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().layoutElementAt(QPointF())),
                                 QCPHandle<QCPLayoutElement>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().areaAt(QPointF())),
                                 QCPHandle<QCPArea>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().axisRectAt(QPointF())),
                                 qcp::HandleFor<QCPAxisRect>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().selectedAxes()),
                                 QList<qcp::HandleFor<QCPAxis>>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().selectedLegends()),
                                 QList<qcp::HandleFor<QCPLegend>>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().selectionRect()),
                                 QCPHandle<QCPSelectionRect>>);
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().addPlottableGroup(QString())),
                                 qcp::HandleFor<QCPPlottableGroup>>);

    // The shortcut members (H-5, K1), same names.
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().xAxis), QCPHandle<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().yAxis), QCPHandle<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().xAxis2), QCPHandle<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().yAxis2), QCPHandle<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().legend), QCPHandle<QCPLegend>>);

    // G-3 (5c): the graph list holds handles of the multigraph; addGraph returns add<>'s handle.
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().graph(0)), QCPGraphOps<QCPGraph>>);
    static_assert(
        std::is_same_v<decltype(std::declval<const Plot&>().graph()), QCPGraphOps<QCPGraph>>);
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().addGraph()),
                                 decltype(std::declval<Plot&>().add<QCPGraph>())>);
    static_assert(
        std::is_same_v<decltype(std::declval<Plot&>().addGraph()), QCPGraphOps<QCPGraph>>);
    static_assert(std::is_same_v<decltype(std::declval<const Plot&>().selectedGraphs()),
                                 QList<qcp::HandleFor<QCPGraph>>>);
    static_assert(std::is_same_v<decltype(std::declval<Plot&>().removeGraph(
                                     QCPHandle<QCPGraph>(std::declval<QCPGraph*>()))),
                                 void>);

    // H-3: the returns that are not QObjects.

    QCustomPlot plot;
    QVERIFY(plot.plottableAt(QPointF()) == nullptr);
    QVERIFY(plot.itemAt(QPointF()) == nullptr);
    QVERIFY(plot.layoutElementAt(QPointF()) != nullptr);
    QCOMPARE(plot.axisRects().first().get(), plot.axisRect(0).get());
    // The object-typed property keeps its pointer type: moc assigns the getter's handle to it
    // (H-7). plotLayout left the surface in 5e (E-11); the axis's constant axisRect is one such
    // property.
    QCOMPARE(plot.xAxis->property("axisRect").value<QCPAxisRect*>(), plot.axisRect().get());
}

void TestHandle::aSingleKindListChainsThroughItsFluentHandle()
{
    // A getter of a list of one kind hands out the same fluent handle as the getter of one object,
    // so an element chains its own family's setters. A list whose element type has no ops class
    // (allAxes(), elements(), areas(), systems()) keeps plain handles; the next slot covers the
    // lists of many kinds within one family.
    QCustomPlot plot;
    plot.addGraph()->setName("first");
    plot.addGraph()->setName("second");

    plot.xAxis->graphs().first().setName("renamed");
    QCOMPARE(plot.graph(0)->name(), QString("renamed"));
    plot.axisRect()->graphs().last().setName("last");
    QCOMPARE(plot.graph(1)->name(), QString("last"));

    plot.graph(0)->setData(QVector<double> { 0, 1 }, QVector<double> { 0, 1 });
    plot.graph(0)->setSelection(QCPDataSelection(QCPDataRange(0, 1)));
    plot.selectedGraphs().first().setName("selected");
    QCOMPARE(plot.graph(0)->name(), QString("selected"));

    plot.axisRects().first().setBackground(QBrush(Qt::red));
    QCOMPARE(plot.axisRect()->backgroundBrush().color(), QColor(Qt::red));

    plot.xAxis->setSelectedParts(QCPAxis::spAxis);
    plot.selectedAxes().first().setLabel("bottom");
    QCOMPARE(plot.xAxis->label(), QString("bottom"));

    plot.axisRect()->rangeDragAxes(Qt::Horizontal).first().setLabel("drag");
    QCOMPARE(plot.xAxis->label(), QString("drag"));
    plot.axisRect()->rangeZoomAxes(Qt::Horizontal).first().setLabel("zoom");
    QCOMPARE(plot.xAxis->label(), QString("zoom"));

    plot.legend->setSelectedParts(QCPLegend::spLegendBox);
    plot.selectedLegends().first().setBorderPen(QPen(Qt::blue));
    QCOMPARE(plot.legend->borderPen().color(), QColor(Qt::blue));

    const auto group = plot.addPlottableGroup("group");
    plot.plottableGroups().first().addMember(plot.graph(0));
    QCOMPARE(group->members().size(), 1);

    QCPBarsGroup* barsGroup = new QCPBarsGroup(&plot);
    const auto bars = plot.add<QCPBars>();
    bars->setBarsGroup(QCPHandle<QCPBarsGroup>(barsGroup));
    barsGroup->bars().first().setWidth(0.5);
    QCOMPARE(bars->width(), 0.5);

    QCPColorScale* scale = new QCPColorScale(&plot);
    const auto map = plot.add<QCPColorMap>();
    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    scale->colorMaps().first().setInterpolate(true);
    QVERIFY(map->interpolate());

    QCPPolarArea* area = plot.add<QCPPolarArea>(1, 0).get();
    QVERIFY(area);
    area->radialAxes().first().setRange(0, 5);
    QCOMPARE(area->radialAxis(0)->range().upper, 5.0);
}

void TestHandle::aListOfManyKindsChainsThroughItsBaseOps()
{
    // One family, many kinds: the element type's own handle carries what every member shares, so
    // selectedPlottables(), items(), plottables() and children() chain like plottable(i) does.
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph();
    graph->setName("graph");
    graph->setSelectable(QCP::stSingleData);
    graph->setData(QVector<double> { 0, 1 }, QVector<double> { 0, 1 });
    graph->setSelection(QCPDataSelection(QCPDataRange(0, 1)));
    plot.selectedPlottables().first().setName("selected");
    QCOMPARE(graph->name(), QString("selected"));

    plot.xAxis->plottables().first().setName("axis");
    QCOMPARE(graph->name(), QString("axis"));
    plot.axisRect()->plottables().first().setName("rect");
    QCOMPARE(graph->name(), QString("rect"));
    plot.graph(0)->system()->plottables().first().setName("system");
    QCOMPARE(graph->name(), QString("system"));

    QCPItemText* label = plot.add<QCPItemText>().get();
    QVERIFY(label);
    label->setClipAxisRect(plot.axisRect());
    label->setSelectable(QCP::stSingleData);
    label->setSelected(true);
    plot.selectedItems().first().setClipToAxisRect(false);
    QVERIFY(!label->clipToAxisRect());
    plot.xAxis->items().first().setClipToAxisRect(true);
    QVERIFY(label->clipToAxisRect());
    plot.axisRect()->items().first().setClipToAxisRect(false);
    QVERIFY(!label->clipToAxisRect());

    auto group = plot.addPlottableGroup("group");
    group.addMember(QCPHandle<QCPGraph>(graph));
    group->members().first().setName("member");
    QCOMPARE(graph->name(), QString("member"));

    plot.layer("main")->children().first().setAntialiased(false);
    QVERIFY(!plot.layer("main")->children().first()->antialiased());
}

void TestHandle::aDeletedDefaultAxisTestsFalse()
{
    QCustomPlot plot;
    QCPHandle<QCPAxis> x = plot.xAxis;
    QVERIFY(x);
    QCOMPARE(x.get(), plot.xAxis.get());

    x.remove();
    QVERIFY(!x);
    QVERIFY(!plot.xAxis); // the member observes the deletion by itself (H-5)
    QVERIFY(plot.yAxis);
    QVERIFY(plot.xAxis2);
    QVERIFY(plot.yAxis2);
    QCOMPARE(plot.xAxis.get(), nullptr);
    plot.replot();
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aDeletedLegendTestsFalse()
{
    QCustomPlot plot;
    QCPHandle<QCPLegend> legend = plot.legend;
    QVERIFY(legend);

    legend.remove();
    QVERIFY(!legend);
    QVERIFY(!plot.legend); // the member observes the deletion by itself (H-5)
    plot.replot();
    QCOMPARE(gMisuses, 0);
}

void TestHandle::addGraphReturnsTheSameHandleAsAdd()
{
    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph();
    QVERIFY(graph);
    QCOMPARE(plot.graph(0), graph);

    auto added = plot.add<QCPGraph>();
    QVERIFY(added);
    auto chained = plot.addGraph().setName("chained");
    QCOMPARE(chained->name(), QString("chained"));
    QCOMPARE(plot.graph().get(), chained.get());
    plot.removeGraph(QCPHandle<QCPGraph>(chained));
    QCOMPARE(plot.graph(1), added.get());
    QCOMPARE(plot.plottable(0).get(), static_cast<QCPPlottable*>(graph));
    QCOMPARE(plot.plottable(1).get(), static_cast<QCPPlottable*>(added.get()));
    QCOMPARE(plot.plottableCount(), 2);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aConstructedGraphIsInTheGraphList()
{
    QCustomPlot plot;
    auto* graph = plot.add<QCPGraph>().get();
    auto* waterfall = plot.add<QCPWaterfallGraph>().get();
    QCOMPARE(plot.graphCount(), 2);
    QCOMPARE(plot.graph(0).get(), graph);
    QCOMPARE(plot.graph().get(), static_cast<QCPGraph*>(waterfall));
    QCOMPARE(plot.xAxis->graphs().size(), 2);

    // Taken out and handed back: it leaves the list and joins it again, at the end.
    std::unique_ptr<QCPGraph> taken = plot.take(plot.graph(0));
    QVERIFY(taken);
    QCOMPARE(plot.graphCount(), 1);
    auto back = plot.add(std::move(taken));
    QVERIFY(back);
    QCOMPARE(plot.graphCount(), 2);
    QCOMPARE(plot.graph(1).get(), back.get());

    delete waterfall; // a direct delete unlists it
    QCOMPARE(plot.graphCount(), 1);
    QCOMPARE(plot.clearGraphs(), 1);
    QCOMPARE(plot.plottableCount(), 0);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::theLayoutHandsOutHandles()
{
    using Element = QCPLayoutElement;
    static_assert(
        std::is_same_v<decltype(std::declval<Element&>().layout()), QCPHandle<QCPLayout>>);
    static_assert(std::is_same_v<decltype(std::declval<Element&>().elements(false)),
                                 QList<QCPHandle<QCPLayoutElement>>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLayout&>().elements(false)),
                                 QList<QCPHandle<QCPLayoutElement>>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLayout&>().elementAt(0)),
                                 QCPHandle<QCPLayoutElement>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLayoutGrid&>().elementAt(0)),
                                 QCPHandle<QCPLayoutElement>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLayoutGrid&>().element(0, 0)),
                                 QCPHandle<QCPLayoutElement>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLayoutInset&>().elementAt(0)),
                                 QCPHandle<QCPLayoutElement>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPAlignmentGroup&>().elements()),
                                 QList<QCPHandle<QCPLayoutElement>>>);
    // K4: takeAt hands the ownership out.
    static_assert(std::is_same_v<decltype(std::declval<QCPLayout&>().takeAt(0)),
                                 std::unique_ptr<QCPLayoutElement>>);
    // K5: the alignment group answers a QPointer.
    static_assert(std::is_same_v<decltype(std::declval<Element&>().alignmentGroup(QCP::msLeft)),
                                 QPointer<QCPAlignmentGroup>>);

    using Area = QCPArea;
    static_assert(
        std::is_same_v<decltype(std::declval<Area&>().insetLayout()), QCPHandle<QCPLayoutInset>>);
    static_assert(std::is_same_v<decltype(std::declval<Area&>().system(nullptr, nullptr)),
                                 QCPHandle<QCPCoordinateSystem>>);
    static_assert(std::is_same_v<decltype(std::declval<Area&>().systems()),
                                 QList<QCPHandle<QCPCoordinateSystem>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Area&>().allAxes()), QList<QCPHandle<QCPAxisBase>>>);

    using Rect = QCPAxisRect;
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().rangeDragAxis(Qt::Horizontal)),
                                 QCPAxisOps<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().rangeZoomAxis(Qt::Horizontal)),
                                 QCPAxisOps<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().rangeDragAxes(Qt::Horizontal)),
                                 QList<qcp::HandleFor<QCPAxis>>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().rangeZoomAxes(Qt::Horizontal)),
                                 QList<qcp::HandleFor<QCPAxis>>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().axis(QCPAxis::atLeft)),
                                 qcp::HandleFor<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().xAxis()), qcp::HandleFor<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().yAxis()), qcp::HandleFor<QCPAxis>>);
    static_assert(std::is_base_of_v<QCPHandle<QCPAxis>, qcp::HandleFor<QCPAxis>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Rect&>().axes()), QList<qcp::HandleFor<QCPAxis>>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().axes(QCPAxis::atLeft)),
                                 QList<qcp::HandleFor<QCPAxis>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Rect&>().allAxes()), QList<QCPHandle<QCPAxisBase>>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().addAxis(QCPAxis::atLeft)),
                                 qcp::HandleFor<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().addAxes(QCPAxis::atLeft)),
                                 QList<qcp::HandleFor<QCPAxis>>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().colorScale()),
                                 QCPColorScaleOps<QCPColorScale>>);
    static_assert(std::is_same_v<decltype(std::declval<Rect&>().plottables()),
                                 QList<QCPPlottableOps<QCPPlottable>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Rect&>().graphs()), QList<qcp::HandleFor<QCPGraph>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Rect&>().items()), QList<QCPItemOps<QCPItem>>>);

    using Scale = QCPColorScale;
    static_assert(std::is_same_v<decltype(std::declval<Scale&>().axis()), qcp::HandleFor<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Scale&>().colorMaps()),
                                 QList<QCPColorMapOps<QCPColorMap>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Scale&>().users()), QList<QCPHandle<QCPColorMapped>>>);

    QCustomPlot plot;
    QVERIFY(plot.axisRect()->addAxis(QCPAxis::atBottom));
    QVERIFY(plot.axisRect()->addAxes(QCPAxis::atLeft).size() == 1);
    plot.replot();
    QCOMPARE(gMisuses, 0);
}

void TestHandle::theAxesHandOutHandles()
{
    using Base = QCPAxisBase;
    static_assert(std::is_same_v<decltype(std::declval<Base&>().plottables()),
                                 QList<QCPPlottableOps<QCPPlottable>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Base&>().linkSource()), QCPHandle<QCPAxisBase>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Base&>().moveTarget()), QCPHandle<QCPAxisBase>>);
    static_assert(std::is_same_v<decltype(std::declval<Base&>().area()), QCPHandle<QCPArea>>);

    using Axis = QCPAxis;
    static_assert(
        std::is_same_v<decltype(std::declval<Axis&>().axisRect()), QCPAxisRectOps<QCPAxisRect>>);
    static_assert(std::is_same_v<decltype(std::declval<Axis&>().grid()), QCPGridOps<QCPGrid>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Axis&>().gridIfExists()), qcp::HandleFor<QCPGrid>>);
    // H-3: not owned by the axis.
    static_assert(
        std::is_same_v<decltype(std::declval<Axis&>().labelRenderer()),
                       std::shared_ptr<QCPLabelRenderer>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Axis&>().linkSource()), QCPAxisOps<QCPAxis>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Axis&>().moveTarget()), QCPAxisOps<QCPAxis>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Axis&>().area()), QCPAxisRectOps<QCPAxisRect>>);
    static_assert(std::is_same_v<decltype(std::declval<Axis&>().plottables()),
                                 QList<QCPPlottableOps<QCPPlottable>>>);
    // G-3 (5c).
    static_assert(
        std::is_same_v<decltype(std::declval<Axis&>().graphs()), QList<qcp::HandleFor<QCPGraph>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Axis&>().items()), QList<QCPItemOps<QCPItem>>>);

    QCustomPlot plot;
    QVERIFY(plot.xAxis->axisRect());
    QVERIFY(plot.xAxis->grid());
    QVERIFY(plot.xAxis->gridIfExists());
    QCOMPARE(plot.xAxis->linkSource(), nullptr);
    QVERIFY(plot.xAxis->plottables().isEmpty());
}

void TestHandle::theLegendHandsOutHandles()
{
    static_assert(std::is_same_v<decltype(std::declval<QCPLegendItem&>().parentLegend()),
                                 QCPLegendOps<QCPLegend>>);
    static_assert(
        std::is_same_v<decltype(std::declval<QCPLegend&>().item(0)), QCPHandle<QCPLegendItem>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLegend&>().itemWithPlottable(nullptr)),
                                 QCPHandle<QCPPlottableLegendItem>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLegend&>().selectedItems()),
                                 QList<QCPHandle<QCPLegendItem>>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPlottableLegendItem&>().plottable()),
                                 qcp::HandleFor<QCPPlottable>>);
    // G-1/G-3 (5c).
    static_assert(std::is_same_v<decltype(std::declval<QCPGroupLegendItem&>().graph()),
                                 qcp::HandleFor<QCPGraph>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPIntervalsLegendItem&>().intervals()),
                                 qcp::HandleFor<QCPIntervals>>);

    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph();
    graph->setName("a");
    QVERIFY(plot.legend->item(0));
    QCOMPARE(plot.legend->item(0)->parentLegend().get(), plot.legend.get());
    QCOMPARE(plot.legend->itemWithPlottable(QCPHandle<QCPPlottable>(graph)).get(),
             static_cast<QCPPlottableLegendItem*>(plot.legend->item(0).get()));
    QVERIFY(plot.legend->selectedItems().isEmpty());
}

void TestHandle::theLayersHandOutHandles()
{
    static_assert(
        std::is_same_v<decltype(std::declval<QCPLayer&>().parentPlot()), QCPHandle<QCustomPlot>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLayer&>().children()),
                                 QList<QCPLayerableOps<QCPLayerable>>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLayerable&>().parentPlot()),
                                 QCPHandle<QCustomPlot>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPLayerable&>().parentLayerable()),
                                 QCPLayerableOps<QCPLayerable>>);
    static_assert(
        std::is_same_v<decltype(std::declval<QCPLayerable&>().layer()), QCPHandle<QCPLayer>>);
    // The intervals' label layer is an overlay of its own: a layer like any other (Opus M2).
    static_assert(std::is_same_v<decltype(std::declval<const QCPIntervals&>().labelLayer()),
                                 QCPHandle<QCPLayer>>);

    QCustomPlot plot;
    QCPLayer* mainLayer = plot.layer("main");
    QCOMPARE(mainLayer->parentPlot().get(), &plot);
    auto graph = plot.add<QCPGraph>();
    QVERIFY(graph);
    QCOMPARE(graph->layer().get(), mainLayer);
    QCOMPARE(graph->parentPlot().get(), &plot);
    QVERIFY(mainLayer->children().size() >= 1);
}

void TestHandle::aRemovedLayersHandleDetachesNothing()
{
    QCustomPlot plot;
    QVERIFY(plot.addLayer("doomed"));
    const QCPHandle<QCPLayer> doomed = plot.layer("doomed");
    QVERIFY(doomed);
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    const QCPHandle<QCPLayer> main = plot.layer("main");
    QCOMPARE(graph->layer().get(), main.get());
    plot.removeLayer(doomed);
    runDeferredDeletes(); // the layer leaves at once and is freed after the removal
    QVERIFY(!doomed);
    gMisuses = 0;
    gWhat.clear();
    gWhere.clear();
    graph->setLayer(doomed);
    QCOMPARE(gMisuses, 1);
    QCOMPARE(lastWhat(), QStringLiteral("the layer handle is dead"));
    QCOMPARE(graph->layer().get(), main.get());
    graph->setLayer(QCPHandle<QCPLayer>());
    QCOMPARE(gMisuses, 2);
    QCOMPARE(lastWhat(), QStringLiteral("no layer given"));
    QCOMPARE(graph->layer().get(), main.get());
    QVERIFY(plot.addLayer("live"));
    const QCPHandle<QCPLayer> live = plot.layer("live");
    graph->setLayer(live);
    QCOMPARE(graph->layer().get(), live.get());
    QCOMPARE(gMisuses, 2);
}

void TestHandle::theSystemsAndPolarHandOutHandles()
{
    using System = QCPCoordinateSystem;
    static_assert(std::is_same_v<decltype(std::declval<System&>().area()), QCPHandle<QCPArea>>);
    static_assert(
        std::is_same_v<decltype(std::declval<System&>().keyAxis()), QCPHandle<QCPAxisBase>>);
    static_assert(
        std::is_same_v<decltype(std::declval<System&>().valueAxis()), QCPHandle<QCPAxisBase>>);
    static_assert(std::is_same_v<decltype(std::declval<System&>().plottables()),
                                 QList<QCPPlottableOps<QCPPlottable>>>);

    using Polar = QCPPolarArea;
    static_assert(std::is_same_v<decltype(std::declval<Polar&>().angularAxis()),
                                 QCPPolarAxisAngularOps<QCPPolarAxisAngular>>);
    static_assert(std::is_same_v<decltype(std::declval<Polar&>().radialAxis(0)),
                                 QCPPolarAxisRadialOps<QCPPolarAxisRadial>>);
    static_assert(std::is_same_v<decltype(std::declval<Polar&>().radialAxes()),
                                 QList<QCPPolarAxisRadialOps<QCPPolarAxisRadial>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Polar&>().grid()), QCPPolarGridOps<QCPPolarGrid>>);
    // K3.
    static_assert(std::is_same_v<decltype(std::declval<Polar&>().graphs()),
                                 QList<qcp::HandleFor<QCPPolarGraph>>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Polar&>().allAxes()), QList<QCPHandle<QCPAxisBase>>>);
    static_assert(std::is_same_v<decltype(std::declval<Polar&>().addRadialAxis()),
                                 QCPPolarAxisRadialOps<QCPPolarAxisRadial>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPolarGraph&>().angularAxis()),
                                 qcp::HandleFor<QCPPolarAxisAngular>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPolarGraph&>().radialAxis()),
                                 qcp::HandleFor<QCPPolarAxisRadial>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPolarGrid&>().radialAxis()),
                                 qcp::HandleFor<QCPPolarAxisRadial>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPolarAxisAngular&>().area()),
                                 QCPPolarAreaOps<QCPPolarArea>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPolarAxisRadial&>().area()),
                                 QCPPolarAreaOps<QCPPolarArea>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPolarAxisRadial&>().angularAxis()),
                                 QCPPolarAxisAngularOps<QCPPolarAxisAngular>>);

    QCustomPlot plot;
    QCPPolarArea* area = plot.add<QCPPolarArea>(1, 0).get();
    QVERIFY(area);
    QVERIFY(area->angularAxis());
    QVERIFY(area->radialAxis(0));
    QVERIFY(area->grid());
    QCOMPARE(area->radialAxes().size(), 1);
    QCOMPARE(area->angularAxis()->area(), area);
    QCOMPARE(area->radialAxis(0)->area(), area);
    QCOMPARE(area->radialAxis(0)->angularAxis().get(), area->angularAxis().get());
    QCOMPARE(area->grid()->radialAxis().get(), area->radialAxis(0).get());
    QCOMPARE(area->allAxes().size(), 2);
}

void TestHandle::theAxisFollowersAreHandles()
{
    using Base = QCPAxisBase;
    static_assert(std::is_same_v<decltype(std::declval<const Base&>().identityFollowers()),
                                 QList<QCPHandle<QCPAxisBase>>>);
    static_assert(std::is_same_v<decltype(std::declval<const Base&>().linkedFollowers()),
                                 QList<QCPHandle<QCPAxisBase>>>);

    QCustomPlot plot;
    plot.xAxis2->linkTo(plot.xAxis);
    const auto mapped = plot.axisRect()->addAxis(QCPAxis::atTop);
    mapped->linkTo(
        plot.xAxis, [](double value) { return 2 * value; }, [](double value) { return value / 2; });

    const QList<QCPHandle<QCPAxisBase>> identity = plot.xAxis->identityFollowers();
    QCOMPARE(identity.size(), 1);
    QCOMPARE(identity.first().get(), static_cast<QCPAxisBase*>(plot.xAxis2.get()));

    const QList<QCPHandle<QCPAxisBase>> linked = plot.xAxis->linkedFollowers();
    QCOMPARE(linked.size(), 2);
    QVERIFY(linked.contains(static_cast<QCPAxisBase*>(mapped.get())));
    QCOMPARE(gMisuses, 0);
}

void TestHandle::thePolarGraphsAreHandles()
{
    using Handle = qcp::HandleFor<QCPPolarGraph>;
    static_assert(
        std::is_same_v<decltype(std::declval<const QCPPolarArea&>().graphs()), QList<Handle>>);

    QCustomPlot plot;
    const QCPPolarAreaOps<QCPPolarArea> area = plot.add<QCPPolarArea>(1, 0);
    QVERIFY(area);
    const Handle graph = area->add<QCPPolarGraph>(QVector<double> { 0, 90, 180 },
                                                  QVector<double> { 0.5, 0.6, 0.5 });
    QVERIFY(graph);

    const QList<Handle> graphs = area->graphs();
    QCOMPARE(graphs.size(), 1);
    QCOMPARE(graphs.first().get(), graph.get());
    QCOMPARE(gMisuses, 0);
}

// F-40, F-44, F-64: the raw lookups are the library's own, and the two overrides that were public
// now sit where the base's sit, so a subclass, not a caller, reaches them.
void TestHandle::libraryOnlyPlumbingIsNotPublic()
{
    static_assert(!PublicSystemOfAxes<QCPAxis>, "qcpSystemOfAxes belongs to qcp::detail");
    static_assert(!PublicSystemToAddTo<QCPPolarArea>, "systemToAddTo() is add<T>'s own");
    static_assert(!PublicDependentLayersRaw<QCPIntervals>,
                  "dependentLayersRaw() is protected, as the base's is");
}

void TestHandle::thePlottablesHandOutHandles()
{
    using Plottable = QCPPlottable;
    // Inventory §2.4: every plot-owned QObject getter returns a handle (K1), lists of handles (K5).
    static_assert(std::is_same_v<decltype(std::declval<Plottable&>().system()),
                                 QCPHandle<QCPCoordinateSystem>>);
    static_assert(std::is_same_v<decltype(std::declval<Plottable&>().area()), QCPHandle<QCPArea>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Plottable&>().keyAxis()), qcp::HandleFor<QCPAxis>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Plottable&>().valueAxis()), qcp::HandleFor<QCPAxis>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Plottable&>().keyAxisBase()), QCPHandle<QCPAxisBase>>);
    static_assert(std::is_same_v<decltype(std::declval<Plottable&>().valueAxisBase()),
                                 QCPHandle<QCPAxisBase>>);
    static_assert(std::is_same_v<decltype(std::declval<Plottable&>().group()),
                                 QCPPlottableGroupOps<QCPPlottableGroup>>);
    static_assert(std::is_same_v<decltype(std::declval<Plottable&>().dependentLayers()),
                                 QList<QCPHandle<QCPLayer>>>);
    // R51: the decorator is a part of the plottable, so it is a part handle.
    static_assert(std::is_same_v<decltype(std::declval<Plottable&>().selectionDecorator()),
                                 QCPSelectionDecoratorOps>);
    static_assert(!std::is_convertible_v<QCPSelectionDecoratorOps, QCPSelectionDecorator*>);
    static_assert(std::is_same_v<decltype(std::declval<Plottable&>().interface1D()),
                                 QCPPlottableInterface1DOps>);
    static_assert(!std::is_convertible_v<QCPPlottableInterface1DOps, QCPPlottableInterface1D*>);

    static_assert(std::is_same_v<decltype(std::declval<QCPErrorBars&>().dataPlottable()),
                                 qcp::HandleFor<QCPPlottable>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPBars&>().barsGroup()),
                                 QCPBarsGroupOps<QCPBarsGroup>>);
    static_assert(
        std::is_same_v<decltype(std::declval<QCPBars&>().barBelow()), QCPBarsOps<QCPBars>>);
    static_assert(
        std::is_same_v<decltype(std::declval<QCPBars&>().barAbove()), QCPBarsOps<QCPBars>>);
    static_assert(
        std::is_same_v<decltype(std::declval<QCPBarsGroup&>().bars(0)), QCPBarsOps<QCPBars>>);
    static_assert(
        std::is_same_v<decltype(std::declval<QCPBarsGroup&>().bars()), QList<QCPBarsOps<QCPBars>>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPColorMapped&>().colorScale()),
                                 qcp::HandleFor<QCPColorScale>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPColorMap&>().data()),
                                 QCPColorMapDataOps>); // H-3
    static_assert(std::is_same_v<decltype(std::declval<QCPIntervals&>().laneLayout()),
                                 QCPHandle<QCPLaneLayout>>);
    // G-4 (5c): the tracer follows a multigraph component.
    static_assert(std::is_same_v<decltype(std::declval<QCPItemTracer&>().target()),
                                 QCPHandle<QCPPlottable>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPItemTracer&>().follow(
                                     std::declval<QCPHandle<QCPGraph>>(), 1)),
                                 void>);
    static_assert(std::is_same_v<decltype(std::declval<QCPItemTracerOps<QCPItemTracer>&>().follow(
                                     std::declval<QCPHandle<QCPGraph>>(), 1)),
                                 QCPItemTracerOps<QCPItemTracer>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPlottableGroup&>().parentPlot()),
                                 QCPHandle<QCustomPlot>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPlottableGroup&>().members()),
                                 QList<QCPPlottableOps<QCPPlottable>>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPPlottableGroupLegendItem&>().group()),
                                 QCPPlottableGroupOps<QCPPlottableGroup>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPDataLocator&>().plottable()),
                                 QCPPlottableOps<QCPPlottable>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPDataLocator&>().hitPlottable()),
                                 QCPPlottableOps<QCPPlottable>>);

    QCustomPlot plot;
    QCPGraph* graph = plot.addGraph();
    graph->setName("a");
    QCOMPARE(graph->keyAxis().get(), plot.xAxis.get());
    QCOMPARE(graph->valueAxis().get(), plot.yAxis.get());
    QVERIFY(graph->system());
    QCOMPARE(graph->area().get(), static_cast<QCPArea*>(plot.axisRect().get()));
    QCOMPARE(graph->keyAxisBase().get(), static_cast<QCPAxisBase*>(plot.xAxis.get()));

    auto group = plot.add<QCPPlottableGroup>("g");
    QVERIFY(group);
    group.addMember(QCPHandle<QCPGraph>(graph));
    auto grouped = plot.add<QCPBars>();
    group.addMember(grouped);
    QCOMPARE(graph->group().get(), group.get());
    QCOMPARE(group->members().size(), 2);
    QCOMPARE(group->members().first().get(), static_cast<QCPPlottable*>(graph));
    QCOMPARE(group->parentPlot().get(), &plot);

    QCPErrorBars* errors = plot.add<QCPErrorBars>().get();
    errors->setDataPlottable(QCPHandle<QCPPlottable>(graph));
    QCOMPARE(errors->dataPlottable().get(), static_cast<QCPPlottable*>(graph));

    QCPBarsGroup* barsGroup = new QCPBarsGroup(&plot);
    auto bars = plot.add<QCPBars>();
    bars->setBarsGroup(QCPHandle<QCPBarsGroup>(barsGroup));
    QCOMPARE(bars->barsGroup().get(), barsGroup);
    QCOMPARE(barsGroup->bars(0).get(), bars.get());
    QCOMPARE(barsGroup->bars().size(), 1);
    QCOMPARE(barsGroup->bars().first().get(), bars.get());
    QCOMPARE(barsGroup->bars(-1).get(), nullptr);

    QCPColorScale* scale = new QCPColorScale(&plot);
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    QCOMPARE(map->colorScale().get(), scale);

    QCPDataLocator locator;
    locator.setPlottable(QCPHandle<QCPPlottable>(graph));
    QCOMPARE(locator.plottable().get(), static_cast<QCPPlottable*>(graph));
    QVERIFY(!locator.hitPlottable());
    QVERIFY(graph->dependentLayers().isEmpty());
    plot.replot();
    QCOMPARE(gMisuses, 0);
}

void TestHandle::theItemsHandOutHandles()
{
    using Item = QCPItem;
    // Inventory §2.6: the item's clip frame is handles; its positions and anchors are not QObjects,
    // so they are part handles owned by the item.
    static_assert(std::is_same_v<decltype(std::declval<Item&>().clipAxisRect()),
                                 QCPAxisRectOps<QCPAxisRect>>);
    static_assert(std::is_same_v<decltype(std::declval<Item&>().clipArea()), QCPHandle<QCPArea>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Item&>().positions()), QList<QCPItemPositionOps>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Item&>().anchors()), QList<QCPItemAnchorOps>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Item&>().position(QString())), QCPItemPositionOps>);
    static_assert(
        std::is_same_v<decltype(std::declval<Item&>().anchor(QString())), QCPItemAnchorOps>);
    static_assert(
        std::is_same_v<decltype(std::declval<Item&>().firstPosition()), QCPItemPositionOps>);

    using Position = QCPItemPosition;
    static_assert(
        std::is_same_v<decltype(std::declval<Position&>().keyAxis()), qcp::HandleFor<QCPAxis>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Position&>().valueAxis()), qcp::HandleFor<QCPAxis>>);
    static_assert(std::is_same_v<decltype(std::declval<Position&>().axisRect()),
                                 QCPAxisRectOps<QCPAxisRect>>);
    static_assert(std::is_same_v<decltype(std::declval<Position&>().system()),
                                 QCPHandle<QCPCoordinateSystem>>);
    static_assert(std::is_same_v<decltype(std::declval<Position&>().area()), QCPHandle<QCPArea>>);
    static_assert(
        std::is_same_v<decltype(std::declval<Position&>().parentAnchor()), QCPItemAnchorOps>);
    static_assert(
        std::is_same_v<decltype(std::declval<Position&>().parentAnchorX()), QCPItemAnchorOps>);
    static_assert(
        std::is_same_v<decltype(std::declval<Position&>().parentAnchorY()), QCPItemAnchorOps>);
    // The part handle itself: a fluent setter chains, a read answers the part's value.
    static_assert(std::is_same_v<decltype(std::declval<QCPItemPositionOps&>().setCoords(0, 0)),
                                 QCPItemPositionOps>);
    static_assert(
        std::is_same_v<decltype(std::declval<const QCPItemPositionOps&>().key()), double>);
    static_assert(std::is_same_v<decltype(std::declval<QCPItemPositionOps&>().set(
                                     std::declval<const QCP::Position&>())),
                                 QCPItemPositionOps>);
    static_assert(std::is_base_of_v<QCPPartHandle<QCPItem, QCPItemPosition>, QCPItemPositionOps>);
    static_assert(std::is_base_of_v<QCPPartHandle<QCPItem, QCPItemAnchor>, QCPItemAnchorOps>);

    QCustomPlot plot;
    auto line = plot.add<QCPItemLine>();
    QVERIFY(line);
    line->setClipAxisRect(plot.axisRect());
    QCOMPARE(line->clipAxisRect().get(), plot.axisRect().get());
    QCOMPARE(line->clipArea().get(), static_cast<QCPArea*>(plot.axisRect().get()));
    QCOMPARE(line->positions().size(), 2);
    QCOMPARE(line->anchors().size(), 2); // every position is also an anchor
    QCPItemPosition* start = line->position("start").get();
    QVERIFY(start);
    QCOMPARE(start->keyAxis().get(), plot.xAxis.get());
    QCOMPARE(start->valueAxis().get(), plot.yAxis.get());
    QCOMPARE(start->axisRect().get(), plot.axisRect().get());
    QVERIFY(start->system());
    QCOMPARE(start->area().get(), static_cast<QCPArea*>(plot.axisRect().get()));
    QVERIFY(!start->parentAnchor());
    QCOMPARE(line->firstPosition().get(), start);
    plot.replot();
    QCOMPARE(gMisuses, 0);
}

void TestHandle::everyObjectPropertyReadsThroughQObjectProperty()
{
    QCustomPlot plot;
    QCPAxis* axis = plot.xAxis.get();
    QCPLayer* layer = plot.layer("main").get();
    QCPAxisRect* rect = plot.axisRect().get();
    QCPLegend* legend = plot.legend.get();
    QCPGraph* graph = plot.addGraph();
    graph->setName("a");
    QCPItemTracer* tracer = plot.add<QCPItemTracer>().get();
    tracer->follow(QCPHandle<QCPGraph>(graph));
    QCPItem* item = plot.add<QCPItemLine>().get();
    item->setClipAxisRect(QCPHandle<QCPAxisRect>(rect));
    QCPColorScale* scale = new QCPColorScale(&plot);
    QCPColorMap* map = plot.add<QCPColorMap>().get();
    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    QCPErrorBars* errors = plot.add<QCPErrorBars>().get();
    errors->setDataPlottable(QCPHandle<QCPPlottable>(graph));
    QCPBars* bars = plot.add<QCPBars>().get();
    QCPBarsGroup* group = new QCPBarsGroup(&plot);
    bars->setBarsGroup(QCPHandle<QCPBarsGroup>(group));
    QCPBars* below = plot.add<QCPBars>().get();
    QCPBars* above = plot.add<QCPBars>().get();
    above->moveAbove(QCPHandle<QCPBars>(below));
    QCPLegendItem* row = legend->item(0).get();
    QVERIFY(row);

    QCOMPARE(axis->property("axisRect").value<QCPAxisRect*>(), axis->axisRect().get());
    QCOMPARE(layer->property("parentPlot").value<QCustomPlot*>(), layer->parentPlot().get());
    QCOMPARE(graph->property("layer").value<QCPLayer*>(), graph->layer().get());
    QCOMPARE(tracer->property("target").value<QCPPlottable*>(), tracer->target().get());
    QCOMPARE(item->property("clipAxisRect").value<QCPAxisRect*>(), item->clipAxisRect().get());
    QCOMPARE(map->property("colorScale").value<QCPColorScale*>(), map->colorScale().get());
    QCOMPARE(errors->property("dataPlottable").value<QCPPlottable*>(),
             errors->dataPlottable().get());
    QCOMPARE(bars->property("barsGroup").value<QCPBarsGroup*>(), bars->barsGroup().get());
    QCOMPARE(graph->property("keyAxis").value<QCPAxis*>(), graph->keyAxis().get());
    QCOMPARE(graph->property("valueAxis").value<QCPAxis*>(), graph->valueAxis().get());
    QCOMPARE(graph->property("selectionDecorator").value<QCPSelectionDecorator*>(),
             graph->selectionDecorator().get());

    // Writing: the property keeps the pointer type (H-7), so moc's WRITE still takes a raw pointer
    // and setProperty takes one too (opencode M-3). Every writable object property is written here.
    auto writeObject = [](QObject* object, const char* name, const QVariant& value)
    {
        const int index = object->metaObject()->indexOfProperty(name);
        QVERIFY2(index >= 0, name);
        QVERIFY2(object->metaObject()->property(index).isWritable(), name);
        QVERIFY2(object->setProperty(name, value), name);
        QCOMPARE(object->property(name), value);
    };

    QVERIFY(plot.addLayer("write-test"));
    QCPLayer* overlay = plot.layer("write-test").get();
    writeObject(graph, "layer", QVariant::fromValue(overlay));
    QCOMPARE(graph->layer().get(), overlay);
    writeObject(graph, "layer", QVariant::fromValue(layer));
    QCOMPARE(graph->layer().get(), layer);

    QCPGraph* other = plot.addGraph();
    writeObject(tracer, "target", QVariant::fromValue(static_cast<QCPPlottable*>(other)));
    QCOMPARE(tracer->target().get(), other);

    auto* otherRect = new QCPAxisRect(&plot);
    QVERIFY(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPAxisRect>(otherRect)));
    writeObject(item, "clipAxisRect", QVariant::fromValue(otherRect));
    QCOMPARE(item->clipAxisRect().get(), otherRect);


    auto* otherScale = new QCPColorScale(&plot);
    writeObject(map, "colorScale", QVariant::fromValue(otherScale));
    QCOMPARE(map->colorScale().get(), otherScale);

    writeObject(errors, "dataPlottable", QVariant::fromValue(other));
    QCOMPARE(errors->dataPlottable().get(), other);

    auto* otherGroup = new QCPBarsGroup(&plot);
    writeObject(bars, "barsGroup", QVariant::fromValue(otherGroup));
    QCOMPARE(bars->barsGroup().get(), otherGroup);

    writeObject(graph, "selectionDecorator", QVariant::fromValue(new QCPSelectionDecorator));
    QVERIFY(graph->selectionDecorator());

    // Off the surface (milestone 5e, E-11): read-only, they move with no signal. The accessors
    // stay.
    const std::pair<QObject*, const char*> dropped[] = {
        { axis, "grid" },      { graph, "parentPlot" }, { graph, "parentLayerable" },
        { rect, "layout" },    { row, "parentLegend" }, { below, "barAbove" },
        { above, "barBelow" }, { errors, "data" },      { &plot, "plotLayout" },
        { layer, "children" }, { layer, "index" },
    };
    for (const auto& [object, name] : dropped)
        QVERIFY2(object->metaObject()->indexOfProperty(name) < 0, name);

    // The axes stay where they are: a pair of another area would be refused (and reported), and
    // these two properties are the same write path as the others.
    writeObject(graph, "keyAxis", QVariant::fromValue(graph->keyAxis().get()));
    writeObject(graph, "valueAxis", QVariant::fromValue(graph->valueAxis().get()));

    // What has no setter stays read-only, so no write path can reach it.
    const QMetaObject* layerMeta = layer->metaObject();
    QVERIFY(!layerMeta->property(layerMeta->indexOfProperty("parentPlot")).isWritable());
    QCOMPARE(gMisuses, 0);
}

void TestHandle::itemPositionsAndAnchorsArePartHandles()
{
    QCustomPlot plot;
    auto line = plot.add<QCPItemLine>();
    QCPItemPositionOps start = line->position("start");
    QVERIFY(start);
    QCOMPARE(start.owner(), line.get());
    QCOMPARE(start.name(), QStringLiteral("start"));
    QCOMPARE(start.key(), 0.0);
    QCOMPARE(start->keyAxis().get(), plot.xAxis.get());
    QVERIFY(!start.parentAnchor());

    start.set(QCP::Data { 1.0, 2.0 }).set(QCP::Data { 3.0, 4.0 });
    QCOMPARE(start.key(), 3.0);
    QCOMPARE(start.value(), 4.0);
    QCOMPARE(line->start->key(), 3.0);
    QCOMPARE(start.setParentAnchor(line->anchor("end")).parentAnchor().get(),
             line->end.get());

    QCPItemAnchorOps end = line->anchor("end");
    QVERIFY(end);
    QCOMPARE(end.name(), QStringLiteral("end"));
    QCOMPARE(end.pixelPosition(), line->end->pixelPosition());
    QCOMPARE(line->anchors().first().get(), line->start.get());
    QCOMPARE(line->positions().first().get(), line->start.get());
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aPartHandleOfADeletedItemReportsOnceAndChangesNothing()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    auto plot = std::make_unique<QCustomPlot>();
    auto line = plot->add<QCPItemLine>();
    QCPItemPositionOps start = line->position("start");
    QCPItemAnchorOps end = line->anchor("end");
    QVERIFY(start);
    QVERIFY(end);

    plot.reset();
    QVERIFY(!start);
    QVERIFY(!end);
    QCOMPARE(start.get(), nullptr);
    QCOMPARE(start.owner(), nullptr);
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    QVERIFY(start.name().isEmpty());
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(test_misuse::calls[0].where.find("name") != std::string::npos,
             test_misuse::calls[0].where.c_str());
    QCOMPARE(test_misuse::calls[0].what,
             std::string("access through a part handle whose owner was deleted"));

    start.set(QCP::Data { 1.0, 2.0 });
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QVERIFY2(test_misuse::calls[1].where.find("::set(") != std::string::npos,
             test_misuse::calls[1].where.c_str());

    QVERIFY(end.pixelPosition().isNull());
    QCOMPARE(test_misuse::calls.size(), size_t(3));
    QVERIFY(!start.parentAnchor());
    QCOMPARE(test_misuse::calls.size(), size_t(4));
}

void TestHandle::theDataInterfaceIsAPartHandle()
{
    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    graph->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 4, 5, 6 });
    QCPPlottableInterface1DOps iface = graph->interface1D();
    QVERIFY(iface);
    QCOMPARE(iface.owner(), graph.get());
    QCOMPARE(iface.get(), static_cast<QCPPlottableInterface1D*>(graph.get()));
    QCOMPARE(iface.dataCount(), 3);
    QCOMPARE(iface.dataMainKey(1), 2.0);
    QCOMPARE(iface.dataMainValue(1), 5.0);
    QCOMPARE(iface.dataSortKey(1), 2.0);
    QCOMPARE(iface.dataValueRange(1), graph->dataValueRange(1));
    QCOMPARE(iface.dataPixelPosition(1), graph->dataPixelPosition(1));
    QVERIFY(iface.sortKeyIsMainKey());
    QCOMPARE(iface.findBegin(2.0), graph->findBegin(2.0));
    QCOMPARE(iface.findEnd(2.0), graph->findEnd(2.0));
    QCOMPARE(iface.selectTestRect(QRectF(0, 0, 4, 8), false),
             graph->selectTestRect(QRectF(0, 0, 4, 8), false));
    QVERIFY(iface->dataCount() == 3);
    QCOMPARE(gMisuses, 0);

    auto colourMap = plot.add<QCPColorMap>();
    QCPPlottableInterface1DOps none = colourMap->interface1D();
    QVERIFY(!none);
    QCOMPARE(none.owner(), colourMap.get());
    QCOMPARE(gMisuses, 0);
}

void TestHandle::theSelectionDecoratorIsAPartHandle()
{
    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    QCPSelectionDecoratorOps decorator = graph->selectionDecorator();
    QVERIFY(decorator);
    QCOMPARE(decorator.owner(), graph.get());
    QCOMPARE(decorator.pen(), graph->selectionDecorator()->pen());
    QCOMPARE(decorator->brush(), graph->selectionDecorator()->brush());

    decorator.setPen(QPen(Qt::red, 3))
        .setBrush(QBrush(Qt::blue))
        .setScatterStyle(QCPScatterStyle::ssCross, QCPScatterStyle::spShape);
    QCOMPARE(graph->selectionDecorator()->pen().color(), QColor(Qt::red));
    QCOMPARE(graph->selectionDecorator()->pen().width(), 3);
    QCOMPARE(graph->selectionDecorator()->brush().color(), QColor(Qt::blue));
    QCOMPARE(graph->selectionDecorator()->scatterStyle().shape(), QCPScatterStyle::ssCross);
    QCOMPARE(graph->selectionDecorator()->usedScatterProperties(), QCPScatterStyle::spShape);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aPartHandleOfADeletedPlottableReportsOnce()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    auto plot = std::make_unique<QCustomPlot>();
    auto graph = plot->add<QCPGraph>();
    QCPSelectionDecoratorOps decorator = graph->selectionDecorator();
    QCPPlottableInterface1DOps iface = graph->interface1D();
    QVERIFY(decorator);
    QVERIFY(iface);

    plot.reset();
    QVERIFY(!decorator);
    QVERIFY(!iface);
    QCOMPARE(decorator.get(), nullptr);
    QCOMPARE(decorator.owner(), nullptr);
    QCOMPARE(iface.owner(), nullptr);
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    QCOMPARE(decorator.pen(), QPen());
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QVERIFY2(test_misuse::calls[0].where.find("pen") != std::string::npos,
             test_misuse::calls[0].where.c_str());
    QCOMPARE(test_misuse::calls[0].what,
             std::string("access through a part handle whose owner was deleted"));

    decorator.setBrush(QBrush(Qt::red));
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QVERIFY2(test_misuse::calls[1].where.find("setBrush") != std::string::npos,
             test_misuse::calls[1].where.c_str());

    QCOMPARE(iface.dataCount(), -1);
    QCOMPARE(test_misuse::calls.size(), size_t(3));
    QVERIFY2(test_misuse::calls[2].where.find("dataCount") != std::string::npos,
             test_misuse::calls[2].where.c_str());
    QVERIFY(!iface.sortKeyIsMainKey());
    QCOMPARE(test_misuse::calls.size(), size_t(4));
}

void TestHandle::theGraphDataSourcesArePartHandles()
{
    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    graph->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 4, 5, 6 });
    static_assert(
        std::is_same_v<decltype(graph->dataSource()), QCPDataSourceOps<QCPGraph, QCPDataSource>>);
    static_assert(std::is_same_v<decltype(graph->drawnDataSource()),
                                 QCPDataSourceOps<QCPGraph, const QCPDataSource>>);
    static_assert(std::is_base_of_v<QCPPartHandle<QCPGraph, QCPDataSource>,
                                    QCPDataSourceOps<QCPGraph, QCPDataSource>>);
    static_assert(std::is_same_v<decltype(std::declval<QCPDataSourceOps<QCPGraph, QCPDataSource>&>()
                                              .setGapThreshold(0.0)),
                                 QCPDataSourceOps<QCPGraph, QCPDataSource>&>);

    QCPDataSourceOps<QCPGraph, QCPDataSource> source = graph->dataSource();
    QVERIFY(source);
    QCOMPARE(source.owner(), graph.get());
    QCOMPARE(source.columnCount(), 1);
    QCOMPARE(source.size(), 3);
    QVERIFY(!source.empty());
    QCOMPARE(source.keyAt(1), 2.0);
    QCOMPARE(source.valueAt(0, 1), 5.0);
    bool found = false;
    QCOMPARE(source.keyRange(found), QCPRange(1, 3));
    QVERIFY(found);
    QCOMPARE(source.valueRange(0, found), QCPRange(4, 6));
    QVERIFY(found);
    QVERIFY(source.findBegin(2.0) >= 0);
    QVERIFY(source.gapThreshold() > 0.0);
    source.setGapThreshold(0.5);
    QCOMPARE(source.gapThreshold(), 0.5);
    QCOMPARE(source->size(), 3);

    QCPDataSourceOps<QCPGraph, const QCPDataSource> drawn = graph->drawnDataSource();
    QVERIFY(drawn);
    QCOMPARE(drawn.owner(), graph.get());
    QCOMPARE(drawn.size(), 3);
    QCOMPARE(drawn.valueAt(0, 2), 6.0);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::theColourMapDataIsAPartHandle()
{
    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();
    map->setData(QCPColorMapData(QCP::GridSize { 2, 3 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 2) }));
    static_assert(std::is_same_v<decltype(map->data()), QCPColorMapDataOps>);
    static_assert(
        std::is_base_of_v<QCPPartHandle<QCPColorMap, QCPColorMapData>, QCPColorMapDataOps>);

    QCPColorMapDataOps cells = map->data();
    QVERIFY(cells);
    QCOMPARE(cells.owner(), map.get());
    QCOMPARE(cells.keySize(), 2);
    QCOMPARE(cells.valueSize(), 3);
    QCOMPARE(cells.keyRange(), QCPRange(0, 1));
    QCOMPARE(cells.valueRange(), QCPRange(0, 2));
    cells.setCell(QCP::CellIndex { 0, 0 }, 1.5);
    QCOMPARE(cells.cell(QCP::CellIndex { 0, 0 }), 1.5);
    QCOMPARE(cells.data(QCP::Data { 0.0, 0.0 }), 1.5);
    QVERIFY(cells.dataBounds().contains(1.5));
    QVERIFY(cells->rawData() != nullptr);
    cells.recalculateDataBounds().fill(2.0);
    QCOMPARE(cells.cell(QCP::CellIndex { 1, 2 }), 2.0);
    cells.setSize(QCP::GridSize { 4, 5 }).setAlpha(QCP::CellIndex { 0, 0 }, 10);
    QCOMPARE(cells->keySize(), 4);
    QCOMPARE(cells->valueSize(), 5);
    QCOMPARE(cells->alpha(QCP::CellIndex { 0, 0 }), static_cast<unsigned char>(10));
    QCOMPARE(gMisuses, 0);
}

void TestHandle::theColourMapGridIsAPartHandle()
{
    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();
    map->setData(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 0, 1, 0, 1, 1, 2, 1, 2 },
                 std::vector<double> { 1, 2, 3, 4, 5, 6, 7, 8 });
    static_assert(std::is_same_v<decltype(map->dataSource()), QCPDataSource2DOps>);
    static_assert(
        std::is_base_of_v<QCPPartHandle<QCPColorMap, QCPDataSource2D>, QCPDataSource2DOps>);

    QCPDataSource2DOps grid = map->dataSource();
    QVERIFY(grid);
    QCOMPARE(grid.owner(), map.get());
    QCOMPARE(grid.xSize(), 4);
    QCOMPARE(grid.ySize(), 2);
    QVERIFY(grid.yIs2D());
    QCOMPARE(grid.xAt(0), 0.0);
    QCOMPARE(grid.xAt(1), 1.0);
    QCOMPARE(grid.yAt(2, 0), 1.0);
    QCOMPARE(grid.zAt(2, 0), 5.0);
    bool found = false;
    QCOMPARE(grid.xRange(found), QCPRange(0, 3));
    QVERIFY(found);
    QCOMPARE(grid.zRange(found), QCPRange(1, 8));
    QVERIFY(found);
    QVERIFY(grid.findXBegin(1.0) >= 0);
    QCOMPARE(grid->xSize(), 4);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::theHistogram2DSamplesAreAPartHandle()
{
    QCustomPlot plot;
    auto histogram = plot.add<QCPHistogram2D>();
    histogram->setData(std::vector<double> { 0, 1, 2 }, std::vector<double> { 0, 10, 20 });
    using Samples = QCPDataSourceOps<QCPHistogram2D, const QCPDataSource>;
    static_assert(std::is_same_v<decltype(histogram->dataSource()), Samples>);
    static_assert(
        std::is_base_of_v<QCPPartHandle<QCPHistogram2D, const QCPDataSource>, Samples>);

    const auto samples = histogram->dataSource();
    QVERIFY(samples);
    QCOMPARE(samples.owner(), histogram.get());
    QCOMPARE(samples.size(), 3);
    QVERIFY(!samples.empty());
    QCOMPARE(samples.keyAt(1), 1.0);
    QCOMPARE(samples.valueAt(0, 1), 10.0);
    bool found = false;
    QCOMPARE(samples.keyRange(found), QCPRange(0, 2));
    QVERIFY(found);
    QCOMPARE(samples.valueRange(0, found), QCPRange(0, 20));
    QVERIFY(found);
    QCOMPARE(samples.findEnd(1.0), 3);
    QCOMPARE(samples->size(), 3);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::theHistogram1DBinsAreAPartHandle()
{
    QCustomPlot plot;
    auto histogram = plot.add<QCPHistogram>();
    histogram->setBinned({ 0, 1, 2 }, { { 3, 5 } });
    static_assert(std::is_same_v<decltype(histogram->histogram()), QCPHistogram1DOps>);
    static_assert(std::is_base_of_v<QCPPartHandle<QCPHistogram, const qcp::algo::Histogram1D>,
                                    QCPHistogram1DOps>);

    QCPHistogram1DOps bins = histogram->histogram();
    QVERIFY(bins);
    QCOMPARE(bins.owner(), histogram.get());
    QCOMPARE(bins.binCount(), 2);
    QCOMPARE(bins.edges(), (std::vector<double> { 0, 1, 2 }));
    QCOMPARE(bins.heights().size(), size_t(1));
    QCOMPARE(bins.heights()[0], (std::vector<double> { 3, 5 }));
    QVERIFY(!bins.scale().isLog());
    QCOMPARE(bins->edges.size(), size_t(3));
    QCOMPARE(gMisuses, 0);

    auto empty = plot.add<QCPHistogram>();
    QCPHistogram1DOps none = empty->histogram();
    QVERIFY(!none);
    QCOMPARE(none.owner(), empty.get());
    QCOMPARE(none.binCount(), 0);
    QCOMPARE(gMisuses, 1);
}

void TestHandle::partHandlesOfDeletedPlottablesReportOnce()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    auto plot = std::make_unique<QCustomPlot>();
    auto graph = plot->add<QCPGraph>();
    graph->setData(QVector<double> { 1, 2 }, QVector<double> { 3, 4 });
    auto map = plot->add<QCPColorMap>();
    map->setData(QCPColorMapData(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) }));
    auto map2 = plot->add<QCPColorMap>();
    map2->setData(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 0, 1, 0, 1, 1, 2, 1, 2 },
                  std::vector<double> { 1, 2, 3, 4, 5, 6, 7, 8 });
    auto histogram2d = plot->add<QCPHistogram2D>();
    histogram2d->setData(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    auto histogram = plot->add<QCPHistogram>();
    histogram->setBinned({ 0, 1, 2 }, { { 3, 5 } });

    auto source = graph->dataSource();
    auto drawn = graph->drawnDataSource();
    auto cells = map->data();
    auto map2Grid = map2->dataSource();
    auto samples = histogram2d->dataSource();
    auto bins = histogram->histogram();
    QVERIFY(source);
    QVERIFY(drawn);
    QVERIFY(cells);
    QVERIFY(map2Grid);
    QVERIFY(samples);
    QVERIFY(bins);

    plot.reset();
    QVERIFY(!source);
    QVERIFY(!drawn);
    QVERIFY(!cells);
    QVERIFY(!map2Grid);
    QVERIFY(!samples);
    QVERIFY(!bins);
    QCOMPARE(cells.get(), nullptr);
    QCOMPARE(cells.owner(), nullptr);
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    QCOMPARE(source.size(), 0);
    QCOMPARE(drawn.keyAt(0), 0.0);
    QCOMPARE(cells.keySize(), 0);
    QCOMPARE(map2Grid.xSize(), 0);
    QCOMPARE(samples.size(), 0);
    QCOMPARE(bins.binCount(), 0);
    cells.setCell(QCP::CellIndex { 0, 0 }, 1.0);
    source.setGapThreshold(0.5);
    QCOMPARE(test_misuse::calls.size(), size_t(8));
    QVERIFY2(test_misuse::calls[3].where.find("xSize") != std::string::npos,
             test_misuse::calls[3].where.c_str());
    QVERIFY2(test_misuse::calls[6].where.find("setCell") != std::string::npos,
             test_misuse::calls[6].where.c_str());
    QVERIFY2(test_misuse::calls[7].where.find("setGapThreshold") != std::string::npos,
             test_misuse::calls[7].where.c_str());
    QCOMPARE(test_misuse::calls[0].what,
             std::string("access through a part handle whose owner was deleted"));
}

void TestHandle::aCrossItemAnchorHandleKeepsTheAnchorsOwnItem()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto keeper = plot.add<QCPItemText>();
    auto doomed = plot.add<QCPItemText>();
    QCPItemPositionOps position = doomed->positions().first();
    position.setParentAnchor(keeper->anchor("topLeft"), false);
    QCPItemAnchorOps anchor = position.parentAnchor();
    QVERIFY(anchor);
    QCOMPARE(anchor.owner(), keeper.get());
    QCOMPARE(anchor.get(), static_cast<QCPItemAnchor*>(keeper->anchor("topLeft").get()));
    QCOMPARE(anchor.name(), QStringLiteral("topLeft"));

    doomed.remove();
    runDeferredDeletes(); // the item leaves at once and is freed after the removal
    QVERIFY(!position);
    QVERIFY(anchor);
    QCOMPARE(anchor.name(), QStringLiteral("topLeft"));
    QCOMPARE(anchor.pixelPosition(), keeper->anchor("topLeft").pixelPosition());
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    keeper.remove();
    runDeferredDeletes(); // the item leaves at once and is freed after the removal
    QVERIFY(!anchor);
    QVERIFY(anchor.name().isEmpty());
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("access through a part handle whose owner was deleted"));
}

void TestHandle::aSelectionDecoratorHandleFollowsItsReplacement()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    QCPSelectionDecoratorOps decorator = graph->selectionDecorator();
    QVERIFY(decorator);
    decorator.setPen(QPen(Qt::red));

    auto replacement = std::make_unique<QCPSelectionDecorator>();
    replacement->setBrush(QBrush(Qt::blue));
    QCPSelectionDecorator* replaced = replacement.get();
    graph->setSelectionDecorator(std::move(replacement));

    QCOMPARE(decorator.get(), replaced);
    QCOMPARE(decorator.get(), graph->selectionDecorator().get());
    QCOMPARE(decorator.brush().color(), QColor(Qt::blue));
    QVERIFY(decorator.pen().color() != QColor(Qt::red));
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestHandle::aColourMapDataHandleFollowsItsReplacement()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();
    map->setData(QCPColorMapData(QCP::GridSize { 2, 2 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 1) }));
    QCPColorMapDataOps cells = map->data();
    const QCPColorMapData* const address = cells.get();
    QVERIFY(cells);
    QCOMPARE(cells.keySize(), 2);
    QCOMPARE(cells.valueSize(), 2);

    QCPColorMapData replacement(QCP::GridSize { 3, 4 }, QCP::Extent { QCPRange(0, 2), QCPRange(0, 3) });
    replacement.setCell(QCP::CellIndex { 2, 3 }, 7.0);
    map->setData(replacement);

    QCOMPARE(cells.keySize(), 3);
    QCOMPARE(cells.valueSize(), 4);
    QCOMPARE(cells.cell(QCP::CellIndex { 2, 3 }), 7.0);
    QCOMPARE(cells.get(), address);

    // Arrays replace the cells: the handle stays good, on an empty grid.
    map->setData(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 }, std::vector<double>(4, 1.0));
    QCOMPARE(cells.get(), address);
    QVERIFY(cells.isEmpty());
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestHandle::aColourMapTakesACopyOfItsCells()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();

    const QCPColorMapData source(QCP::GridSize { 2, 3 }, QCP::Extent { QCPRange(0, 1), QCPRange(0, 2) });
    map->setData(source);
    QCOMPARE(map->data()->keySize(), 2);
    QCOMPARE(map->data()->valueSize(), 3);
    QVERIFY(map->data().get() != &source);
    QCOMPARE(map->data()->rawData(), source.rawData()); // shared, until one is edited
    map->data()->setCell(QCP::CellIndex { 1, 2 }, 7.0);
    QCOMPARE(map->data()->cell(QCP::CellIndex { 1, 2 }), 7.0);
    QCOMPARE(source.cell(QCP::CellIndex { 1, 2 }), 0.0);

    map->setData(*map->data().get()); // onto itself: nothing changes
    QCOMPARE(map->data()->cell(QCP::CellIndex { 1, 2 }), 7.0);
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestHandle::aDeadAxisIsRefusedByTheCacheAndTheBuilder()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect();
    QCPHandle<QCPAxis> key = rect->axis(QCPAxis::atBottom);
    QCPHandle<QCPAxis> value = rect->axis(QCPAxis::atLeft);
    key.remove();
    QVERIFY(!key);
    runDeferredDeletes(); // the axis leaves at once and is freed after the removal

    QVERIFY(!rect->system(key, value));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what, std::string("the key axis handle is dead"));

    const int before = plot.plottableCount();
    QVERIFY(!rect->add<QCPGraph>(key, value));
    QCOMPARE(plot.plottableCount(), before);
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QCOMPARE(test_misuse::calls[1].what, std::string("the key axis handle is dead"));

    rect->zoom(QRectF(0, 0, 10, 10), { key });
    QCOMPARE(test_misuse::calls.size(), size_t(3));
    QCOMPARE(test_misuse::calls[2].what, std::string("a passed axis was dead"));

    QVERIFY(!rect->system(QCPHandle<QCPAxis>(), value));
    QCOMPARE(test_misuse::calls.size(), size_t(4));
    QCOMPARE(test_misuse::calls[3].what, std::string("no key axis given"));
}

void TestHandle::aLegendQueryAnswersNothingForADeadPlottable()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    QCPHandle<QCPPlottable> graph = plot.add<QCPGraph>();
    QVERIFY(!plot.legend->itemWithPlottable(QCPHandle<QCPPlottable>()));
    QVERIFY(!plot.legend->hasItemWithPlottable(QCPHandle<QCPPlottable>()));
    graph.remove();
    runDeferredDeletes(); // the graph leaves at once and is freed after the removal
    QVERIFY(!graph);
    QVERIFY(!plot.legend->itemWithPlottable(graph));
    QVERIFY(!plot.legend->hasItemWithPlottable(graph));
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestHandle::anEmptyTakeSaysWhatIsMissing()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    QVERIFY(!plot.take(QCPHandle<QCPItem>()));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what, std::string("no object given"));

    QVERIFY(!plot.plotLayout()->take(QCPHandle<QCPLayoutElement>()));
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QCOMPARE(test_misuse::calls[1].what, std::string("no element given"));
}

void TestHandle::anOccupiedCellIsReportedOnce()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    QVERIFY(plot.plotLayout()->hasElement(0, 0));

    gDebugMessages = 0;
    const QtMessageHandler previous = qInstallMessageHandler(countDebug);
    QVERIFY(!plot.plotLayout()->addElement(
        0, 0, std::make_unique<QCPTextElement>(&plot, QStringLiteral("late"))));
    qInstallMessageHandler(previous);

    QCOMPARE(gDebugMessages, 0);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("that cell of the layout is taken — the element handed in was deleted"));
}

void TestHandle::aHandleOfADeletedPartStaysDead()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    auto inset = plot.axisRect()->addInset(QCP::AxisRatio{0.5, 0.05}, QCP::AxisRatio{0.9, 0.45});
    QVERIFY(inset);
    auto indicator = plot.axisRect()->zoomIndicator(inset);
    QVERIFY(indicator);
    QVERIFY(indicator->inset());
    inset.remove();
    QVERIFY(!indicator->inset());
    QVERIFY(!indicator->inset().isUnset());

    auto map = plot.add<QCPColorMap>();
    auto scale = plot.add<QCPColorScale>(1, 1);
    map->setColorScale(scale);
    QCOMPARE(map->colorScale().get(), scale.get());
    scale.remove();
    QVERIFY(!map->colorScale()); // the scale's death detaches the map: no scale, on purpose

    QCPHandle<QCPGrid> watching = plot.xAxis->grid();
    QVERIFY(watching);
    delete watching.get();
    QVERIFY(!plot.xAxis->gridIfExists());
    QVERIFY(!plot.xAxis->gridIfExists().isUnset());
}

// One rule per spelling: every liveness spelling agrees that a retired object names nothing live,
// and every identity spelling still names the object.
void TestHandle::aHandleSpellsLivenessAndIdentityTheSameWay()
{
    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    QCPGraph* const raw = graph.get();
    QVERIFY(raw);
    plot.removeGraph(graph);

    QVERIFY(!graph);
    QVERIFY(graph == nullptr);
    QVERIFY(nullptr == graph);
    QVERIFY(!(graph != nullptr));
    QVERIFY(graph.get() == nullptr);
    QVERIFY(static_cast<QCPGraph*>(graph) == nullptr);

    QVERIFY(graph.object() == raw);
    QVERIFY(graph.names(raw));
    QVERIFY(graph == raw);
    QVERIFY(!(graph != raw));
    QVERIFY(!graph.names(nullptr));

    // A handle is a key for the address it was made for, not for its liveness: while the object
    // exists, a retired handle keeps its hash and stays findable in a set. Once it is freed the
    // handle is still that key, found by its own dead copies, and a live handle to an object at the
    // reused address does not match it.
    QSet<QCPHandle<QCPGraph>> keys;
    keys.insert(graph);
    QVERIFY(keys.contains(graph));
    QVERIFY(keys.contains(QCPHandle<QCPGraph>(raw)));
    QCOMPARE(qHash(graph), qHash(QCPHandle<QCPGraph>(raw)));
    QVERIFY2(graph.identity() == raw, "a live handle keeps the address it was made for");
    runDeferredDeletes();
    QVERIFY2(!graph, "the graph outlived its deferred free");
    QCOMPARE(keys.size(), 1);
    QVERIFY2(keys.contains(graph), "a freed object's handle is still the key it was");
    QVERIFY2(keys.contains(QCPHandle<QCPGraph>(graph)), "a copy of the dead key finds it too");
    QCOMPARE(qHash(graph), qHash(QCPHandle<QCPGraph>(graph)));
    QVERIFY2(!(graph == QCPHandle<QCPGraph>()), "a freed key is not an empty handle");
    QVERIFY2(graph.identity() == raw, "the dead key kept its address");

    // Simulated address reuse: another graph already there, carrying the freed handle's identity,
    // as the allocator would hand it out. Same hash, still not the dead key.
    QCPHandle<QCPGraph> atTheReusedAddress = plot.addGraph();
    atTheReusedAddress.mIdentity = graph.mIdentity;
    QVERIFY(atTheReusedAddress);
    QVERIFY2(!(atTheReusedAddress == graph), "a live handle at the reused address is not the key");
    QVERIFY2(!keys.contains(atTheReusedAddress), "the set still holds the dead key alone");
}

// Identity is captured, never read back: a handle for a dying object and one for an object of
// another type made through as<U>() each differ from an empty handle, and two spellings of one
// object agree.
void TestHandle::handleIdentityIsKeptThroughDyingAndWrongCasts()
{
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    const QCPHandle<QCPGraph> graph = plot.addGraph();

    const QCPHandle<QCPTheme> wrongCast = graph.as<QCPTheme>();
    const QCPHandle<QCPTheme> sameWrongCast = graph.as<QCPTheme>();
    QVERIFY(!wrongCast.get());
    QVERIFY(!wrongCast.isUnset());
    QVERIFY2(!(wrongCast == QCPHandle<QCPTheme>()), "a failed cast is not an empty handle");
    QVERIFY(wrongCast == sameWrongCast);
    QCOMPARE(qHash(wrongCast), qHash(sameWrongCast));
    QVERIFY(wrongCast.identity() == graph.identity());

    bool askedWhileDying = false;
    bool dyingIsNotEmpty = false;
    QObject::connect(
        &graph->pipeline(), &QObject::destroyed, &plot,
        [&]
        {
            askedWhileDying = true;
            const QCPHandle<QCPGraph> dying(graph);
            dyingIsNotEmpty = dying.state() == qcp::HandleState::GoingAway
                              && !(dying == QCPHandle<QCPGraph>());
        },
        Qt::DirectConnection);

    delete graph.get();
    QVERIFY2(askedWhileDying, "the slot never ran inside the graph's teardown");
    QVERIFY2(dyingIsNotEmpty, "a handle for a dying object read as an empty one");
}

void TestHandle::anEmptyLegendIsNotTheDefaultOne()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    const int rows = plot.legend->itemCount();

    graph->addToLegend(QCPHandle<QCPLegend>());
    QCOMPARE(plot.legend->itemCount(), rows);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what, std::string("no legend given"));

    graph->removeFromLegend();
    QCOMPARE(plot.legend->itemCount(), rows - 1);
    graph->addToLegend(); // the argument-less form names the plot's legend
    QCOMPARE(plot.legend->itemCount(), rows);
}

void TestHandle::aPlotlessElementIsQuiet()
{
    gDebugMessages = 0;
    const QtMessageHandler previous = qInstallMessageHandler(countDebug);
    QCPAxisRect rect(nullptr, false);
    qInstallMessageHandler(previous);
    QCOMPARE(gDebugMessages, 0);
}

void TestHandle::aGraphDataSourceHandleFollowsItsData()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    graph->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 4, 5, 6 });
    QCPDataSourceOps<QCPGraph, QCPDataSource> source = graph->dataSource();
    QVERIFY(source);
    QCOMPARE(source.size(), 3);

    graph->setData(QVector<double> { 1, 2, 3, 4, 5 }, QVector<double> { 6, 7, 8, 9, 10 });

    QCOMPARE(source.size(), 5);
    QCOMPARE(source.valueAt(0, 4), 10.0);
    QCOMPARE(source.get(), graph->dataSource().get());
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestHandle::aColourMapSourceHandleFollowsItsData()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();
    map->setData(std::vector<double> { 0, 1, 2, 3 }, std::vector<double> { 0, 1, 0, 1, 1, 2, 1, 2 },
                 std::vector<double> { 1, 2, 3, 4, 5, 6, 7, 8 });
    QCPDataSource2DOps grid = map->dataSource();
    QVERIFY(grid);
    QCOMPARE(grid.xSize(), 4);

    map->setData(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 },
                 std::vector<double> { 5, 6, 7, 8 });

    QCOMPARE(grid.xSize(), 2);
    QCOMPARE(grid.zAt(0, 0), 5.0);
    QCOMPARE(grid.get(), map->dataSource().get());
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestHandle::aHistogram2DSourceHandleFollowsItsData()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto histogram = plot.add<QCPHistogram2D>();
    histogram->setData(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    const auto samples = histogram->dataSource();
    QVERIFY(samples);
    QCOMPARE(samples.size(), 2);

    histogram->setData(std::vector<double> { 0, 1, 2 }, std::vector<double> { 0, 1, 2 });

    QCOMPARE(samples.size(), 3);
    QCOMPARE(samples.valueAt(0, 2), 2.0);
    QCOMPARE(samples.get(), histogram->dataSource().get());
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestHandle::aHistogramBinsHandleFollowsTheNextPass()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto histogram = plot.add<QCPHistogram>();
    histogram->setBinned({ 0, 1, 2 }, { { 3, 5 } });
    QCPHistogram1DOps bins = histogram->histogram();
    QVERIFY(bins);
    QCOMPARE(bins.binCount(), 2);

    histogram->setBinned({ 0, 1, 2, 3 }, { { 1, 2, 3 } });

    QCOMPARE(bins.binCount(), 3);
    QCOMPARE(bins.heights().front().size(), size_t(3));
    QCOMPARE(bins.get(), histogram->histogram().get());
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestHandle::aParentAnchorHandleThatIsDeadChangesNothing()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto keeper = plot.add<QCPItemText>();
    auto doomed = plot.add<QCPItemText>();
    auto label = plot.add<QCPItemText>();
    QCPItemPositionOps at = label->positions().first();
    at.setParentAnchor(keeper->anchor("bottom"), false);
    QCPItemAnchorOps dead = doomed->anchor("topLeft");
    QVERIFY(dead);
    doomed.remove();
    runDeferredDeletes(); // the item leaves at once and is freed after the removal
    QVERIFY(!dead);
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    at.setParentAnchor(dead, false);
    at.setParentAnchorX(dead, false);
    at.setParentAnchorY(dead, false);

    QCOMPARE(test_misuse::calls.size(), size_t(3));
    QVERIFY2(test_misuse::calls[0].where.find("setParentAnchor") != std::string::npos,
             test_misuse::calls[0].where.c_str());
    QVERIFY2(test_misuse::calls[1].where.find("setParentAnchorX") != std::string::npos,
             test_misuse::calls[1].where.c_str());
    QVERIFY2(test_misuse::calls[2].where.find("setParentAnchorY") != std::string::npos,
             test_misuse::calls[2].where.c_str());
    QCOMPARE(at.parentAnchor().get(), static_cast<QCPItemAnchor*>(keeper->anchor("bottom").get()));
}

void TestHandle::anEmptyAnchorHandleDetachesThePosition()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto keeper = plot.add<QCPItemText>();
    auto label = plot.add<QCPItemText>();
    QCPItemPositionOps at = label->positions().first();
    at.setParentAnchor(keeper->anchor("top"), false);
    QVERIFY(at.parentAnchor());

    QCPItemAnchorOps nothing;
    at.setParentAnchor(nothing, false);

    QVERIFY(!at.parentAnchor());
    QCOMPARE(test_misuse::calls.size(), size_t(0));
}

void TestHandle::anEmptyPartHandleOnALiveOwnerHasItsOwnMessage()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto line = plot.add<QCPItemLine>();
    auto label = plot.add<QCPItemText>();
    QCPItemPositionOps at = label->positions().first();
    at.setParentAnchor(line->anchor("end"), false);

    QCPItemAnchorOps nothing(line.get(), static_cast<QCPItemAnchor*>(nullptr));
    QVERIFY(!nothing);
    QCOMPARE(nothing.get(), nullptr);
    QCOMPARE(nothing.owner(), line.get());
    QCOMPARE(test_misuse::calls.size(), size_t(0));

    QVERIFY(nothing.name().isEmpty());
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("access through a part handle whose owner has no such part"));

    at.setParentAnchor(nothing, false);
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QCOMPARE(at.parentAnchor().get(), static_cast<QCPItemAnchor*>(line->anchor("end").get()));
}

void TestHandle::aPartHandleIsNotAPointer()
{
    static_assert(!std::is_convertible_v<QCPColorMapDataOps, QCPColorMapData*>);
    static_assert(!std::is_convertible_v<QCPItemPositionOps, QCPItemPosition*>);
    static_assert(!std::is_convertible_v<QCPSelectionDecoratorOps, QCPSelectionDecorator*>);
    static_assert(
        !std::is_convertible_v<QCPDataSourceOps<QCPGraph, QCPDataSource>, QCPDataSource*>);
    static_assert(!std::is_convertible_v<QCPHistogram1DOps, const qcp::algo::Histogram1D*>);

    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    graph->setData(QVector<double> { 1, 2, 3 }, QVector<double> { 4, 5, 6 });
    QVERIFY(graph->selectionDecorator().get() != nullptr);
    QCOMPARE(graph->property("selectionDecorator").value<QCPSelectionDecorator*>(),
             graph->selectionDecorator().get());
    QCOMPARE(graph->selectionDecorator().get(), graph->selectionDecorator().get());

    auto replacement = std::make_unique<QCPSelectionDecorator>();
    QCPSelectionDecorator* replaced = replacement.get();
    graph->setSelectionDecorator(std::move(replacement));
    QCOMPARE(graph->property("selectionDecorator").value<QCPSelectionDecorator*>(), replaced);
    graph->setSelectionDecorator(nullptr);
    QCOMPARE(graph->property("selectionDecorator").value<QCPSelectionDecorator*>(), nullptr);
}

namespace
{
template <typename T>
concept QtHashable = requires(const T& value) { qHash(value); };
template <typename T>
concept StdHashable = requires(const T& value) { std::hash<T> { }(value); };
}

void TestHandle::partHandlesHaveNoHash()
{
    using PositionPart = QCPPartHandle<QCPItem, QCPItemPosition>;
    static_assert(QtHashable<QCPHandle<QCPItem>> && StdHashable<QCPHandle<QCPItem>>);
    static_assert(!QtHashable<PositionPart> && !StdHashable<PositionPart>);
    static_assert(!QtHashable<QCPItemPositionOps> && !StdHashable<QCPItemPositionOps>);
}

void TestHandle::aDrawnDataSourceHandleFollowsRebuiltBins()
{
    auto plot = std::make_unique<QCustomPlot>();
    plot->resize(400, 300);
    auto graph = plot->add<QCPGraph>();
    const int count = 200'000;
    std::vector<double> keys(static_cast<size_t>(count));
    std::vector<double> values(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        keys[static_cast<size_t>(i)] = i;
        values[static_cast<size_t>(i)] = std::sin(i * 0.001);
    }

    QSignalSpy finished(&graph->pipeline(), &QCPGraphPipeline::finished);
    plot->xAxis->setRange(0, count - 1);
    plot->yAxis->setRange(-1, 1);
    graph->setData(std::move(keys), std::move(values));
    plot->replot();
    QVERIFY(QTest::qWaitFor([&] { return finished.count() >= 1; }, 30'000));
    plot->replot();

    QCPDataSourceOps<QCPGraph, const QCPDataSource> drawn = graph->drawnDataSource();
    QVERIFY(drawn);
    QVERIFY2(drawn.size() < graph->dataSource().size(), "the test needs the L2 bins");
    const void* firstBins = drawn.get();
    const double firstKey = drawn.keyAt(0);
    QVERIFY(firstKey > 0.0);

    plot->xAxis->setRange(count * 3 / 4, count - 1); // the bins reach a view width around it
    plot->replot();

    QVERIFY(drawn.get() != firstBins);
    QVERIFY(drawn.keyAt(0) > firstKey);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::anAnchorHandleOfADyingItemReportsMisuse()
{
    auto plot = std::make_unique<QCustomPlot>();
    plot->resize(400, 300);
    auto doomed = plot->add<QCPItemLine>();
    auto follower = plot->add<QCPItemLine>();
    follower->start->setParentAnchor(doomed->start);

    QCPItemAnchorOps anchor = doomed->anchor("start");
    QCPItemPositionOps position = doomed->positions().first();
    QVERIFY(anchor && position);

    int reads = 0;
    QObject::connect(follower.get(), &QCPItem::changed, follower.get(),
                     [&]
                     {
                         ++reads;
                         Q_UNUSED(anchor.name());
                         Q_UNUSED(position.coords());
                     });

    delete doomed.get();

    QVERIFY(reads > 0);
    QCOMPARE(gMisuses, reads * 2);
}

void TestHandle::handleAsCast()
{
    QCustomPlot plot;
    QCPHandle<QCPPlottable> h(plot.addGraph());
    QVERIFY(h.as<QCPGraph>());
    QVERIFY(!h.as<QCPCurve>());
    QCPHandle<QCPPlottable> dead;
    QVERIFY(!dead.as<QCPGraph>());
}

void TestHandle::handleRemove()
{
    QCustomPlot plot;
    QCPHandle<QCPGraph> h(plot.addGraph());
    QCOMPARE(plot.plottableCount(), 1);
    h.remove();
    runDeferredDeletes(); // the graph leaves at once and is freed after the removal
    QVERIFY(!h);
    QCOMPARE(plot.plottableCount(), 0);
    h.remove();
    QCOMPARE(plot.plottableCount(), 0);
}

void TestHandle::deadHandleReportsMisuse()
{
    QCustomPlot plot;
    QCPHandle<QCPGraph> h(plot.addGraph());
    QCOMPARE(h.read(nullptr, nullptr).state(), qcp::HandleState::Live);
    QCOMPARE(gMisuses, 0);
    delete h.get();
    const auto read = h.read(nullptr, "the graph handle is dead");
    QVERIFY(read.refused());
    QCOMPARE(read.state(), qcp::HandleState::Gone);
    QCOMPARE(gMisuses, 1);
}

void TestHandle::aChainedSetterOnADeadHandleReportsTheSetter()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    graph.remove();
    runDeferredDeletes(); // the graph leaves at once and is freed after the removal
    graph.setName(QStringLiteral("x")).setVisible(false);
    QCOMPARE(test_misuse::calls.size(), size_t(2));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("call through a handle whose object was deleted"));
    const std::string& first = test_misuse::calls[0].where;
    QVERIFY2(first.find("setName") != std::string::npos, first.c_str());
    QVERIFY2(first.find("lambda") == std::string::npos, first.c_str());
    QVERIFY2(first.find("apply") == std::string::npos, first.c_str());
    QVERIFY2(test_misuse::calls[1].where.find("setVisible") != std::string::npos,
             test_misuse::calls[1].where.c_str());
}

void TestHandle::aGetterWhoseTargetWasDeletedChainsIntoOneMisuse()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto rect = plot.xAxis->axisRect();
    QVERIFY(rect);
    rect.remove();
    QVERIFY(!rect);
    runDeferredDeletes(); // the rect leaves at once and is freed after the removal
    rect.setVisible(false);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(test_misuse::calls[0].what,
             std::string("call through a handle whose object was deleted"));
    QVERIFY2(test_misuse::calls[0].where.find("setVisible") != std::string::npos,
             test_misuse::calls[0].where.c_str());
}

void TestHandle::anAxisGetterAndItsBaseGetterAgree()
{
    QCustomPlot plot;
    plot.xAxis2->linkTo(plot.xAxis);
    QCPAxisBase* base = plot.xAxis2;
    QVERIFY(base->linkSource());
    QCOMPARE(base->linkSource().get(), plot.xAxis2->linkSource().get());
    QCOMPARE(base->moveTarget().get(), plot.xAxis2->moveTarget().get());
    QCOMPARE(base->area().get(), plot.xAxis2->area().get());
    QCOMPARE(plot.xAxis2->linkSource().get(), plot.xAxis.get());
    QCOMPARE(plot.xAxis2->linkSource().setVisible(true).get(), plot.xAxis.get());

    QCPPolarArea* area = plot.add<QCPPolarArea>(1, 0).get();
    QVERIFY(area);
    QCPAxisBase* angular = area->angularAxis().get();
    QVERIFY(angular);
    QVERIFY(!angular->linkSource());
    QCOMPARE(angular->moveTarget().get(), static_cast<QCPAxisBase*>(area->angularAxis().get()));
    QCOMPARE(angular->area().get(), area->angularAxis()->area().get());
    QCOMPARE(area->angularAxis()->area().get(), static_cast<QCPArea*>(area));
    QCOMPARE(area->radialAxis(0)->area().get(), static_cast<QCPArea*>(area));
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aRefusalInsideAChangeNamesTheSetter()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    auto bars = plot.add<QCPErrorBars>();
    QCPHandle<QCPGraph> deadGraph;
    {
        const auto other = std::make_unique<QCustomPlot>();
        deadGraph = other->add<QCPGraph>();
    }
    bars.setDataPlottable(deadGraph);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    const std::string& where = test_misuse::calls[0].where;
    QVERIFY2(where.find("setDataPlottable") != std::string::npos, where.c_str());
    QVERIFY2(where.find("lambda") == std::string::npos, where.c_str());
}

void TestHandle::aRefusedLayerNamesTheOpsMethod()
{
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    QCustomPlot plot;
    plot.axisRect()->xAxis().setLayer(QStringLiteral("no such layer"));
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    const std::string& where = test_misuse::calls[0].where;
    QVERIFY2(where.find("QCPLayerableOps") != std::string::npos, where.c_str());
    QVERIFY2(where.find("setLayer") != std::string::npos, where.c_str());
    QVERIFY2(where.find("ops::setLayer") == std::string::npos, where.c_str());
    QVERIFY2(where.find("lambda") == std::string::npos, where.c_str());
}

void TestHandle::aGridHandleChains()
{
    QCustomPlot plot;
    plot.axisRect()
        ->xAxis()
        .grid()
        .setPen(QPen(Qt::red))
        .setSubGridPen(QPen(Qt::green))
        .setZeroLinePen(QPen(Qt::blue))
        .setSubGridVisible(true)
        .setAntialiasedSubGrid(true)
        .setAntialiasedZeroLine(false)
        .setVisible(true)
        .setLayer(QStringLiteral("grid"));
    const auto grid = plot.axisRect()->xAxis()->grid();
    QCOMPARE(grid->pen().color(), QColor(Qt::red));
    QCOMPARE(grid->subGridPen().color(), QColor(Qt::green));
    QCOMPARE(grid->zeroLinePen().color(), QColor(Qt::blue));
    QVERIFY(grid->subGridVisible());
    QVERIFY(grid->visible());
}

void TestHandle::aGridOfADeadAxisHandleReportsItsSetter()
{
    QCustomPlot plot;
    auto axis = plot.axisRect()->addAxis(QCPAxis::atTop);
    axis.remove();
    auto grid = axis.grid();
    QVERIFY(!grid);
    grid.setPen(QPen(Qt::red));
    QCOMPARE(gMisuses, 1);
}

void TestHandle::itemHandlesChainTheBaseSetPen()
{
    QCustomPlot plot;
    auto rect = plot.add<QCPItemRect>().setPen(QPen(Qt::red)).setBrush(QBrush(Qt::blue));
    static_assert(std::is_same_v<decltype(rect.setPen(QPen())), decltype(rect)>);
    QCOMPARE(rect->pen().color(), QColor(Qt::red));
    QCOMPARE(rect->brush().color(), QColor(Qt::blue));
}

void TestHandle::removeAxisThroughHandle()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect();
    const int before = rect->axisCount(QCPAxis::atRight);
    auto axis = rect->addAxis(QCPAxis::atRight);
    QPointer<QCPAxis> tracked = axis.get();
    QCOMPARE(rect->axisCount(QCPAxis::atRight), before + 1);
    axis.remove();
    QVERIFY(!axis);
    runDeferredDeletes(); // the axis leaves at once and is freed after the removal
    QVERIFY(!tracked);
    QCOMPARE(rect->axisCount(QCPAxis::atRight), before);
    plot.replot();
    QCOMPARE(gMisuses, 0);
}

void TestHandle::removeLayerThroughHandle()
{
    QCustomPlot plot;
    QVERIFY(plot.addLayer("extra", plot.layer("main")));
    auto graph = plot.add<QCPGraph>();
    QCPLayer* extra = plot.layer("extra");
    QVERIFY(extra);
    graph->setLayer(QCPHandle<QCPLayer>(extra));
    QCOMPARE(graph->layer(), extra);

    QCPHandle<QCPLayer> layer(extra);
    layer.remove();
    QVERIFY(!layer);
    QVERIFY(!plot.layer("extra"));
    QVERIFY(graph);
    QVERIFY(graph->layer() != extra);
    plot.replot();
    QCOMPARE(gMisuses, 0);

    // the plot keeps one layer: removing it is refused and the layer stays
    while (plot.layerCount() > 1)
        plot.removeLayer(plot.layer(plot.layerCount() - 1));
    QCOMPARE(plot.layerCount(), 1);
    QCPLayer* last = plot.layer(0);
    QCPHandle<QCPLayer> lastHandle(last);
    lastHandle.remove();
    QCOMPARE(gMisuses, 1);
    QVERIFY(lastHandle);
    QCOMPARE(plot.layerCount(), 1);
    QVERIFY(plot.layer(0) == last);

    // the plot API refuses it the same way: the rule lives in removeLayer, not in the handle
    plot.removeLayer(QCPHandle<QCPLayer>(last));
    QCOMPARE(gMisuses, 2);
    QCOMPARE(plot.layerCount(), 1);
    plot.replot();
}

void TestHandle::removeAxisRectThroughHandle()
{
    QCustomPlot plot;
    auto rect = plot.add<QCPAxisRect>(1, 0);
    QVERIFY(rect);
    QPointer<QCPAxis> axis(rect->axis(QCPAxis::atBottom));
    auto graph = plot.add<QCPGraph>();
    graph->setKeyAxis(QCPHandle<QCPAxis>(rect->axis(QCPAxis::atBottom)));
    graph->setValueAxis(QCPHandle<QCPAxis>(rect->axis(QCPAxis::atLeft)));
    QCOMPARE(graph->keyAxis(), rect->axis(QCPAxis::atBottom));

    rect.remove();
    QVERIFY(!rect);
    QVERIFY(!plot.plotLayout()->element(1, 0));
    runDeferredDeletes(); // the rect leaves at once and is freed after the removal
    QVERIFY(!axis);
    // The rect takes what is drawn in it, so the graph goes with it.
    runDeferredDeletes(); // the rect let its graph go at once; Qt frees it after the removal
    QVERIFY2(!graph, "the graph outlived the rect it was drawn in");
    QCOMPARE(gMisuses, 0);

    plot.replot();
}

void TestHandle::noRemoveOnWidgets()
{
    // A requires-expression on the call itself (`requires(QCPHandle<QCustomPlot> h) { h.remove();
    // }`) is a hard error on GCC and Clang, not false: a failed constraint is not SFINAE-friendly
    // inside a requires-expression. The concept behind remove() answers the same question.
    static_assert(!qcp::Removable<QCustomPlot>);
    static_assert(!qcp::Removable<QCPLayerable>);
    static_assert(qcp::Removable<QCPGraph>);
    static_assert(qcp::Removable<QCPAxis>);
    static_assert(qcp::Removable<QCPLayer>);
    static_assert(qcp::Removable<QCPAxisRect>);
    static_assert(qcp::Removable<QCPTextElement>);
    static_assert(qcp::Removable<QCPItemLine>);
}

void TestHandle::removeLooseLayoutElement()
{
    QCustomPlot plot;
    QCPHandle<QCPTextElement> loose(new QCPTextElement(&plot, "loose"));
    QVERIFY(loose);
    loose.remove();
    QVERIFY(!loose);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::removeLastAxisRectThenAddIsRefused()
{
    QCustomPlot plot;
    QCPHandle<QCPAxisRect> rect(plot.axisRect());
    rect.remove();
    QVERIFY(!rect);
    QCOMPARE(gMisuses, 0);
    QVERIFY(!plot.axisRect());
    QVERIFY(!plot.add<QCPGraph>());
    QCOMPARE(gMisuses, 1);
}

void TestHandle::axisAddedOnThePlotStacksOnItsSide()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect();
    QCPAxis* first = rect->axis(QCPAxis::atLeft);
    auto a = plot.axisRect()->addAxis(QCPAxis::atLeft).setLabel("B").setColor(Qt::red);
    QVERIFY(a);
    QCOMPARE(rect->axisCount(QCPAxis::atLeft), 2);
    QCOMPARE(a->label(), QStringLiteral("B"));
    QCOMPARE(a->labelColor(), QColor(Qt::red));
    QCOMPARE(a->basePen().color(), QColor(Qt::red));
    QCOMPARE(a->tickLabelColor(), QColor(Qt::red));
    plot.replot();
    QVERIFY2(a->offset() > first->offset(), "the second left axis stacks outside the first");
    QCOMPARE(gMisuses, 0);
}

void TestHandle::anAxisComesFromARect()
{
    QCustomPlot plot;
    plot.plotLayout()->clear();
    QVERIFY(!plot.axisRect());
    QCOMPARE(gMisuses, 0);
}

void TestHandle::colorKeepsPenWidthAndStyle()
{
    QCustomPlot plot;
    auto handle = plot.axisRect()->addAxis(QCPAxis::atLeft);
    QVERIFY(handle);
    handle->setBasePen(QPen(Qt::black, 3, Qt::DashLine));
    handle.setColor(Qt::blue);
    QCOMPARE(handle->basePen().color(), QColor(Qt::blue));
    QCOMPARE(handle->basePen().width(), 3);
    QCOMPARE(handle->basePen().style(), Qt::DashLine);
}

void TestHandle::aNullAxisInARangeListIsRefused()
{
    QCustomPlot plot;
    plot.axisRect()->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { QCPHandle<QCPAxis>() });
    QCOMPARE(gMisuses, 1);
    plot.axisRect()->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { QCPHandle<QCPAxis>() });
    QCOMPARE(gMisuses, 2);
}

void TestHandle::removeThroughAConstHandle()
{
    // brick-breaker's lambda reads the handle it removes: a const one removes like any other.
    QCustomPlot plot;
    const QCPHandle<QCPItemText> text = plot.add<QCPItemText>();
    QCOMPARE(plot.itemCount(), 1);
    text.remove();
    runDeferredDeletes(); // the item leaves at once and is freed after the removal
    QVERIFY(!text);
    QCOMPARE(plot.itemCount(), 0);
}

void TestHandle::axesChainTheirSetters()
{
    QCustomPlot plot;
    auto rect = plot.axisRect();
    rect.setFrame({ .ticks = false });

    const auto right
        = rect->addAxis(QCPAxis::atRight).setLabel(QStringLiteral("y2")).setRange(0.0, 1.0);
    QCOMPARE(right->label(), QStringLiteral("y2"));
    QCOMPARE(right->range().lower, 0.0);
    QCOMPARE(right->range().upper, 1.0);

    const QList<qcp::HandleFor<QCPAxis>> axes = rect->axes();
    QVERIFY(!axes.isEmpty());
    for (auto axis : axes)
        axis.setVisible(false);
    for (auto axis : rect->axes())
        QVERIFY(!axis->visible());

    QCOMPARE(rect->addAxes(QCPAxis::atLeft | QCPAxis::atTop).size(), 2);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::anInsetAlignmentTakesAHandle()
{
    QCustomPlot plot;
    auto layout = plot.axisRect()->insetLayout();
    const QCPHandle<QCPLayoutElement> text = layout->addElement(
        std::unique_ptr<QCPTextElement>(new QCPTextElement(&plot, QStringLiteral("inset"))),
        Qt::AlignTop);
    QVERIFY(text);
    const int index = layout->elementCount() - 1;
    layout->setInsetAlignment(text, Qt::AlignBottom);
    QCOMPARE(layout->insetAlignment(index), Qt::AlignBottom);
    QCOMPARE(gMisuses, 0);

    QCPHandle<QCPLayoutElement> dead;
    layout->setInsetAlignment(dead, Qt::AlignTop);
    QCOMPARE(gMisuses, 1);
    QCOMPARE(layout->insetAlignment(index), Qt::AlignBottom);
}

namespace
{
int inkIn(const QImage& image, const QRect& area)
{
    int ink = 0;
    for (int y = qMax(0, area.top()); y <= qMin(image.height() - 1, area.bottom()); ++y)
        for (int x = qMax(0, area.left()); x <= qMin(image.width() - 1, area.right()); ++x)
            if (qGray(image.pixel(x, y)) < 200)
                ++ink;
    return ink;
}
} // namespace

void TestHandle::gettersChainTheirSetters()
{
    QCustomPlot plot;
    auto rect = plot.axisRect();
    rect->setTitle(QStringLiteral("title"));
    rect->titleElement().setText(QStringLiteral("renamed"));
    QCOMPARE(rect->titleElement()->text(), QStringLiteral("renamed"));

    QVERIFY(plot.addGraph());
    plot.plottable(0)->keyAxis().setLabel(QStringLiteral("k"));
    QCOMPARE(plot.plottable(0)->keyAxis()->label(), QStringLiteral("k"));

    plot.legend->setTitle(QStringLiteral("legend"));
    plot.legend->titleElement().setText(QStringLiteral("keys"));
    QCOMPARE(plot.legend->titleElement()->text(), QStringLiteral("keys"));
    QCOMPARE(gMisuses, 0);
}

void TestHandle::everyGetterChainsItsOwnSetters()
{
    QCustomPlot plot;
    QCPAxisRect* rect = plot.axisRect().get();

    plot.xAxis->axisRect().setBackground(Qt::red);
    auto line = plot.add<QCPItemLine>();
    line->setClipAxisRect(QCPHandle<QCPAxisRect>(rect));
    line->start->axisRect().setBackground(Qt::red);
    line->clipAxisRect().setBackground(Qt::red);

    auto graph = plot.add<QCPGraph>();
    auto tracer = plot.add<QCPItemTracer>();
    tracer->follow(graph);
    tracer->target()->setName(QStringLiteral("traced"));
    plot.legend->item(0)->parentLegend().setVisible(true);
    rect->rangeDragAxis(Qt::Horizontal).setLabel(QStringLiteral("drag"));
    rect->rangeZoomAxis(Qt::Vertical).setLabel(QStringLiteral("zoom"));
    rect->addInset(QCP::AxisRatio{0, 0}, QCP::AxisRatio{0.5, 0.5}).setBackground(Qt::red);

    auto barsGroup = plot.add<QCPBarsGroup>();
    auto bars = plot.add<QCPBars>();
    bars->setBarsGroup(barsGroup);
    barsGroup->bars(0).setName(QStringLiteral("bar"));
    bars->barsGroup().setSpacing(3.0);
    auto above = plot.add<QCPBars>();
    above->moveAbove(bars);
    above->barBelow().setName(QStringLiteral("below"));
    bars->barAbove().setName(QStringLiteral("above"));

    auto group = plot.add<QCPPlottableGroup>(QStringLiteral("members"));
    group->addMember(QCPHandle<QCPPlottable>(graph.get()));
    graph->group().setName(QStringLiteral("group"));
    QCPPlottableGroupLegendItem* row = nullptr;
    for (int i = 0; i < plot.legend->itemCount() && !row; ++i)
        row = qobject_cast<QCPPlottableGroupLegendItem*>(plot.legend->item(i).get());
    QVERIFY(row);
    row->group().setName(QStringLiteral("renamed"));

    auto area = plot.add<QCPPolarArea>(1, 0);
    area->radialAxis(0)->angularAxis().setAngle(QCP::Degrees { 10.0 });

    plot.graph(0).setName(QStringLiteral("first"));
    plot.graph().setName(QStringLiteral("last"));

    graph->addData(5.0, 5.0);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    plot.replot();
    QCPDataLocator locator;
    locator.setPlottable(graph);
    QVERIFY(locator.locate(graph->coordsToPixels(5.0, 5.0)));
    locator.plottable().setName(QStringLiteral("located"));
    locator.hitPlottable().setName(QStringLiteral("hit"));

    line->parentLayerable().setVisible(true);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aNewAxisPaintsOnTheFirstReplot()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    auto rect = plot.axisRect();
    rect->yAxis().setRange(0, 1);
    QVERIFY(plot.addGraph());
    plot.replot();
    const int marginBefore = rect->outerRect().right() - rect->rect().right();

    rect->addAxis(QCPAxis::atRight).setRange(0, 1);
    plot.replot();
    const int marginAfter = rect->outerRect().right() - rect->rect().right();
    QVERIFY2(marginAfter > marginBefore, "the new axis took no margin on its first replot");

    const QImage image = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage().convertToFormat(QImage::Format_ARGB32);
    const QRect band(rect->rect().right() + 1, rect->rect().top(), marginAfter - 2,
                     rect->rect().height());
    QVERIFY2(inkIn(image, band) > 20, "the new axis drew nothing on its first replot");
}

void TestHandle::thePlotOwnershipTakesHandles()
{
    static_assert(aPlotTakesNoRawOwnershipArgument<QCustomPlot>());

    QCustomPlot plot;
    QCOMPARE(gMisuses, 0);

    const QCPHandle<QCPTheme> original = plot.theme();
    QVERIFY(original);
    QCPHandle<QCPTheme> doomedTheme(new QCPTheme(&plot));
    delete doomedTheme.get();
    plot.setTheme(doomedTheme);
    QCOMPARE(gMisuses, 1);
    QCOMPARE(plot.theme(), original);
    plot.setTheme(nullptr);
    QVERIFY(plot.theme());
    QCOMPARE(gMisuses, 1);

    const QCPHandle<QCPSelectionRect> rect = plot.selectionRect();
    QVERIFY(rect);
    QCPHandle<QCPSelectionRect> doomedRect(new QCPSelectionRect(&plot));
    delete doomedRect.get();
    plot.setSelectionRect(QCPHandle<QCPSelectionRect>(doomedRect));
    QCOMPARE(gMisuses, 2);
    QCOMPARE(plot.selectionRect(), rect);
    plot.setSelectionRect(nullptr);
    QVERIFY(!plot.selectionRect());
    QCOMPARE(gMisuses, 2);

    const auto graph = plot.addGraph(plot.xAxis, plot.yAxis2);
    QVERIFY(graph);
    QVERIFY(graph->keyAxis() == plot.xAxis.get());
    QVERIFY(plot.hasPlottable(graph));
    const auto group = plot.addPlottableGroup(QStringLiteral("members"));
    QVERIFY(group);
    plot.removePlottableGroup(group);
    plot.removeGraph(graph);
    QVERIFY(!plot.hasPlottable(graph));
    QCOMPARE(gMisuses, 2);
    plot.removeGraph(graph);
    // The graph is retired, not dead: a removal asked twice is quiet.
    QCOMPARE(gMisuses, 2);
    runDeferredDeletes();
    // A freed graph is reported: a handle that reads Gone names nothing this plot can remove.
    plot.removeGraph(graph);
    QCOMPARE(gMisuses, 3);

    const auto item = plot.add<QCPItemText>();
    QVERIFY(plot.hasItem(item));
    plot.removeItem(item);
    QVERIFY(!plot.hasItem(item));
    plot.removeItem(item);
    // The item is retired, not dead: a removal asked twice is quiet.
    QCOMPARE(gMisuses, 3);
    runDeferredDeletes();
    plot.removeItem(item);
    QCOMPARE(gMisuses, 4);

    QVERIFY(plot.addLayer(QStringLiteral("extra"), nullptr));
    plot.setCurrentLayer(plot.layer(QStringLiteral("extra")));
    plot.moveLayer(plot.layer(QStringLiteral("extra")), plot.layer(QStringLiteral("main")));
    QVERIFY(plot.layer(QStringLiteral("extra"))->index() > plot.layer(QStringLiteral("main"))->index());
    const QCPHandle<QCPLayer> extra = plot.layer(QStringLiteral("extra"));
    QVERIFY(extra);
    plot.removeLayer(extra);
    plot.setCurrentLayer(extra);
    // The layer is retired, not dead: asking for it is quiet.
    QCOMPARE(gMisuses, 4);
    runDeferredDeletes();
    plot.setCurrentLayer(extra);
    QCOMPARE(gMisuses, 5);
}

void TestHandle::thePlottableWiringTakesHandles()
{
    static_assert(aPlottableTakesNoRawWiringArgument<QCPGraph>());
    static_assert(aPlottableTakesNoRawWiringArgument<QCPPlottable>());
    static_assert(aPlottableTakesNoRawSchedulerArgument<QCPPlottable>());

    QCustomPlot plot;
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    QVERIFY(graph->keyAxis() == plot.xAxis.get());
    QCOMPARE(gMisuses, 0);

    QCPHandle<QCPAxis> deadAxis;
    QCPHandle<QCPCoordinateSystem> deadSystem;
    QCPHandle<QCPLayerable> deadDependent;
    QCPHandle<QCPLegend> deadLegend;
    QCPHandle<QCPPipelineScheduler> deadScheduler;
    {
        QCustomPlot other;
        deadAxis = other.xAxis;
        const QCPHandle<QCPGraph> otherGraph = other.addGraph();
        deadSystem = otherGraph->system();
        deadDependent = otherGraph;
        deadLegend = other.legend;
        deadScheduler = other.pipelineScheduler();
    }
    QVERIFY(!deadAxis);
    QVERIFY(!deadSystem);
    QVERIFY(!deadDependent);
    QVERIFY(!deadLegend);
    QVERIFY(!deadScheduler);

    graph->setKeyAxis(QCPHandle<QCPAxis>(deadAxis));
    QCOMPARE(gMisuses, 1);
    QVERIFY(graph->keyAxis() == plot.xAxis.get());
    graph->setKeyAxis(nullptr);
    QCOMPARE(gMisuses, 1);
    QVERIFY(!graph->keyAxis());
    graph->setKeyAxis(QCPHandle<QCPAxis>(plot.xAxis));
    QVERIFY(graph->keyAxis() == plot.xAxis.get());

    graph->setValueAxis(QCPHandle<QCPAxis>(deadAxis));
    QCOMPARE(gMisuses, 2);
    QVERIFY(graph->valueAxis() == plot.yAxis.get());
    graph->setValueAxis(QCPHandle<QCPAxis>(plot.yAxis2));
    QVERIFY(graph->valueAxis() == plot.yAxis2.get());

    const QCPHandle<QCPCoordinateSystem> systemBefore = graph->system();
    QVERIFY(systemBefore);

    graph->setSystem(deadSystem);
    QCOMPARE(gMisuses, 3);
    QVERIFY(graph->system() == systemBefore.get());
    graph->setSystem(nullptr);
    QVERIFY(!graph->system());
    graph->setSystem(systemBefore);
    QVERIFY(graph->system() == systemBefore.get());

    const auto tracer = plot.add<QCPItemTracer>();
    graph->addDependent(tracer);
    graph->removeDependent(tracer);
    graph->addDependent(deadDependent);
    QCOMPARE(gMisuses, 4);
    graph->removeDependent(deadDependent);
    QCOMPARE(gMisuses, 5);

    QCPPlottable& wiring = *graph.get();
    wiring.setPipelineScheduler(deadScheduler);
    QCOMPARE(gMisuses, 6);
    wiring.setPipelineScheduler(nullptr);
    QCOMPARE(gMisuses, 6);

    const QCPHandle<QCPLegend> legend = plot.legend;
    graph->removeFromLegend(legend);
    QVERIFY(!plot.legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph.get())));
    graph->addToLegend(legend);
    QVERIFY(plot.legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph.get())));
    graph->addToLegend(deadLegend);
    QCOMPARE(gMisuses, 7);
    graph->removeFromLegend(deadLegend);
    QCOMPARE(gMisuses, 8);
    graph->removeFromLegend(legend);
}

void TestHandle::theAxisPlacementTakesHandles()
{
    static_assert(aPlottableOpsTakesNoRawPlacementArgument<QCPGraphOps<QCPGraph>>());
    static_assert(theFreePlacementOpsTakeNoRawArgument<QCPPlottable>());

    QCustomPlot plot;
    QCPGraphOps<QCPGraph> graph = plot.addGraph();
    const QCPHandle<QCPAxis> keyBefore = graph->keyAxis();
    const QCPHandle<QCPAxis> valueBefore = graph->valueAxis();
    QVERIFY(keyBefore && valueBefore);

    QCPHandle<QCPAxis> deadAxis;
    QCPHandle<QCPAxisRect> deadRect;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadAxis = other->xAxis;
        deadRect = other->axisRect();
    }
    QVERIFY(!deadAxis);
    QVERIFY(!deadRect);

    qcp::ops::setAxes(*graph, deadAxis, valueBefore);
    QCOMPARE(gMisuses, 1);
    QVERIFY(graph->keyAxis() == keyBefore.get());
    graph.setAxes(keyBefore, deadAxis);
    QCOMPARE(gMisuses, 2);
    QVERIFY(graph->valueAxis() == valueBefore.get());

    qcp::ops::setAxes(*graph, nullptr, nullptr);
    QCOMPARE(gMisuses, 3);

    const QCPHandle<QCPAxisRect> rect = plot.axisRect();
    graph.setAxisRect(rect);
    QCOMPARE(gMisuses, 3);
    QVERIFY(graph->keyAxis() == rect.get()->axis(QCPAxis::atBottom));
    QVERIFY(graph->valueAxis() == rect.get()->axis(QCPAxis::atLeft));

    graph.setAxisRect(deadRect);
    QCOMPARE(gMisuses, 4);
    QVERIFY(graph->keyAxis() == rect.get()->axis(QCPAxis::atBottom));
    qcp::ops::setAxisRect(*graph, deadRect);
    QCOMPARE(gMisuses, 5);
    QVERIFY(graph->valueAxis() == rect.get()->axis(QCPAxis::atLeft));
}

void TestHandle::theAxisRectInteractionTakesHandles()
{
    static_assert(anAxisRectTakesNoRawInteractionArgument<QCPAxisRect>());
    qcp::setMisuseHandler(recordWhat);

    QCustomPlot plot;
    const QCPHandle<QCPAxisRect> rect = plot.axisRect();
    QCPHandle<QCPAxis> deadAxis;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadAxis = other->xAxis;
    }
    QVERIFY(!deadAxis);

    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { plot.xAxis, plot.yAxis });
    QCOMPARE(gMisuses, 0);
    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { deadAxis, plot.yAxis });
    QCOMPARE(gMisuses, 1);
    QCOMPARE(qcp::pointers(rect->rangeDragAxes(Qt::Horizontal)),
             (QList<QCPAxis*> { plot.xAxis.get() }));

    rect->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { plot.xAxis, plot.yAxis });
    rect->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { QCPHandle<QCPAxis>(), deadAxis });
    QCOMPARE(gMisuses, 2);
    QCOMPARE(qcp::pointers(rect->rangeZoomAxes(Qt::Vertical)),
             (QList<QCPAxis*> { plot.yAxis.get() }));

    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { QCPHandle<QCPAxis>(), plot.xAxis });
    QCOMPARE(gMisuses, 3);
    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { deadAxis, plot.xAxis });
    QCOMPARE(gMisuses, 4);
    QCOMPARE(qcp::pointers(rect->rangeDragAxes(Qt::Horizontal)),
             (QList<QCPAxis*> { plot.xAxis.get() }));

    rect->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { plot.xAxis },
                           QList<QCPHandle<QCPAxis>> { deadAxis });
    QCOMPARE(gMisuses, 5);
    QVERIFY(lastWhere().contains(QStringLiteral("setRangeZoomAxes")));
    QCOMPARE(qcp::pointers(rect->rangeZoomAxes(Qt::Vertical)),
             (QList<QCPAxis*> { plot.yAxis.get() }));

    const int axesBefore = rect.get()->axes().size();
    rect->removeAxis(deadAxis);
    QCOMPARE(gMisuses, 6);
    QCOMPARE(rect.get()->axes().size(), axesBefore);
    rect->removeAxis(QCPHandle<QCPAxis>());
    QCOMPARE(gMisuses, 7);
    QCOMPARE(lastWhat(), QStringLiteral("no axis given"));

    const QCPHandle<QCPAxis> spare = rect->addAxis(QCPAxis::atLeft);
    rect->removeAxis(spare);
    QCOMPARE(rect.get()->axes().size(), axesBefore);
}

void TestHandle::theAxisLinkTakesHandles()
{
    static_assert(anAxisTakesNoRawLinkArgument<QCPAxis>());
    static_assert(axisOpsTakeNoRawLinkArgument<QCPAxisOps<QCPAxis>>());

    QCustomPlot plot;
    plot.resize(200, 200);
    QCPHandle<QCPAxis> deadAxis;
    {
        auto other = std::make_unique<QCustomPlot>();
        other->resize(200, 200);
        deadAxis = other->yAxis;
    }
    QVERIFY(!deadAxis);

    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 4);

    plot.xAxis2->linkTo(deadAxis);
    QCOMPARE(gMisuses, 1);
    QVERIFY(!plot.xAxis2->linkSource());

    plot.xAxis2->linkTo(nullptr);
    QCOMPARE(gMisuses, 2);
    QVERIFY(!plot.xAxis2->linkSource());

    plot.xAxis2->linkTo(plot.xAxis);
    QCOMPARE(gMisuses, 2);
    QVERIFY(plot.xAxis2->linkSource() == plot.xAxis.get());
    plot.xAxis2->unlink();

    QCPAxisOps<QCPAxis> ops(plot.xAxis2.get());
    ops.linkTo(deadAxis);
    QCOMPARE(gMisuses, 3);
    QVERIFY(!plot.xAxis2->linkSource());
    ops.linkTo(plot.xAxis);
    QCOMPARE(gMisuses, 3);
    QVERIFY(plot.xAxis2->linkSource() == plot.xAxis.get());
    plot.xAxis2->unlink();

    const QCPRange before = plot.xAxis->range();
    plot.xAxis->setScaleRatio(deadAxis);
    QCOMPARE(gMisuses, 4);
    QCOMPARE(plot.xAxis->range(), before);
    QVERIFY(!plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull()); // lays the axes out: without it the rects still have no size
    const double ownPixels = plot.xAxis->axisRect()->width();
    const double otherPixels = plot.yAxis->axisRect()->height();
    QVERIFY(ownPixels > 0.0);
    QVERIFY(otherPixels > 0.0);
    plot.xAxis->setScaleRatio(plot.yAxis);
    QCOMPARE(gMisuses, 4);
    QVERIFY(
        std::abs(plot.xAxis->range().size() - plot.yAxis->range().size() * ownPixels / otherPixels)
        < 1e-9);
}

namespace
{
// A hook that this batch made protected stays hidden: only the base class calls it, never a
// user holding the object.
template <typename Plottable>
constexpr bool plottableHooksAreHidden()
{
    return !requires(Plottable& plottable, QCPCoordinateSystem* system) {
        plottable.setSystemRaw(system);
    } && !requires(Plottable& plottable, QCPLegend* legend) { plottable.doAddToLegend(legend); }
    && !requires(const Plottable& plottable, QCPLegend* legend) {
           plottable.doRemoveFromLegend(legend);
       } && !requires(Plottable& plottable, QCPPipelineScheduler* scheduler) {
           plottable.doSetPipelineScheduler(scheduler);
       };
}

} // namespace

void TestHandle::aPlottableKeepsItsHooksHidden()
{
    static_assert(plottableHooksAreHidden<QCPPlottable>());
    static_assert(plottableHooksAreHidden<QCPGraph>());
    static_assert(plottableHooksAreHidden<QCPColorMapped>());
    static_assert(plottableHooksAreHidden<QCPPolarGraph>());
    static_assert(plottableHooksAreHidden<QCPIntervals>());
}

void TestHandle::aRangeAxisListWithADeadEntryChangesNothing()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    QCPHandle<QCPAxis> deadAxis;
    {
        auto other = std::make_unique<QCustomPlot>();
        other->resize(200, 200);
        deadAxis = other->xAxis;
    }
    QVERIFY(!deadAxis);

    QCPAxisRect* rect = plot.axisRect();
    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { plot.xAxis, plot.yAxis });
    rect->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { plot.xAxis, plot.yAxis });
    QCOMPARE(gMisuses, 0);

    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { plot.yAxis, deadAxis });
    QCOMPARE(gMisuses, 1);
    QCOMPARE(qcp::pointers(rect->rangeDragAxes(Qt::Horizontal)),
             (QList<QCPAxis*> { plot.xAxis.get() }));
    QCOMPARE(qcp::pointers(rect->rangeDragAxes(Qt::Vertical)),
             (QList<QCPAxis*> { plot.yAxis.get() }));

    rect->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { plot.xAxis },
                           QList<QCPHandle<QCPAxis>> { plot.yAxis, deadAxis });
    QCOMPARE(gMisuses, 2);
    QCOMPARE(qcp::pointers(rect->rangeZoomAxes(Qt::Horizontal)),
             (QList<QCPAxis*> { plot.xAxis.get() }));
    QCOMPARE(qcp::pointers(rect->rangeZoomAxes(Qt::Vertical)),
             (QList<QCPAxis*> { plot.yAxis.get() }));
}

void TestHandle::aHandleKeepsItsDeadStateThroughACast()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    const QCPHandle<QCPTheme> themeBefore = plot.theme();

    QCPHandle<QCPTheme> deadTheme;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadTheme = other->theme();
    }
    QVERIFY(!deadTheme);
    QVERIFY(!deadTheme.isUnset());
    QVERIFY(!deadTheme.as<QCPTheme>());
    QVERIFY(!deadTheme.as<QCPTheme>().isUnset());
    plot.setTheme(deadTheme.as<QCPTheme>());
    QCOMPARE(gMisuses, 1);
    QVERIFY(plot.theme() == themeBefore.get());

    const QCPHandle<QCPGraph> graph = plot.addGraph();
    QVERIFY(!graph.as<QCPTheme>());
    QVERIFY(!graph.as<QCPTheme>().isUnset());
    plot.setTheme(graph.as<QCPTheme>());
    QCOMPARE(gMisuses, 2);
    QVERIFY(plot.theme() == themeBefore.get());

    const QCPHandle<QCPAxis> none;
    QVERIFY(none.as<QCPAxis>().isUnset());
}

void TestHandle::anEmptyHandleIsNotADeadOne()
{
    qcp::setMisuseHandler(recordWhat);
    QCustomPlot plot;
    plot.resize(200, 200);
    const QCPHandle<QCPTheme> themeBefore = plot.theme();

    plot.setTheme(nullptr);
    QCOMPARE(gMisuses, 0);
    plot.setTheme(themeBefore);
    plot.setSelectionRect(nullptr);
    QCOMPARE(gMisuses, 0);

    plot.removePlottable(QCPHandle<QCPPlottable>());
    QCOMPARE(gMisuses, 1);
    QCOMPARE(lastWhat(), QStringLiteral("no plottable given"));
    plot.removePlottableGroup(QCPHandle<QCPPlottableGroup>());
    QCOMPARE(gMisuses, 2);
    QCOMPARE(lastWhat(), QStringLiteral("no plottable group given"));
    plot.removeGraph(QCPHandle<QCPGraph>());
    QCOMPARE(gMisuses, 3);
    QCOMPARE(lastWhat(), QStringLiteral("no graph given"));
    plot.removeItem(QCPHandle<QCPItem>());
    QCOMPARE(gMisuses, 4);
    QCOMPARE(lastWhat(), QStringLiteral("no item given"));
    plot.removeLayer(QCPHandle<QCPLayer>());
    QCOMPARE(gMisuses, 5);
    QCOMPARE(lastWhat(), QStringLiteral("no layer given"));
    plot.moveLayer(QCPHandle<QCPLayer>(), plot.layer(QStringLiteral("main")));
    QCOMPARE(gMisuses, 6);
    QCOMPARE(lastWhat(), QStringLiteral("no layer given"));
    plot.moveLayer(plot.layer(QStringLiteral("main")), QCPHandle<QCPLayer>());
    QCOMPARE(gMisuses, 7);
    QCOMPARE(lastWhat(), QStringLiteral("no other layer given"));
    plot.axisRect()->removeAxis(QCPHandle<QCPAxis>());
    QCOMPARE(gMisuses, 8);
    QCOMPARE(lastWhat(), QStringLiteral("no axis given"));
    auto graph = plot.addGraph();
    graph->removeDependent(QCPHandle<QCPLayerable>());
    QCOMPARE(gMisuses, 9);
    QCOMPARE(lastWhat(), QStringLiteral("no dependent given"));
    graph->removeFromLegend(QCPHandle<QCPLegend>());
    QCOMPARE(gMisuses, 10);
    QCOMPARE(lastWhat(), QStringLiteral("no legend given"));
    QCOMPARE(plot.plottableCount(), 1);
    qcp::setMisuseHandler(record);
}

void TestHandle::aRemovedAxisLeavesTheRangeLists()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    QCPAxisRect* rect = plot.axisRect();
    const QCPHandle<QCPAxis> second = rect->addAxis(QCPAxis::atLeft);
    const QCPHandle<QCPAxis> third = rect->addAxis(QCPAxis::atLeft);
    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { plot.yAxis, second });
    rect->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { plot.yAxis, second });
    QCOMPARE(gMisuses, 0);

    rect->removeAxis(second);
    QCOMPARE(qcp::pointers(rect->rangeDragAxes(Qt::Vertical)),
             (QList<QCPAxis*> { plot.yAxis.get() }));
    QCOMPARE(qcp::pointers(rect->rangeZoomAxes(Qt::Vertical)),
             (QList<QCPAxis*> { plot.yAxis.get() }));

    const QList<QCPHandle<QCPAxis>> drag { plot.yAxis, third };
    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { plot.xAxis }, drag);
    QCOMPARE(gMisuses, 0);
    QCOMPARE(qcp::pointers(rect->rangeDragAxes(Qt::Vertical)), qcp::pointers(drag));
    QCOMPARE(qcp::pointers(rect->rangeDragAxes(Qt::Horizontal)),
             (QList<QCPAxis*> { plot.xAxis.get() }));
}

void TestHandle::aDeletedAxisLeavesNoRangeAxis()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    QCPAxisRect* rect = plot.axisRect();
    const QCPHandle<QCPAxis> second = rect->addAxis(QCPAxis::atLeft);
    const QCPHandle<QCPAxis> third = rect->addAxis(QCPAxis::atLeft);
    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { plot.yAxis, second });
    rect->setRangeZoomAxes(QList<QCPHandle<QCPAxis>> { plot.yAxis, second, third });
    QCOMPARE(gMisuses, 0);

    delete second.get(); // not removeAxis: every delete takes the shared path
    QCOMPARE(qcp::pointers(rect->rangeDragAxes(Qt::Vertical)),
             (QList<QCPAxis*> { plot.yAxis.get() }));
    QCOMPARE(qcp::pointers(rect->rangeZoomAxes(Qt::Vertical)),
             (QList<QCPAxis*> { plot.yAxis.get(), third.get() }));
    QCOMPARE(rect->rangeDragAxis(Qt::Vertical).get(), plot.yAxis.get());

    rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { plot.yAxis, third });
    QCOMPARE(gMisuses, 0);
    QCOMPARE(qcp::pointers(rect->rangeDragAxes(Qt::Vertical)),
             (QList<QCPAxis*> { plot.yAxis.get(), third.get() }));

    QCustomPlot fresh;
    fresh.resize(200, 200);
    QCPAxisRect* untouched = fresh.axisRect();
    QCOMPARE(untouched->rangeDragAxis(Qt::Horizontal).get(),
             untouched->rangeDragAxes(Qt::Horizontal).first().get());
    QCOMPARE(untouched->rangeZoomAxis(Qt::Vertical).get(),
             untouched->rangeZoomAxes(Qt::Vertical).first().get());
}

void TestHandle::aGetterKeepsTheDeadStateOfItsTheme()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    QCustomPlot other;
    other.resize(200, 200);
    const QCPHandle<QCPTheme> otherTheme = other.theme();

    plot.setTheme(QCPTheme::dark(&plot));
    const QCPHandle<QCPTheme> theme = plot.theme();
    QVERIFY(theme);
    delete theme.get();
    QVERIFY(!plot.theme());
    QVERIFY(!plot.theme().isUnset());
    other.setTheme(plot.theme());
    QCOMPARE(gMisuses, 1);
    QCOMPARE(other.theme().get(), otherTheme.get());

    const QCPHandle<QCPSelectionRect> rect(new QCPSelectionRect(&plot));
    plot.setSelectionRect(rect);
    delete rect.get();
    QVERIFY(!plot.selectionRect());
    QVERIFY(!plot.selectionRect().isUnset());
}

void TestHandle::anAxisRatioNeedsALiveAxis()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    plot.xAxis->setRange(0, 10);
    plot.yAxis->setRange(0, 10);
    QVERIFY(!plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    const QCPRange before = plot.yAxis->range();

    plot.yAxis->setScaleRatio(nullptr);
    QCOMPARE(gMisuses, 1);
    QCOMPARE(plot.yAxis->range(), before);

    plot.yAxis->setScaleRatio(QCPHandle<QCPAxis>());
    QCOMPARE(gMisuses, 2);
    QCOMPARE(plot.yAxis->range(), before);
}

void TestHandle::aPositionTakesHandles()
{
    static_assert(aPositionTakesNoRawPlacementArgument<QCPItemPosition>());
    static_assert(positionOpsTakeNoRawPlacementArgument<QCPItemPositionOps>());

    QCustomPlot plot;
    plot.resize(200, 200);
    auto line = plot.add<QCPItemLine>();
    QCPItemPosition* start = line->position("start").get();
    const QCPHandle<QCPCoordinateSystem> systemBefore = start->system();
    const QCPHandle<QCPArea> areaBefore = start->area();
    QVERIFY(systemBefore && areaBefore);

    QCPHandle<QCPCoordinateSystem> deadSystem;
    QCPHandle<QCPArea> deadArea;
    QCPHandle<QCPAxis> deadKeyAxis;
    QCPHandle<QCPAxis> deadValueAxis;
    QCPHandle<QCPAxisRect> deadRect;
    {
        auto other = std::make_unique<QCustomPlot>();
        other->resize(200, 200);
        auto otherLine = other->add<QCPItemLine>();
        deadSystem = otherLine->position("start")->system();
        deadArea = otherLine->position("start")->area();
        deadKeyAxis = other->xAxis;
        deadValueAxis = other->yAxis;
        deadRect = other->axisRect();
    }
    QVERIFY(!deadSystem && !deadArea && !deadKeyAxis && !deadValueAxis && !deadRect);

    start->setSystem(deadSystem);
    QCOMPARE(gMisuses, 1);
    QVERIFY(start->system() == systemBefore.get());
    start->setAxes(deadKeyAxis, deadValueAxis);
    QCOMPARE(gMisuses, 2);
    QVERIFY(start->keyAxis() == plot.xAxis.get());
    start->setAxisRect(deadRect);
    QCOMPARE(gMisuses, 3);
    QVERIFY(start->area() == areaBefore.get());
    start->setArea(deadArea);
    QCOMPARE(gMisuses, 4);
    QVERIFY(start->area() == areaBefore.get());

    line->position("start").setArea(deadArea);
    QCOMPARE(gMisuses, 5);
    QVERIFY(start->area() == areaBefore.get());

    start->setArea(nullptr);
    QVERIFY(!start->area());
    start->setArea(areaBefore);
    QVERIFY(start->area() == areaBefore.get());
    start->setAxes(nullptr, nullptr);
    QVERIFY(!start->keyAxis() && !start->valueAxis());
    QCOMPARE(gMisuses, 5);
}

void TestHandle::anItemClipTakesHandles()
{
    static_assert(anItemTakesNoRawClipArgument<QCPItem>());

    QCustomPlot plot;
    plot.resize(200, 200);
    auto line = plot.add<QCPItemLine>();
    const QCPHandle<QCPArea> areaBefore = line->clipArea();
    QVERIFY(areaBefore);

    QCPHandle<QCPArea> deadArea;
    QCPHandle<QCPAxisRect> deadRect;
    {
        auto other = std::make_unique<QCustomPlot>();
        other->resize(200, 200);
        auto otherLine = other->add<QCPItemLine>();
        deadArea = otherLine->clipArea();
        deadRect = other->axisRect();
    }
    QVERIFY(!deadArea && !deadRect);

    line->setClipArea(deadArea);
    QCOMPARE(gMisuses, 1);
    QVERIFY(line->clipArea() == areaBefore.get());
    line->setClipAxisRect(deadRect);
    QCOMPARE(gMisuses, 2);
    QVERIFY(line->clipArea() == areaBefore.get());

    line->setClipArea(nullptr);
    QVERIFY(!line->clipArea());
    line->setClipArea(areaBefore);
    QVERIFY(line->clipArea() == areaBefore.get());
    QCOMPARE(gMisuses, 2);
}

void TestHandle::aTracerTakesAHandleGraph()
{
    static_assert(aTracerTakesNoRawGraphArgument<QCPItemTracer>());

    QCustomPlot plot;
    plot.resize(200, 200);
    auto traced = plot.addGraph();
    traced->setData(std::vector<double>{ 0, 1 },
                    std::vector<std::vector<double>>{ { 0, 1 }, { 2, 3 } });
    auto tracer = plot.add<QCPItemTracer>();
    tracer->follow(traced, 1);
    QCOMPARE(gMisuses, 0);
    QVERIFY(tracer->target() == traced.get());

    QCPHandle<QCPGraph> deadGraph;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadGraph = other->addGraph();
    }
    QVERIFY(!deadGraph);

    tracer->follow(deadGraph);
    QCOMPARE(gMisuses, 1);
    QVERIFY(tracer->target() == traced.get());
    tracer->follow(nullptr);
    QVERIFY(!tracer->target());
    QCOMPARE(gMisuses, 1);
}

// A slot on the graph pipeline's destroyed() runs while the meta-object still says QCPGraph, so the
// graph still answers as its own type: a tracer asked to follow it then must refuse the dying graph
// quietly -- nothing stored, no targetChanged, no misuse -- rather than take a half-updated link.
void TestHandle::aTracerRefusesAGraphWhosePipelineIsDying()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    auto graph = plot.addGraph();
    auto tracer = plot.add<QCPItemTracer>();
    const QSignalSpy changes(tracer.get(), &QCPItemTracer::targetChanged);

    bool asked = false;
    bool stored = true;
    connect(&graph->pipeline(), &QObject::destroyed, &plot, [&] {
        asked = true;
        tracer->follow(graph);
        stored = tracer->target() != nullptr;
    }, Qt::DirectConnection);

    delete graph.get();

    QVERIFY2(asked, "the slot never ran while the graph's pipeline was being destroyed");
    QVERIFY2(!stored, "a dying graph was stored by the tracer");
    QCOMPARE(changes.count(), 0);
    QCOMPARE(gMisuses, 0);
}

// A slot on the group runs inside ~QCPPlottable, once the graph's own level is gone: a tracer that
// follows another, live graph must keep it. The dying graph is not "no graph", so the call is not
// follow(nullptr).
void TestHandle::aTracerKeepsItsGraphWhenADyingGraphIsHandedIn()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    auto followed = plot.addGraph();
    followed->setData(QVector<double>{0, 1}, QVector<double>{0, 1});
    auto dying = plot.addGraph();
    auto tracer = plot.add<QCPItemTracer>();
    tracer->follow(followed);
    QVERIFY(tracer->target() == followed.get());
    const QSignalSpy changes(tracer.get(), &QCPItemTracer::targetChanged);

    auto group = plot.addPlottableGroup(QStringLiteral("dying"));
    group->addMember(dying);
    bool asked = false;
    bool kept = false;
    connect(group.get(), &QCPPlottableGroup::membersChanged, &plot, [&] {
        asked = true;
        tracer->follow(dying);
        kept = tracer->target() == followed.get();
    });

    delete dying.get();

    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(kept, "a dying graph took the place of the graph the tracer follows");
    QCOMPARE(changes.count(), 0);
    QVERIFY(tracer->target() == followed.get());
    QCOMPARE(gMisuses, 0);
}

// The same window for a bars plottable: a slot on a plottable group runs inside ~QCPPlottable, once
// the bars has left its own type and while it is still tearing down. A bars group that is handed
// that dying bars must answer quietly -- no member added, no misuse, nothing dereferenced -- whether
// it is asked to append it or to insert it.
void TestHandle::aBarsGroupRefusesADyingBarsWhenAppending()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    auto group = plot.add<QCPBarsGroup>();
    auto live = plot.add<QCPBars>();
    auto dying = plot.add<QCPBars>();
    group->append(live);
    QCOMPARE(group->size(), 1);

    auto plottables = plot.addPlottableGroup(QStringLiteral("dying"));
    plottables->addMember(dying);
    bool asked = false;
    bool containsDying = true;
    connect(plottables.get(), &QCPPlottableGroup::membersChanged, &plot, [&] {
        asked = true;
        group->append(dying);
        containsDying = group->contains(dying);
    });

    delete dying.get();

    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(!containsDying, "a dying bars was added to the group");
    QCOMPARE(group->size(), 1);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aBarsGroupRefusesADyingBarsWhenInserting()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    auto group = plot.add<QCPBarsGroup>();
    auto live = plot.add<QCPBars>();
    auto dying = plot.add<QCPBars>();
    group->append(live);

    auto plottables = plot.addPlottableGroup(QStringLiteral("dying"));
    plottables->addMember(dying);
    bool asked = false;
    bool containsDying = true;
    connect(plottables.get(), &QCPPlottableGroup::membersChanged, &plot, [&] {
        asked = true;
        group->insert(0, dying);
        containsDying = group->contains(dying);
    });

    delete dying.get();

    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(!containsDying, "a dying bars was inserted into the group");
    QCOMPARE(group->size(), 1);
    QCOMPARE(gMisuses, 0);
}

// Stacking too: a dying bar is not "no bar". Asking a live bar to stack on it must leave the live
// bar where it is, instead of taking it out of the stack it is in.
void TestHandle::aDyingBarDoesNotUnstackALiveOneAbove()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    auto base = plot.add<QCPBars>();
    auto live = plot.add<QCPBars>();
    auto dying = plot.add<QCPBars>();
    live->moveAbove(base);
    QVERIFY(live->barBelow().get() == base.get() && live->barAbove().get() == nullptr);

    auto plottables = plot.addPlottableGroup(QStringLiteral("dying"));
    plottables->addMember(dying);
    bool asked = false;
    bool kept = false;
    connect(plottables.get(), &QCPPlottableGroup::membersChanged, &plot, [&] {
        asked = true;
        live->moveAbove(dying);
        kept = live->barBelow().get() == base.get() && live->barAbove().get() == nullptr;
    });

    delete dying.get();

    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(kept, "a dying bar took a live bar out of its stack");
    QVERIFY(live->barBelow().get() == base.get() && live->barAbove().get() == nullptr);
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aDyingBarDoesNotUnstackALiveOneBelow()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    auto base = plot.add<QCPBars>();
    auto live = plot.add<QCPBars>();
    auto dying = plot.add<QCPBars>();
    live->moveAbove(base);
    QVERIFY(live->barBelow().get() == base.get() && live->barAbove().get() == nullptr);

    auto plottables = plot.addPlottableGroup(QStringLiteral("dying"));
    plottables->addMember(dying);
    bool asked = false;
    bool kept = false;
    connect(plottables.get(), &QCPPlottableGroup::membersChanged, &plot, [&] {
        asked = true;
        live->moveBelow(dying);
        kept = live->barBelow().get() == base.get() && live->barAbove().get() == nullptr;
    });

    delete dying.get();

    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QVERIFY2(kept, "a dying bar took a live bar out of its stack");
    QVERIFY(live->barBelow().get() == base.get() && live->barAbove().get() == nullptr);
    QCOMPARE(gMisuses, 0);
}

// The plot's own removers used to take a handle of the more specific type, and the round-19 change
// broke that upcast: a dying graph reached through a QCPHandle<QCPGraph> was converted into a dead
// QCPHandle<QCPPlottable> and reported as misuse. Both removers must stay quiet in that window.
void TestHandle::aDyingGraphIsRemovedQuietly()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    auto graph = plot.addGraph();
    auto group = plot.addPlottableGroup(QStringLiteral("dying"));
    group->addMember(graph);
    bool asked = false;
    connect(group.get(), &QCPPlottableGroup::membersChanged, &plot, [&] {
        asked = true;
        plot.removeGraph(graph);
        plot.removePlottable(graph);
    });

    delete graph.get();

    QVERIFY2(asked, "the slot never ran while the plottable was being destroyed");
    QCOMPARE(plot.plottableCount(), 0);
    QCOMPARE(gMisuses, 0);
}

// The quiet answers above must not swallow the live misuse: a handle that names nothing, and a
// live object of another plot, are still reported on the same calls.
void TestHandle::aLiveMisuseOnTheBarCallsIsStillReported()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    auto group = plot.add<QCPBarsGroup>();
    auto bars = plot.add<QCPBars>();
    group->append(bars);
    QCOMPARE(gMisuses, 0);

    QCPHandle<QCPBars> deadBars;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadBars = other->add<QCPBars>();
    }
    QVERIFY(!deadBars);

    group->append(deadBars);
    QCOMPARE(gMisuses, 1);
    group->insert(0, deadBars);
    QCOMPARE(gMisuses, 2);
    bars->moveAbove(deadBars);
    QCOMPARE(gMisuses, 3);
    bars->moveBelow(deadBars);
    QCOMPARE(gMisuses, 4);
    QCOMPARE(group->size(), 1);
    QVERIFY(bars->barAbove().get() == nullptr && bars->barBelow().get() == nullptr);

    QCustomPlot other;
    other.resize(200, 200);
    auto foreign = other.add<QCPBars>();
    group->append(foreign);
    QCOMPARE(gMisuses, 5);
    bars->moveAbove(foreign);
    QCOMPARE(gMisuses, 6);
    QCOMPARE(group->size(), 1);
}

void TestHandle::aLiveMisuseOnThePlotRemoversIsStillReported()
{
    QCustomPlot plot;
    plot.resize(200, 200);
    auto graph = plot.addGraph();
    QCOMPARE(gMisuses, 0);

    QCPHandle<QCPGraph> deadGraph;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadGraph = other->addGraph();
    }
    QVERIFY(!deadGraph);
    plot.removeGraph(deadGraph);
    QCOMPARE(gMisuses, 1);

    QCustomPlot other;
    other.resize(200, 200);
    auto foreign = other.addGraph();
    plot.removeGraph(foreign);
    QCOMPARE(gMisuses, 2);
    plot.removePlottable(foreign);
    QCOMPARE(gMisuses, 3);
    QCOMPARE(plot.plottableCount(), 1);
}

void TestHandle::aDataLocatorTakesHandles()
{
    static_assert(aLocatorTakesNoRawPlottable<QCPDataLocator>());

    QCustomPlot plot;
    plot.resize(200, 200);
    auto graph = plot.addGraph();
    graph->addData(1.0, 2.0);
    graph->addData(2.0, 3.0);
    QCPDataLocator locator;
    locator.setPlottable(graph);
    QCOMPARE(gMisuses, 0);
    QVERIFY(locator.plottable() == graph.get());

    QCPHandle<QCPGraph> deadGraph;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadGraph = other->addGraph();
    }
    QVERIFY(!deadGraph);

    locator.setPlottable(deadGraph);
    QCOMPARE(gMisuses, 1);
    QVERIFY2(locator.plottable() == graph.get(), "a dead handle replaced the held plottable");

    QVERIFY(!locator.locateAtKey(deadGraph, 1.0));
    QCOMPARE(gMisuses, 2);
    QVERIFY2(locator.plottable() == graph.get(), "a refused lookup changed the held plottable");

    QVERIFY(locator.locateAtKey(graph, 1.0));
    locator.setPlottable(nullptr);
    QVERIFY(!locator.plottable());
    QCOMPARE(gMisuses, 2);
}

void TestHandle::anAlignmentGroupTakesHandles()
{
    static_assert(anAlignmentGroupTakesNoRawMember<QCPAlignmentGroup, QCPLayoutElement>());

    QCustomPlot plot;
    plot.resize(300, 200);
    auto rect = plot.axisRect();
    QPointer<QCPAlignmentGroup> group
        = QCPAlignmentGroup::create({ QCPHandle<QCPLayoutElement>(rect) });
    QVERIFY(group);
    QCOMPARE(group->elements().size(), 1);
    QCOMPARE(gMisuses, 0);

    QCPHandle<QCPLayoutElement> deadElement;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadElement = other->axisRect();
    }
    QVERIFY(!deadElement);

    group->add(deadElement);
    QCOMPARE(gMisuses, 1);
    QCOMPARE(group->elements().size(), 1);

    group->remove(deadElement);
    QCOMPARE(gMisuses, 2);
    QCOMPARE(group->elements().size(), 1);
    QVERIFY(group);

    QVERIFY(!QCPAlignmentGroup::create({ QCPHandle<QCPLayoutElement>(deadElement) }));
    QCOMPARE(gMisuses, 3);

    group->add(nullptr);
    QCOMPARE(gMisuses, 4);
    QCOMPARE(group->elements().size(), 1);

    group->remove(rect);
    QCOMPARE(group->elements().size(), 0);
    QCOMPARE(gMisuses, 4);
}

void TestHandle::aBarsGroupTakesHandles()
{
    static_assert(aBarsPlottableTakesNoRawBarsArgument<QCPBars>());
    static_assert(aBarsGroupTakesNoRawBarsArgument<QCPBarsGroup>());

    QCustomPlot plot;
    plot.resize(200, 200);
    auto group = plot.add<QCPBarsGroup>();
    auto bars = plot.add<QCPBars>();
    group->append(bars);
    QCOMPARE(group->size(), 1);
    QVERIFY(group->contains(bars));
    QCOMPARE(gMisuses, 0);

    QCPHandle<QCPBars> deadBars;
    QCPHandle<QCPBarsGroup> deadGroup;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadBars = other->add<QCPBars>();
        deadGroup = other->add<QCPBarsGroup>();
    }
    QVERIFY(!deadBars);
    QVERIFY(!deadGroup);

    group->append(deadBars);
    QCOMPARE(gMisuses, 1);
    QCOMPARE(group->size(), 1);
    group->insert(0, deadBars);
    QCOMPARE(gMisuses, 2);
    QCOMPARE(group->size(), 1);
    group->remove(deadBars);
    QCOMPARE(gMisuses, 3);
    QCOMPARE(group->size(), 1);
    QVERIFY2(!group->contains(deadBars), "a dead handle names no member");
    QCOMPARE(gMisuses, 3);

    bars->setBarsGroup(deadGroup);
    QCOMPARE(gMisuses, 4);
    QVERIFY(bars->barsGroup() == group.get());
    bars->moveBelow(deadBars);
    QCOMPARE(gMisuses, 5);
    bars->moveAbove(deadBars);
    QCOMPARE(gMisuses, 6);

    bars->setBarsGroup(nullptr);
    QVERIFY(!bars->barsGroup());
    QCOMPARE(group->size(), 0);
    QCOMPARE(gMisuses, 6);
}

namespace
{
//! A plottable whose colour scale an ops handle names.
template <typename Mapped>
constexpr bool aColorMappedTakesNoRawColorScale()
{
    return !requires(Mapped& mapped, QCPColorScale* scale) { mapped.setColorScale(scale); };
}
} // namespace

void TestHandle::aColorMappedTakesHandles()
{
    static_assert(aColorMappedTakesNoRawColorScale<QCPColorMap>(),
                  "a colour map's colour scale is a handle");
    static_assert(aColorMappedTakesNoRawColorScale<QCPGraph>(),
                  "a graph's colour scale is a handle");
    static_assert(aColorMappedTakesNoRawColorScale<QCPColorMapped>(),
                  "QCPColorMapped::setColorScale is virtual and takes a handle");

    QCustomPlot plot;
    auto map = plot.add<QCPColorMap>();
    QCPColorScale* scale = new QCPColorScale(&plot);
    QCPHandle<QCPColorScale> deadScale;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadScale = new QCPColorScale(other.get());
    }
    QVERIFY(!deadScale);

    const QCPColorScale* const before = map->colorScale().get();
    map->setColorScale(deadScale);
    QCOMPARE(gMisuses, 1);
    QCOMPARE(map->colorScale().get(), before);

    map->setColorScale(QCPHandle<QCPColorScale>(scale));
    QVERIFY(map->colorScale() == scale);
    map->setColorScale(nullptr);
    QVERIFY(!map->colorScale());
    QCOMPARE(gMisuses, 1);

    auto graph = plot.add<QCPGraph>();
    graph->setColorScale(deadScale.as<QCPColorScale>());
    QCOMPARE(gMisuses, 2);
    QVERIFY(!graph->colorScale());
}

namespace
{
//! A plottable that is handed the plottable it belongs to.
template <typename Bars>
constexpr bool anErrorBarsTakesNoRawDataPlottable()
{
    return !requires(Bars& bars, QCPPlottable* plottable) { bars.setDataPlottable(plottable); };
}

//! A group whose members are plottables.
template <typename Group>
constexpr bool aPlottableGroupTakesNoRawMember()
{
    return !requires(Group& group, QCPPlottable* plottable) {
        group.addMember(plottable);
        group.removeMember(plottable);
    };
}

//! A polar area that lists its radial axes.
template <typename Area>
constexpr bool aPolarAreaTakesNoRawRadialAxis()
{
    return !requires(Area& area, QCPPolarAxisRadial* axis) {
        area.addRadialAxis(axis);
        area.removeRadialAxis(axis);
    };
}

//! A legend, which owns the rows it lists.
template <typename Legend>
constexpr bool aLegendTakesNoRawItem()
{
    return !requires(Legend& legend, QCPLegendItem* item) {
        legend.addItem(item);
        legend.removeItem(item);
        legend.hasItem(item);
    };
}

//! A polar grid, drawn against a radial axis.
template <typename Grid>
constexpr bool aPolarGridTakesNoRawRadialAxis()
{
    return !requires(Grid& grid, QCPPolarAxisRadial* axis) { grid.setRadialAxis(axis); };
}
} // namespace

void TestHandle::anErrorBarsAndAGroupTakeHandles()
{
    static_assert(anErrorBarsTakesNoRawDataPlottable<QCPErrorBars>(),
                  "error bars name their data plottable by a handle");
    static_assert(aPlottableGroupTakesNoRawMember<QCPPlottableGroup>(),
                  "a plottable group takes member handles");

    QCustomPlot plot;
    auto graph = plot.add<QCPGraph>();
    auto bars = plot.add<QCPErrorBars>();
    auto group = plot.add<QCPPlottableGroup>(QStringLiteral("members"));
    QCPHandle<QCPPlottable> deadPlottable;
    {
        auto other = std::make_unique<QCustomPlot>();
        deadPlottable = other->add<QCPGraph>().get();
    }
    QVERIFY(!deadPlottable);

    bars->setDataPlottable(graph);
    QVERIFY(bars->dataPlottable() == graph.get());
    bars->setDataPlottable(deadPlottable);
    QCOMPARE(gMisuses, 1);
    QVERIFY2(bars->dataPlottable() == graph.get(), "a dead handle leaves the data plottable");
    bars->setDataPlottable(nullptr);
    QVERIFY(!bars->dataPlottable());

    group->addMember(graph);
    QCOMPARE(group->members().size(), 1);
    group->addMember(deadPlottable);
    QCOMPARE(gMisuses, 2);
    QCOMPARE(group->members().size(), 1);
    // The group's handle forwards: the class setter names the refusal, once.
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    group->addMember(deadPlottable);
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(QString::fromStdString(test_misuse::calls.front().what),
             QStringLiteral("the plottable handle is dead"));
    qcp::setMisuseHandler(record);
    group->addMember(QCPHandle<QCPPlottable>());
    QCOMPARE(gMisuses, 3);
    QCOMPARE(group->members().size(), 1);
    group->removeMember(deadPlottable);
    QCOMPARE(gMisuses, 4);
    QCOMPARE(group->members().size(), 1);
    group->removeMember(QCPHandle<QCPPlottable>());
    QCOMPARE(gMisuses, 5);
    QCOMPARE(group->members().size(), 1);
    group->removeMember(graph);
    QCOMPARE(group->members().size(), 0);
    QCOMPARE(gMisuses, 5);
}

void TestHandle::thePolarAxesTakeHandles()
{
    static_assert(aPolarAreaTakesNoRawRadialAxis<QCPPolarArea>(),
                  "a polar area lists radial axis handles");
    static_assert(aPolarGridTakesNoRawRadialAxis<QCPPolarGrid>(),
                  "a polar grid names its radial axis by a handle");

    QCustomPlot plot;
    plot.plotLayout()->clear();
    QCPPolarArea* const area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(area)));
    const int axesBefore = area->radialAxisCount();
    QCPHandle<QCPPolarAxisRadial> deadRadial;
    {
        const auto other = std::make_unique<QCustomPlot>();
        other->plotLayout()->clear();
        auto* const otherArea = new QCPPolarArea(other.get());
        QVERIFY(other->plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(otherArea)));
        deadRadial = otherArea->radialAxis().get();
    }
    QVERIFY(!deadRadial);

    QVERIFY(!area->addRadialAxis(deadRadial));
    QCOMPARE(gMisuses, 1);
    QCOMPARE(area->radialAxisCount(), axesBefore);

    area->removeRadialAxis(deadRadial);
    QCOMPARE(gMisuses, 2);
    QCOMPARE(area->radialAxisCount(), axesBefore);

    area->removeRadialAxis(QCPHandle<QCPPolarAxisRadial>());
    QCOMPARE(gMisuses, 3);
    QCOMPARE(area->radialAxisCount(), axesBefore);

    const QCPPolarAxisRadial* const gridAxisBefore = area->grid()->radialAxis().get();
    area->grid()->setRadialAxis(deadRadial);
    QCOMPARE(gMisuses, 4);
    QVERIFY2(area->grid()->radialAxis() == gridAxisBefore, "a dead handle leaves the grid axis");

    const auto added = area->addRadialAxis();
    QVERIFY(added);
    QCOMPARE(area->radialAxisCount(), axesBefore + 1);
    QCOMPARE(gMisuses, 4);

    area->grid()->setRadialAxis(nullptr);
    QVERIFY(!area->grid()->radialAxis());
    QCOMPARE(gMisuses, 4);

    area->removeRadialAxis(added);
    QCOMPARE(area->radialAxisCount(), axesBefore);

    // Another area's radial axis is alive and not this area's: taking it is reported, and the
    // handle answers empty like one this area already holds.
    QCustomPlot otherPlot;
    otherPlot.plotLayout()->clear();
    auto* const otherArea = new QCPPolarArea(&otherPlot);
    QVERIFY(otherPlot.plotLayout()->addElement(0, 0, std::unique_ptr<QCPPolarArea>(otherArea)));
    const QCPHandle<QCPPolarAxisRadial> foreign = otherArea->radialAxis();
    QVERIFY(foreign);
    QVERIFY(!area->addRadialAxis(foreign));
    QCOMPARE(gMisuses, 5);
    QCOMPARE(area->radialAxisCount(), axesBefore);
    QVERIFY(!area->addRadialAxis(QCPHandle<QCPPolarAxisRadial>(area->radialAxis().get())));
    QCOMPARE(gMisuses, 5);
}

void TestHandle::aLegendTakesItemHandles()
{
    static_assert(aLegendTakesNoRawItem<QCPLegend>(), "a legend lists item handles");

    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    auto graph = plot.add<QCPGraph>();
    QCPLegend& legend = *plot.legend;
    QCPHandle<QCPLegendItem> deadItem;
    {
        const auto other = std::make_unique<QCustomPlot>();
        auto otherGraph = other->add<QCPGraph>();
        QCPHandle<QCPLegendItem> item = other->legend->addItem(
            std::make_unique<QCPPlottableLegendItem>(other->legend.get(), otherGraph.get()));
        QVERIFY(item);
        deadItem = item;
    }
    QVERIFY(!deadItem);

    auto item = legend.addItem(std::make_unique<QCPPlottableLegendItem>(&legend, graph.get()));
    QVERIFY(item);
    QCOMPARE(legend.itemCount(), 1);

    QVERIFY(!legend.addItem(std::unique_ptr<QCPLegendItem>()));
    QCOMPARE(gMisuses, 1);
    QCOMPARE(legend.itemCount(), 1);

    legend.removeItem(deadItem);
    QCOMPARE(gMisuses, 2);
    QCOMPARE(legend.itemCount(), 1);

    legend.removeItem(QCPHandle<QCPLegendItem>());
    QCOMPARE(gMisuses, 3);
    QCOMPARE(legend.itemCount(), 1);

    QVERIFY2(!legend.hasItem(deadItem), "a dead handle lists no item");
    QCOMPARE(gMisuses, 3);

    legend.removeItem(item);
    QCOMPARE(legend.itemCount(), 0);
    QCOMPARE(gMisuses, 3);
}

void TestHandle::aLayoutTakesElementOwnership()
{
    static_assert(aLayoutTakesNoRawElement<QCPLayout>(), "a layout removes an element by handle");
    static_assert(aGridTakesNoRawElement<QCPLayoutGrid>(), "a grid adopts an element");
    static_assert(anInsetTakesNoRawElement<QCPLayoutInset>(), "an inset adopts an element");

    QCustomPlot plot;
    const QCPHandle<QCPLayoutGrid> grid = plot.plotLayout();
    QCOMPARE(grid->elementCount(), 1); // the plot's own axis rect

    const auto added = grid->addElement(1, 0, std::make_unique<QCPTextElement>(&plot, "a"));
    QVERIFY(added);
    QCOMPARE(grid->elementCount(), 2);
    QVERIFY2(grid->element(1, 0) == added.get(), "the grid gives the element a cell");

    QVERIFY(!grid->addElement(0, 1, std::unique_ptr<QCPLayoutElement>()));
    QCOMPARE(gMisuses, 1);
    QCOMPARE(grid->elementCount(), 2);

    QCPHandle<QCPLayoutElement> deadElement;
    {
        const auto other = std::make_unique<QCustomPlot>();
        deadElement = other->plotLayout()->addElement(
            0, 1, std::make_unique<QCPTextElement>(other.get(), "b"));
    }
    QVERIFY(!deadElement);

    grid->remove(deadElement);
    QCOMPARE(gMisuses, 2);
    QCOMPARE(grid->elementCount(), 2);

    grid->remove(QCPHandle<QCPLayoutElement>());
    QCOMPARE(gMisuses, 3);
    QCOMPARE(grid->elementCount(), 2);

    auto refused = std::make_unique<QCPTextElement>(&plot, "c");
    const QPointer<QCPTextElement> refusedWatcher(refused.get());
    QVERIFY2(!grid->addElement(1, 0, std::move(refused)),
             "an occupied cell takes no second element");
    QCOMPARE(gMisuses, 4);
    QVERIFY2(refusedWatcher.isNull(), "a refused element is deleted, not handed back");
    QCOMPARE(grid->elementCount(), 2);

    // A handle moves an element this plot already owns: out of its cell, into the new one.
    const auto moved = grid->addElement(1, 1, added);
    QVERIFY(moved);
    QVERIFY2(grid->element(1, 1) == added.get(), "the move put the element in the new cell");
    QVERIFY2(!grid->element(1, 0), "the move emptied the old cell");
    const auto blocker = grid->addElement(1, 2, std::make_unique<QCPTextElement>(&plot, "block"));
    QVERIFY(blocker);
    QVERIFY(!grid->addElement(1, 2, added));
    QCOMPARE(gMisuses, 5);
    QVERIFY2(grid->element(1, 1) == added.get(), "a refused move leaves the element where it was");

    QVERIFY(!grid->addElement(0, 1, QCPHandle<QCPLayoutElement>()));
    QCOMPARE(gMisuses, 6);
    QVERIFY(!grid->addElement(0, 1, deadElement));
    QCOMPARE(gMisuses, 7);

    QCustomPlot neighbour;
    const QCPHandle<QCPLayoutElement> foreign = neighbour.plotLayout()->addElement(
        1, 0, std::make_unique<QCPTextElement>(&neighbour, "f"));
    QVERIFY(!grid->addElement(0, 1, foreign));
    QCOMPARE(gMisuses, 8);

    const QCPHandle<QCPLayoutInset> inset = plot.axisRect()->insetLayout();
    const int insetBefore = inset->elementCount(); // the plot's legend already sits there
    const auto first
        = inset->addElement(std::make_unique<QCPTextElement>(&plot, "d"), Qt::AlignRight);
    QVERIFY(first);
    QCOMPARE(inset->elementCount(), insetBefore + 1);
    const auto second
        = inset->addElement(std::make_unique<QCPTextElement>(&plot, "e"), QRectF(1, 2, 3, 4));
    QVERIFY(second);
    QCOMPARE(inset->elementCount(), insetBefore + 2);
    QVERIFY(!inset->addElement(std::unique_ptr<QCPLayoutElement>(), Qt::AlignLeft));
    QCOMPARE(gMisuses, 9);
    QCOMPARE(inset->elementCount(), insetBefore + 2);

    auto stray = std::make_unique<QCPTextElement>(&neighbour, "g");
    const QPointer<QCPTextElement> strayWatcher(stray.get());
    QVERIFY(!inset->addElement(std::move(stray), Qt::AlignLeft));
    QCOMPARE(gMisuses, 10);
    QVERIFY2(strayWatcher.isNull(), "an element of another plot is refused and deleted");

    // A move inside the inset keeps the element: the plot already owns it.
    const auto movedInset = inset->addElement(first, Qt::AlignLeft);
    QVERIFY(movedInset);
    QCOMPARE(inset->elementCount(), insetBefore + 2);
    QCOMPARE(gMisuses, 10);

    grid->remove(moved);
    QVERIFY(!moved->layout());
    QVERIFY2(!grid->element(1, 1), "the removed element leaves its cell empty");
    QCOMPARE(gMisuses, 10);
}

void TestHandle::aCrossPlotRefusalNamesTheDeletionOnlyForAUniquePtr()
{
    gMisuses = 0;
    QCustomPlot plot;
    QCustomPlot neighbour;
    const QCPHandle<QCPLayoutGrid> grid = plot.plotLayout();
    const QCPHandle<QCPLayoutElement> foreign = neighbour.plotLayout()->addElement(
        1, 0, std::make_unique<QCPTextElement>(&neighbour, "foreign"));
    QVERIFY(foreign);

    // The handle form moves an element the plot already owns, so it deletes nothing and says so.
    QVERIFY2(!grid->addElement(0, 1, foreign), "another plot's element is refused");
    QCOMPARE(gMisuses, 1);
    QCOMPARE(lastWhat(), QStringLiteral("an element of another plot cannot join this layout: build "
                                        "a new one here"));
    QVERIFY2(!lastWhat().contains("deleted"), "a refused move deletes nothing");
    QVERIFY2(bool(foreign), "the refused element stays in its plot");

    // The unique_ptr door takes ownership: it deletes the element it was handed, and says so.
    auto stray = std::make_unique<QCPTextElement>(&neighbour, "stray");
    const QPointer<QCPTextElement> strayWatcher(stray.get());
    QVERIFY2(!grid->addElement(0, 1, std::move(stray)), "another plot's element is refused");
    QCOMPARE(gMisuses, 2);
    QCOMPARE(lastWhat(), QStringLiteral("an element of another plot cannot join this layout: build "
                                        "a new one here — the element handed in was deleted"));
    QVERIFY2(strayWatcher.isNull(), "the element handed in was deleted");
    QVERIFY2(bool(foreign), "the other plot keeps its own element");
}

void TestHandle::aLegendItemLookupNeedsALiveItem()
{
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    const QCPHandle<QCPLegend> legend = plot.legend;
    legend->setWrap(2);
    legend->setFillOrder(QCPLayoutGrid::foColumnsFirst);
    for (int i = 0; i < 3; ++i)
    {
        const QCPHandle<QCPGraph> graph = plot.add<QCPGraph>();
        QVERIFY(
            legend->addItem(std::make_unique<QCPPlottableLegendItem>(legend.get(), graph.get())));
    }
    QCOMPARE(legend->itemCount(), 4); // three rows, and the empty cell they leave
    QVERIFY2(!legend->element(1, 1), "the fourth cell stays empty");

    QVERIFY2(!legend->hasItem(QCPHandle<QCPLegendItem>()),
             "an empty handle names no item, even where a row is empty");
    QVERIFY2(!legend->hasItem(QCPHandle<QCPLegendItem>(nullptr)), "nor does a null one");
}

void TestHandle::aStoredMemberKeepsItsDeadState()
{
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    const QCPHandle<QCPGraph> graph = plot.add<QCPGraph>();
    const QCPHandle<QCPItemTracer> tracer = plot.add<QCPItemTracer>();
    const QCPHandle<QCPErrorBars> bars = plot.add<QCPErrorBars>();
    tracer->follow(graph);
    bars->setDataPlottable(graph);
    // What the items stored, read before the graph leaves: the removal clears their members.
    const QCPHandle<QCPPlottable> storedByTheTracer = tracer->target();
    const QCPHandle<QCPPlottable> storedByTheBars = bars->dataPlottable();
    graph.remove();
    runDeferredDeletes(); // the graph leaves at once and is freed after the removal
    QVERIFY(!graph);
    gMisuses = 0;

    const QCPHandle<QCPItemTracer> otherTracer = plot.add<QCPItemTracer>();
    otherTracer->follow(storedByTheTracer);
    QCOMPARE(gMisuses, 1);
    QVERIFY2(!otherTracer->target(), "a dead graph is refused, not read as 'no graph'");

    const QCPHandle<QCPErrorBars> otherBars = plot.add<QCPErrorBars>();
    otherBars->setDataPlottable(storedByTheBars);
    QCOMPARE(gMisuses, 2);
    QVERIFY2(!otherBars->dataPlottable(), "a dead data plottable is refused");

    auto* const area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)));
    auto* const donor = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(2, 0, std::unique_ptr<QCPPolarArea>(donor)));
    const QCPHandle<QCPPolarAxisRadial> radial = donor->addRadialAxis();
    area->grid()->setRadialAxis(radial);
    donor->removeRadialAxis(radial);
    QVERIFY(!radial);
    runDeferredDeletes(); // the axis leaves at once and is freed after the removal

    const QCPHandle<QCPPolarGrid> grid = area->grid();
    grid->setRadialAxis(grid->radialAxis());
    QCOMPARE(gMisuses, 3);
    QVERIFY2(!grid->radialAxis(), "a dead radial axis is refused, not read as 'no axis'");
}

void TestHandle::aRefusalNamesTheRightThing()
{
    QCustomPlot plot;
    const QCPHandle<QCPItemLine> line = plot.add<QCPItemLine>();
    QCPHandle<QCPLayoutElement> deadRect;
    QCPHandle<QCPLayoutElement> deadScale;
    {
        const auto elsewhere = std::make_unique<QCustomPlot>();
        deadRect = elsewhere->plotLayout()->addElement(
            1, 0, std::make_unique<QCPAxisRect>(elsewhere.get(), false));
        deadScale = elsewhere->plotLayout()->addElement(
            2, 0, std::make_unique<QCPColorScale>(elsewhere.get()));
    }
    QVERIFY(!deadRect);

    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    const auto restore = qScopeGuard([] { qcp::setMisuseHandler(record); });
    line->start->setAxisRect(deadRect.as<QCPAxisRect>());
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(QString::fromStdString(test_misuse::calls.front().what),
             QStringLiteral("the axis rect handle is dead"));

    auto* const area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(area)));
    const QCPHandle<QCPColorScale> liveScale
        = plot.plotLayout()
              ->addElement(2, 0, std::make_unique<QCPColorScale>(&plot))
              .as<QCPColorScale>();
    QVERIFY(liveScale);

    const QCPHandle<QCPGraph> graph = plot.add<QCPGraph>();
    graph->setSystem(
        QCPHandle<QCPCoordinateSystem>(area->system(area->angularAxis(), area->radialAxis())));
    graph->setColorScale(liveScale);
    graph->setColorValues(std::vector<double> { 1, 2, 3 });
    gMisuses = 0;
    test_misuse::calls.clear();
    graph->setColorScale(deadScale.as<QCPColorScale>());
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(QString::fromStdString(test_misuse::calls.front().what),
             QStringLiteral("the colour scale handle is dead"));
}

void TestHandle::anElementCannotBeMovedIntoItsOwnSubtree()
{
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    const QCPHandle<QCPAxisRect> rect
        = plot.plotLayout()
              ->addElement(1, 0, std::make_unique<QCPAxisRect>(&plot, false))
              .as<QCPAxisRect>();
    QVERIFY(rect);
    const QCPHandle<QCPLayoutInset> inset = rect->insetLayout();
    const int insetsBefore = inset->elementCount();
    gMisuses = 0;
    QVERIFY2(!inset->addElement(QCPHandle<QCPLayoutElement>(rect.get()), Qt::AlignTop),
             "a rect cannot be an inset of itself");
    QCOMPARE(gMisuses, 1);
    QCOMPARE(inset->elementCount(), insetsBefore);
    QCOMPARE(rect->layout().get(), plot.plotLayout().get());

    const QCPHandle<QCPLayoutGrid> inner = plot.plotLayout()
                                               ->addElement(2, 0, std::make_unique<QCPLayoutGrid>())
                                               .as<QCPLayoutGrid>();
    QVERIFY(inner);
    QVERIFY2(!inner->addElement(0, 0, plot.plotLayout()),
             "the layout that holds a grid cannot go inside it");
    QCOMPARE(gMisuses, 2);
    QVERIFY2(!inner->element(0, 0), "the refused cell stays empty");
    QCOMPARE(inner->layout().get(), plot.plotLayout().get());

    plot.replot();
    QCOMPARE(plot.plotLayout()->element(1, 0).get(), rect.get());
    QCOMPARE(plot.plotLayout()->element(2, 0).get(), inner.get());
}

void TestHandle::aMoveNeedsAnElementOfThisPlot()
{
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    const QCPHandle<QCPLayoutGrid> grid = plot.plotLayout();

    auto fresh = std::make_unique<QCPTextElement>(&plot, "fresh");
    QCPTextElement* const freshRaw = fresh.get();
    test_misuse::calls.clear();
    qcp::setMisuseHandler(test_misuse::record);
    const auto restore = qScopeGuard([] { qcp::setMisuseHandler(record); });
    QVERIFY2(!grid->addElement(1, 0, QCPHandle<QCPLayoutElement>(freshRaw)),
             "an element nobody placed yet does not move");
    QCOMPARE(test_misuse::calls.size(), size_t(1));
    QCOMPARE(QString::fromStdString(test_misuse::calls.front().what),
             QStringLiteral("the element is not this plot's; hand it over with a unique_ptr"));
    qcp::setMisuseHandler(record);
    QVERIFY2(fresh, "a refused move does not take the caller's element");
    QCOMPARE(freshRaw->parentPlot(), &plot);

    auto plotless = std::make_unique<QCPLayoutGrid>();
    QCPLayoutElement* const plotlessRaw = plotless.get();
    gMisuses = 0;
    QVERIFY2(!grid->addElement(1, 0, QCPHandle<QCPLayoutElement>(plotlessRaw)),
             "an element with no plot does not move");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(plotless, "and it is not deleted either");

    const QCPHandle<QCPAxisRect> spare
        = grid->addElement(2, 0, std::make_unique<QCPAxisRect>(&plot, false)).as<QCPAxisRect>();
    std::unique_ptr<QCPLayoutElement> taken = grid->take(spare);
    QVERIFY(taken);
    QCOMPARE(taken->parent(), nullptr);
    gMisuses = 0;
    QVERIFY2(!grid->addElement(0, 1, QCPHandle<QCPLayoutElement>(taken.get())),
             "a taken element left the plot: it is not moved back, it is handed over");
    QCOMPARE(gMisuses, 1);
    QVERIFY(taken);
    QVERIFY(grid->addElement(0, 1, std::move(taken)));
    QCOMPARE(gMisuses, 1);
    QVERIFY(!taken);
}

void TestHandle::aClearedMemberReadsUnset()
{
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    // Every clearing setter below runs after the object it clears was freed, not only retired: the
    // handle names the null a setter hands, and the member reads unset rather than dead. Four of the
    // members are already unset by the removal itself (a data plottable, a system, a key axis, a
    // colour scale detach and clear the member as they go), so those cases pin the answer, not the
    // dead-member read: the clip area, the position's area, the radial axis and the zoom indicator's
    // inset keep naming the freed object until the setter clears them.
    const QCPHandle<QCPGraph> graph = plot.add<QCPGraph>();
    const QCPHandle<QCPErrorBars> bars = plot.add<QCPErrorBars>();
    bars->setDataPlottable(graph);
    graph.remove();
    QVERIFY(!bars->dataPlottable());
    runDeferredDeletes();
    QVERIFY(!graph);
    gMisuses = 0;
    bars->setDataPlottable(nullptr);
    QVERIFY2(bars->dataPlottable().isUnset(), "a cleared data plottable is unset, not dead");
    QCOMPARE(gMisuses, 0);

    const QCPHandle<QCPAxisRect> spare
        = plot.plotLayout()
              ->addElement(2, 0, std::make_unique<QCPAxisRect>(&plot, false))
              .as<QCPAxisRect>();
    const QCPHandle<QCPItemLine> line = plot.add<QCPItemLine>();
    line->setClipArea(spare);
    plot.plotLayout()->remove(spare);
    QVERIFY(!spare->layout());
    QVERIFY(!line->clipArea());
    runDeferredDeletes();
    QVERIFY(!spare);
    gMisuses = 0;
    line->setClipArea(nullptr);
    QVERIFY2(line->clipArea().isUnset(), "a cleared clip area is unset, not dead");
    QCOMPARE(gMisuses, 0);

    // A position whose area left and was freed while the item stayed: a rect sweeps the items drawn
    // in it when it goes, a polar area does not, so this is the reachable "area gone, position
    // alive" window.
    auto* const vanished = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(3, 0, std::unique_ptr<QCPPolarArea>(vanished)));
    const QCPHandle<QCPItemLine> ruler = plot.add<QCPItemLine>();
    const QCPItemPositionOps start = ruler->position("start");
    start->setArea(QCPHandle<QCPArea>(vanished));
    plot.plotLayout()->remove(QCPHandle<QCPLayoutElement>(vanished));
    QVERIFY(!vanished->layout());
    runDeferredDeletes();
    QVERIFY2(!start->area(), "the area went with the rect that held it");
    QVERIFY(ruler);
    gMisuses = 0;
    start->setArea(QCPHandle<QCPArea>());
    QVERIFY2(start->area().isUnset(), "a cleared area is unset, not dead");
    QCOMPARE(gMisuses, 0);

    auto* const area = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(4, 0, std::unique_ptr<QCPPolarArea>(area)));
    auto* const donor = new QCPPolarArea(&plot);
    QVERIFY(plot.plotLayout()->addElement(5, 0, std::unique_ptr<QCPPolarArea>(donor)));
    const QCPHandle<QCPPolarAxisRadial> radial = donor->addRadialAxis();
    const QCPHandle<QCPPolarGrid> grid = area->grid();
    grid->setRadialAxis(radial);
    donor->removeRadialAxis(radial);
    QVERIFY(!grid->radialAxis());
    runDeferredDeletes();
    QVERIFY(!radial);
    gMisuses = 0;
    grid->setRadialAxis(nullptr);
    QVERIFY2(grid->radialAxis().isUnset(), "a cleared radial axis is unset, not dead");
    QCOMPARE(gMisuses, 0);

    // A system its area dropped when one of its axes left: the plottable that named it stays, and
    // hands the memory back the same way. A plot of its own, so that the axis it loses is only this
    // graph's.
    QCustomPlot oneAxisLess;
    const QCPHandle<QCPGraph> stranded = oneAxisLess.add<QCPGraph>();
    const QCPHandle<QCPCoordinateSystem> system = stranded->system();
    QVERIFY(system);
    oneAxisLess.axisRect()->removeAxis(oneAxisLess.axisRect()->axis(QCPAxis::atBottom));
    QVERIFY2(!system, "the system went with the axis it mapped through");
    gMisuses = 0;
    stranded->setSystem(nullptr);
    QVERIFY2(stranded->system().isUnset(), "a cleared system is unset, not dead");
    QCOMPARE(gMisuses, 0);

    // The same through the axis pair, which resolves a system of its own.
    QCustomPlot otherAxisLess;
    const QCPHandle<QCPGraph> orphaned = otherAxisLess.add<QCPGraph>();
    const QCPHandle<QCPCoordinateSystem> gone = orphaned->system();
    QVERIFY(gone);
    otherAxisLess.axisRect()->removeAxis(otherAxisLess.axisRect()->axis(QCPAxis::atLeft));
    QVERIFY2(!gone, "the system went with the axis it mapped through");
    gMisuses = 0;
    orphaned->setKeyAxis(QCPHandle<QCPAxis>());
    QVERIFY2(orphaned->system().isUnset(), "an axis pair with no system is unset, not dead");
    QCOMPARE(gMisuses, 0);

    // The same rule at the two setters that compare a stored handle to a plain null pointer: a
    // colour scale and a zoom indicator's inset, both freed before the member is cleared to none.
    const QCPHandle<QCPColorScale> scale
        = plot.plotLayout()
              ->addElement(6, 0, std::make_unique<QCPColorScale>(&plot))
              .as<QCPColorScale>();
    const QCPHandle<QCPColorMap> colourMap = plot.add<QCPColorMap>();
    colourMap->setColorScale(scale);
    plot.plotLayout()->remove(scale);
    QVERIFY(!scale->layout());
    runDeferredDeletes();
    QVERIFY(!scale);
    gMisuses = 0;
    colourMap->setColorScale(nullptr);
    QVERIFY2(colourMap->colorScale().isUnset(), "a cleared colour scale is unset, not dead");
    QCOMPARE(gMisuses, 0);

    const QCPHandle<QCPAxisRect> frame = plot.axisRect()->addInset(QCP::AxisRatio{0.55, 0.55}, QCP::AxisRatio{0.9, 0.9});
    const QCPHandle<QCPItemZoomIndicator> indicator = plot.axisRect()->zoomIndicator(frame);
    QVERIFY(indicator);
    plot.axisRect()->insetLayout()->remove(frame);
    QVERIFY(!frame->layout());
    runDeferredDeletes();
    QVERIFY(!frame);
    gMisuses = 0;
    indicator->setInset(nullptr);
    QVERIFY2(indicator->inset().isUnset(), "a cleared inset is unset, not dead");
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aTakenLegendDoesNotMoveByHandle()
{
    QCustomPlot plot;
    gMisuses = 0;
    const QCPHandle<QCPLayoutGrid> grid = plot.plotLayout();
    QVERIFY2(grid->addElement(1, 0, QCPHandle<QCPLayoutElement>(plot.legend)),
             "the plot's own legend moves inside the plot");
    QCOMPARE(gMisuses, 0);
    std::unique_ptr<QCPLayoutElement> taken = grid->take(QCPHandle<QCPLayoutElement>(plot.legend));
    QVERIFY(taken);
    QVERIFY2(plot.legend.isUnset(), "a taken legend is no longer the plot's legend");
    QVERIFY2(!grid->addElement(1, 0, QCPHandle<QCPLayoutElement>(taken.get())),
             "an element the plot handed over is not moved by handle");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(taken, "a refused move does not take the caller's element");
    QVERIFY2(!grid->element(1, 0), "and nothing landed in the cell");
    QVERIFY(grid->addElement(1, 0, std::move(taken)));
    QCOMPARE(gMisuses, 1);
}

void TestHandle::aTakenLegendComesBackWithLiveRows()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    graph->setName("a row that must survive the trip");
    plot.legend->setVisible(true);
    QCOMPARE(plot.legend->itemCount(), 1);
    const QCPHandle<QCPLayoutGrid> grid = plot.plotLayout();
    std::unique_ptr<QCPLayoutElement> taken
        = plot.axisRect()->insetLayout()->take(QCPHandle<QCPLayoutElement>(plot.legend));
    QVERIFY(taken);
    QVERIFY(plot.legend.isUnset());
    QVERIFY(grid->addElement(1, 0, std::move(taken)));
    QCOMPARE(gMisuses, 0);

    const QCPHandle<QCPLegendItem> row = plot.legend->item(0);
    QVERIFY(row);
    QCOMPARE(row->parentPlot().get(), &plot);
    QVERIFY(row->layer());
    const QImage drawn = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QVERIFY2(row->selectTest(row->outerRect().center(), false) >= 0,
             "the row is hit after the round trip");
    row->setVisible(false);
    const QImage hidden = plot.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).toImage();
    QVERIFY2(drawn != hidden, "the row paints after the round trip");

    QCustomPlot host;
    host.resize(400, 300);
    const QCPHandle<QCPGraph> hostedGraph = host.addGraph();
    hostedGraph->setName("a row that joins the plot with its legend");
    auto holder = std::make_unique<QCPLayoutGrid>();
    auto legend = std::make_unique<QCPLegend>();
    QCPLegend* const legendRaw = legend.get();
    legend->setVisible(true);
    QVERIFY(legend->addItem(std::make_unique<QCPPlottableLegendItem>(legendRaw, hostedGraph)));
    QVERIFY(holder->addElement(0, 0, std::move(legend)));
    const QCPHandle<QCPLegendItem> nested = legendRaw->item(0);
    QVERIFY(host.plotLayout()->addElement(1, 0, std::move(holder)));
    QCOMPARE(nested->parentPlot().get(), &host);
    QVERIFY(nested->layer());
    QVERIFY(!host.toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
    QVERIFY2(nested->selectTest(nested->outerRect().center(), false) >= 0,
             "a row of a legend that joined the plot with its grid is hit");
}

void TestHandle::aTakenLegendComesBackOnTheLegendLayer()
{
    QCustomPlot plot;
    plot.resize(400, 300);
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    graph->setName("a row on the layer a fresh legend gets");
    plot.legend->setVisible(true);
    const QCPHandle<QCPLayoutGrid> grid = plot.plotLayout();
    std::unique_ptr<QCPLayoutElement> taken
        = plot.axisRect()->insetLayout()->take(QCPHandle<QCPLayoutElement>(plot.legend));
    QVERIFY(taken);
    QVERIFY(grid->addElement(1, 0, std::move(taken)));
    QCOMPARE(gMisuses, 0);

    QCOMPARE(plot.legend->layer().get(), plot.layer(QLatin1String("legend")).get());
    const QCPHandle<QCPLegendItem> row = plot.legend->item(0);
    QVERIFY(row);
    QCOMPARE(row->layer().get(), plot.layer(QLatin1String("legend")).get());
}

void TestHandle::aPlotLessLegendRowIsQuiet()
{
    QCustomPlot host;
    const QCPHandle<QCPGraph> graph = host.addGraph();

    gDebugMessages = 0;
    const QtMessageHandler previous = qInstallMessageHandler(countDebug);
    auto legend = std::make_unique<QCPLegend>();
    QCPLegend* const legendRaw = legend.get();
    QVERIFY(legend->addItem(std::make_unique<QCPPlottableLegendItem>(legendRaw, graph)));
    qInstallMessageHandler(previous);
    QCOMPARE(gDebugMessages, 0);

    // Its layer waits for the plot: the row lands where a fresh legend's rows do.
    QVERIFY(host.plotLayout()->addElement(1, 0, std::move(legend)));
    QCOMPARE(legendRaw->item(0)->layer().get(), host.layer(QLatin1String("legend")).get());
}

void TestHandle::aUniquePtrMoveCannotMakeAnElementItsOwnAncestor()
{
    gMisuses = 0;
    auto outer = std::make_unique<QCPLayoutGrid>();
    auto inner = std::make_unique<QCPLayoutGrid>();
    QCPLayoutGrid* const outerRaw = outer.get();
    QCPLayoutGrid* const innerRaw = inner.get();
    QVERIFY(outer->addElement(0, 0, std::move(inner)));
    const QPointer<QCPLayoutGrid> outerWatch(outerRaw);
    const QPointer<QCPLayoutGrid> innerWatch(innerRaw);
    QVERIFY2(!innerRaw->addElement(0, 0, std::move(outer)),
             "a grid cannot be added to a layout it holds");
    QCOMPARE(gMisuses, 1);
    QVERIFY2(lastWhat().contains("cannot join it"), qPrintable(lastWhat()));
    QVERIFY2(lastWhat().endsWith("the element handed in was deleted"), qPrintable(lastWhat()));
    QVERIFY2(!outerWatch, "a refused element is deleted");
    QVERIFY2(!innerWatch, "and the layout it held with it");

    // The two inset doors ask the same question and say the same thing.
    for (const bool byRect : { false, true })
    {
        auto inset = std::make_unique<QCPLayoutInset>();
        QCPLayoutInset* const insetRaw = inset.get();
        auto wrapper = std::make_unique<QCPLayoutGrid>();
        QVERIFY(wrapper->addElement(0, 0, std::move(inset)));
        const QPointer<QCPLayoutGrid> wrapperWatch(wrapper.get());
        gMisuses = 0;
        if (byRect)
            QVERIFY2(!insetRaw->addElement(std::move(wrapper), QRectF(0.1, 0.1, 0.4, 0.4)),
                     "an inset took a layout that holds it");
        else
            QVERIFY2(!insetRaw->addElement(std::move(wrapper), Qt::AlignCenter),
                     "an inset took a layout that holds it");
        QCOMPARE(gMisuses, 1);
        QVERIFY2(lastWhat().contains("cannot join it"), qPrintable(lastWhat()));
        QVERIFY2(lastWhat().endsWith("the element handed in was deleted"), qPrintable(lastWhat()));
        QVERIFY2(!wrapperWatch, "the refused element and the inset it held are deleted");
    }

    QCustomPlot plot;
    const QCPHandle<QCPLayoutGrid> holder
        = plot.plotLayout()
              ->addElement(1, 0, std::make_unique<QCPLayoutGrid>())
              .as<QCPLayoutGrid>();
    QVERIFY(holder);
    auto sub = std::make_unique<QCPLayoutGrid>();
    QCPLayoutGrid* const subRaw = sub.get();
    QVERIFY(holder->addElement(0, 0, std::move(sub)));
    const QPointer<QCPLayoutGrid> subWatch(subRaw);
    std::unique_ptr<QCPLayoutElement> taken = plot.plotLayout()->take(holder);
    QVERIFY(taken);
    QCOMPARE(gMisuses, 1);
    QVERIFY2(!subRaw->addElement(0, 0, std::move(taken)),
             "a subgrid that holds the layout cannot join it");
    QCOMPARE(gMisuses, 2);
    QVERIFY2(!subWatch, "the refused element and the layout it held are deleted");
}

// --- round 21: one gate, no caller holds a null -------------------------------

// The gate used to accept an unset handle ("accepted" true) while handing out no object: every
// remover went on and dereferenced null. An empty handle removes nothing now, in every family.
void TestHandle::anEmptyHandleRemovesNothing()
{
    QCPHandle<QCPAxis> axis;
    QCPHandle<QCPItemText> item;
    QCPHandle<QCPLayer> layer;
    QCPHandle<QCPLayoutElement> element;
    axis.remove();
    item.remove();
    layer.remove();
    element.remove();
    QCOMPARE(gMisuses, 0);
}

namespace
{
template <typename Read>
concept ConvertibleToBool = requires(Read read) { static_cast<bool>(read); };

template <typename Read>
concept ExposesARawObject = requires(Read read) { read.object; };
} // namespace

void TestHandle::aReadOfAnUnsetHandleHasNoLiveObject()
{
    static_assert(!ConvertibleToBool<qcp::HandleRead<QCPAxis>>,
                  "if (read) must not compile: only live() hands out an object");
    static_assert(!ExposesARawObject<qcp::HandleRead<QCPAxis>>,
                  "the read no longer exposes a raw object");

    QCPHandle<QCPAxis> empty;
    const auto read = empty.read(nullptr, nullptr);
    QCOMPARE(read.live(), nullptr);
    QCOMPARE(read.state(), qcp::HandleState::Unset);
    QVERIFY(read.isUnset());
    QVERIFY(!read.refused());

    QCOMPARE(empty.read("no axis given", "the axis handle is dead").live(), nullptr);
    QCOMPARE(gMisuses, 1);
}

// A live object of a strict base class of T is not a dying T: it never was one.
void TestHandle::aLiveWrongTypeCastIsGoneAndReported()
{
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    const QCPHandle<QCPLegend> layoutAsLegend = plot.plotLayout().as<QCPLegend>();
    QCOMPARE(layoutAsLegend.state(), qcp::HandleState::Gone);
    QVERIFY2(!layoutAsLegend.objectIsGoingAway(), "a live layout is not a dying legend");

    const QCPHandle<QCPGraph> graph = plot.addGraph();
    graph->addToLegend(layoutAsLegend);
    QVERIFY2(!plot.legend->hasItemWithPlottable(QCPHandle<QCPPlottable>(graph.get())),
             "a layout is not a legend");
    QCOMPARE(gMisuses, 1);

    QCPHandle<QCPLegend> deadLegend;
    {
        QCustomPlot other;
        deadLegend = other.legend;
    }
    QVERIFY(!deadLegend);
    graph->addToLegend(deadLegend); // a dead legend is still refused
    QCOMPARE(gMisuses, 2);
}

namespace
{
//! A QObject with no Q_OBJECT: the handle reaches it through its RTTI, and the slot runs in the
//! base destructor, once the object has left its own type.
class WithoutAMetaObjectBase : public QObject
{
public:
    std::function<void()> whenBaseDies;

    ~WithoutAMetaObjectBase() override
    {
        if (whenBaseDies)
            whenBaseDies();
    }
};

class WithoutAMetaObject : public WithoutAMetaObjectBase
{
};
} // namespace

void TestHandle::anUpcastOfADyingObjectStaysGoingAway()
{
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    const QCPHandle<QCPGraph> graph = plot.addGraph();
    bool askedAtGraph = false;
    bool upcastAtGraph = false;
    connect(
        &graph->pipeline(), &QObject::destroyed, &plot,
        [&]
        {
            askedAtGraph = true;
            const QCPHandle<QCPPlottable> upcast(graph);
            upcastAtGraph = upcast.state() == qcp::HandleState::GoingAway;
        },
        Qt::DirectConnection);

    const QCPHandle<QCPGraph> grouped = plot.addGraph();
    const QCPHandle<QCPPlottableGroup> group = plot.addPlottableGroup(QStringLiteral("dying"));
    group->addMember(grouped);
    bool askedAtPlottable = false;
    bool upcastAtPlottable = false;
    connect(
        group.get(), &QCPPlottableGroup::membersChanged, &plot,
        [&]
        {
            askedAtPlottable = true;
            const QCPHandle<QCPPlottable> upcast(grouped);
            upcastAtPlottable = upcast.state() == qcp::HandleState::GoingAway;
        });

    delete graph.get();
    delete grouped.get();

    QVERIFY2(askedAtGraph, "the slot never ran inside ~QCPGraph");
    QVERIFY2(upcastAtGraph, "an upcast of a dying graph read Live");
    QVERIFY2(askedAtPlottable, "the slot never ran inside ~QCPPlottable");
    QVERIFY2(upcastAtPlottable, "an upcast of a dying plottable read Live");

    auto noMeta = std::make_unique<WithoutAMetaObject>();
    const QCPHandle<WithoutAMetaObject> noMetaHandle(noMeta.get());
    bool askedWithoutMetaObject = false;
    bool dyingWithoutMetaObject = false;
    noMeta->whenBaseDies = [&]
    {
        askedWithoutMetaObject = true;
        dyingWithoutMetaObject = noMetaHandle.state() == qcp::HandleState::GoingAway;
    };
    noMeta.reset();

    QVERIFY2(askedWithoutMetaObject, "the slot never ran in the base destructor");
    QVERIFY2(dyingWithoutMetaObject, "the RTTI path did not see the object going away");
}

// A fluent call is the quiet form: a setter chained through a handle whose object is tearing down
// changes nothing and reports nothing.
void TestHandle::aFluentCallOnADyingObjectIsQuiet()
{
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    auto graph = plot.addGraph();
    const QPen before = graph->pen();
    bool askedAtGraph = false;
    bool keptItsPen = false;
    connect(
        &graph->pipeline(), &QObject::destroyed, &plot,
        [&]
        {
            askedAtGraph = true;
            graph.setPen(QPen(Qt::red));
            keptItsPen = graph->pen() == before;
        },
        Qt::DirectConnection);

    auto grouped = plot.addGraph();
    const QCPHandle<QCPPlottableGroup> group = plot.addPlottableGroup(QStringLiteral("dying"));
    group->addMember(grouped);
    bool askedAtPlottable = false;
    connect(
        group.get(), &QCPPlottableGroup::membersChanged, &plot,
        [&]
        {
            askedAtPlottable = true;
            grouped.setPen(QPen(Qt::blue));
        });

    delete graph.get();
    delete grouped.get();

    QVERIFY2(askedAtGraph, "the slot never ran inside ~QCPGraph");
    QVERIFY2(keptItsPen, "a fluent call on a dying graph changed it");
    QVERIFY2(askedAtPlottable, "the slot never ran inside ~QCPPlottable");
    QCOMPARE(gMisuses, 0);
}

// The chained add of a polar area handed an empty handle: the read accepted it and the object was
// null. It is the "no area given" misuse, and no graph is made.
void TestHandle::thePolarAreaChainedAddWithAnEmptyHandleDoesNotCrash()
{
    qcp::HandleFor<QCPPolarArea> empty;
    const auto none
        = empty.add<QCPPolarGraph>(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    QVERIFY(!none);
    QCOMPARE(gMisuses, 1);

    qcp::HandleFor<QCPPolarArea> dead;
    {
        QCustomPlot other;
        dead = other.add<QCPPolarArea>(1, 0);
        QVERIFY(dead);
    }
    const auto late
        = dead.add<QCPPolarGraph>(std::vector<double> { 0, 1 }, std::vector<double> { 0, 1 });
    QVERIFY(!late);
    QCOMPARE(gMisuses, 2);
}

// A plot being destroyed is an owner that answers quietly: the removers must not report the handle
// they were given before they ask the plot.
void TestHandle::removeGraphOnADyingPlotIsQuiet()
{
    QCPHandle<QCPGraph> deadGraph;
    {
        QCustomPlot other;
        other.setAutoAddPlottableToLegend(false);
        deadGraph = other.addGraph();
    }
    QVERIFY(!deadGraph);

    auto* const plot = new QCustomPlot;
    plot->setAutoAddPlottableToLegend(false);
    QCPAxis* const axis = plot->axisRect()->axis(QCPAxis::atBottom).get();
    bool asked = false;
    connect(
        axis->grid().get(), &QObject::destroyed, plot,
        [plot, deadGraph, &asked]
        {
            asked = true;
            plot->removeGraph(deadGraph);
            plot->removeGraph(QCPHandle<QCPGraph> { });
        },
        Qt::DirectConnection);

    delete plot;

    QVERIFY2(asked, "the slot never ran while the plot was being destroyed");
    QCOMPARE(gMisuses, 0);
}

// --- round 21: a list a slot can change --------------------------------------

// Every clear walks a snapshot taken first and unlists before it deletes: a slot on the first
// destroyed() may delete the plot, and the walk is answered by the guarded pointers.
void TestHandle::aClearOfPlottablesSurvivesASlotThatDeletesThePlot()
{
    auto* const plot = new QCustomPlot;
    plot->resize(200, 200);
    QCPGraph* const first = plot->addGraph().get();
    plot->addGraph();
    bool asked = false;
    connect(
        first, &QObject::destroyed, plot,
        [plot, &asked]
        {
            asked = true;
            delete plot;
        },
        Qt::DirectConnection);

    QCOMPARE(plot->clearPlottables(), 2);
    runDeferredDeletes(); // the plottables leave at once; their free runs the slot
    QVERIFY2(asked, "the slot never ran with the first plottable's free");
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aClearOfGraphsSurvivesASlotThatDeletesThePlot()
{
    auto* const plot = new QCustomPlot;
    plot->resize(200, 200);
    QCPGraph* const first = plot->addGraph().get();
    plot->addGraph();
    bool asked = false;
    connect(
        first, &QObject::destroyed, plot,
        [plot, &asked]
        {
            asked = true;
            delete plot;
        },
        Qt::DirectConnection);

    QCOMPARE(plot->clearGraphs(), 2);
    runDeferredDeletes(); // the graphs leave at once; their free runs the slot
    QVERIFY2(asked, "the slot never ran with the first graph's free");
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aLayoutClearSurvivesASlotThatDeletesThePlot()
{
    auto* const plot = new QCustomPlot;
    plot->resize(300, 200);
    QCPAxisRect* const rect
        = plot->plotLayout()
              ->addElement(1, 0, std::make_unique<QCPAxisRect>(plot, false))
              .as<QCPAxisRect>()
              .get();
    QVERIFY(rect);
    bool asked = false;
    connect(
        rect, &QObject::destroyed, plot,
        [plot, &asked]
        {
            asked = true;
            delete plot;
        },
        Qt::DirectConnection);

    plot->plotLayout()->clear();

    // The element leaves at once and is freed by the event loop: the slot runs with the clear long
    // over, and the plot it deletes takes the rest.
    QVERIFY2(!asked, "the element is freed after the clear, not during it");
    runDeferredDeletes();
    QVERIFY2(asked, "the slot never ran for the element the event loop freed");
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aLegendClearSurvivesASlotThatDeletesThePlot()
{
    auto* const plot = new QCustomPlot;
    plot->resize(300, 200);
    plot->addGraph()->setName(QStringLiteral("first row"));
    plot->addGraph()->setName(QStringLiteral("second row"));
    plot->legend->setVisible(true);
    QCOMPARE(plot->legend->itemCount(), 2);
    // The rows leave at once and are freed by the event loop: the slot runs after clearItems(),
    // with the legend and its plottables still there.
    QCPLegendItem* const first = plot->legend->item(plot->legend->itemCount() - 1).get();
    QVERIFY(first);
    bool asked = false;
    connect(
        first, &QObject::destroyed, plot,
        [plot, &asked]
        {
            asked = true;
            delete plot;
        },
        Qt::DirectConnection);

    plot->legend->clearItems();

    QVERIFY2(!asked, "the row is freed after the clear, not during it");
    runDeferredDeletes();
    QVERIFY2(asked, "the slot never ran for the row the event loop freed");
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aLegendRemoveSurvivesASlotThatDeletesTheLegend()
{
    auto* const plot = new QCustomPlot;
    plot->resize(300, 200);
    plot->addGraph()->setName(QStringLiteral("row"));
    plot->legend->setVisible(true);
    QCPLegend* const legend = plot->legend.get();
    QCPLegendItem* const row = legend->item(0).get();
    QVERIFY(row);
    bool asked = false;
    connect(
        row, &QObject::destroyed, legend,
        [legend, &asked]
        {
            asked = true;
            delete legend;
        },
        Qt::DirectConnection);

    legend->removeItem(QCPHandle<QCPLegendItem>(row));

    QVERIFY2(!asked, "the row is freed after the removal, not during it");
    runDeferredDeletes();
    QVERIFY2(asked, "the slot never ran for the row the event loop freed");
    QCOMPARE(gMisuses, 0);
}

void TestHandle::aPlottableGroupTeardownSurvivesASlotThatDeletesAMember()
{
    auto* const plot = new QCustomPlot;
    plot->resize(300, 200);
    QCPGraph* const first = plot->addGraph().get();
    QCPGraph* const second = plot->addGraph().get();
    const QCPHandle<QCPPlottableGroup> group = plot->addPlottableGroup(QStringLiteral("group"));
    group->addMember(QCPHandle<QCPGraph>(first));
    group->addMember(QCPHandle<QCPGraph>(second));
    QVERIFY(plot->legend->itemCount() >= 1);
    bool asked = false;
    // The group row leaves with it and is freed by the event loop: its slot runs after the member
    // loop, and the member it deletes has already been detached.
    const QPointer<QCPGraph> firstGuard(first);
    connect(
        plot->legend->item(0).get(), &QObject::destroyed, plot,
        [firstGuard, &asked]
        {
            asked = true;
            delete firstGuard.data();
        },
        Qt::DirectConnection);

    delete group.get();

    QVERIFY2(!asked, "the row is freed after the group is gone, not during its teardown");
    runDeferredDeletes();
    QVERIFY2(asked, "the slot never ran for the row the event loop freed");
    QCOMPARE(gMisuses, 0);
}

void TestHandle::anAlignmentGroupAddSurvivesASlotThatDeletesThePlot()
{
    auto* const plot = new QCustomPlot;
    plot->resize(300, 200);
    const QCPHandle<QCPLayoutElement> first = plot->axisRect();
    const QCPHandle<QCPLayoutElement> second
        = plot->plotLayout()->addElement(1, 0, std::make_unique<QCPAxisRect>(plot, false));
    const QPointer<QCPAlignmentGroup> group = QCPAlignmentGroup::create({ first }, QCP::msLeft);
    const QPointer<QCPAlignmentGroup> other = QCPAlignmentGroup::create({ second }, QCP::msLeft);
    QVERIFY(group);
    QVERIFY(other);
    bool asked = false;
    connect(
        other.get(), &QCPAlignmentGroup::membersChanged, plot,
        [plot, &asked]
        {
            asked = true;
            delete plot;
        },
        Qt::DirectConnection);

    group->add(second);

    QVERIFY2(asked, "the slot never ran while the other group let its member go");
    QCOMPARE(gMisuses, 0);
}

// The element a group is given leaves the group it was in, which signals: a slot that deletes the
// element leaves nothing of it for this call to read afterwards.
void TestHandle::anAlignmentGroupAddSurvivesASlotThatDeletesTheElement()
{
    auto* const plot = new QCustomPlot;
    plot->resize(300, 200);
    const QCPHandle<QCPLayoutElement> first = plot->axisRect();
    const QCPHandle<QCPLayoutElement> second
        = plot->plotLayout()->addElement(1, 0, std::make_unique<QCPAxisRect>(plot, false));
    const QPointer<QCPAlignmentGroup> group = QCPAlignmentGroup::create({ first }, QCP::msLeft);
    const QPointer<QCPAlignmentGroup> other = QCPAlignmentGroup::create({ second }, QCP::msLeft);
    QVERIFY(group);
    QVERIFY(other);
    bool asked = false;
    connect(
        other.get(), &QCPAlignmentGroup::membersChanged, plot,
        [second, &asked]
        {
            asked = true;
            delete second.get();
        },
        Qt::DirectConnection);

    group->add(second);

    QVERIFY2(asked, "the slot never ran while the other group let its member go");
    QCOMPARE(gMisuses, 0);
    delete plot;
}

void TestHandle::anAlignmentGroupLeaveSurvivesASlotThatDeletesThePlot()
{
    auto* const plot = new QCustomPlot;
    plot->resize(300, 200);
    const QCPHandle<QCPLayoutElement> first = plot->axisRect();
    const QCPHandle<QCPLayoutElement> second
        = plot->plotLayout()->addElement(1, 0, std::make_unique<QCPAxisRect>(plot, false));
    const QPointer<QCPAlignmentGroup> group
        = QCPAlignmentGroup::create({ first, second }, QCP::msLeft);
    QVERIFY(group);
    bool asked = false;
    connect(
        group.get(), &QCPAlignmentGroup::membersChanged, plot,
        [plot, &asked]
        {
            asked = true;
            delete plot;
        },
        Qt::DirectConnection);

    group->remove(first);

    QVERIFY2(asked, "the slot never ran while the member left");
    QCOMPARE(gMisuses, 0);
}

// A row leaves the legend in the unlist pass, but is deleted in the delete pass: a slot the
// deletion runs finds every plottable gone already, never one still waiting to be unlisted.
void TestHandle::aLegendRowsDeleteWaitsForThePlottablesToBeGone()
{
    for (const bool graphsOnly : { true, false })
    {
        auto* const plot = new QCustomPlot;
        plot->resize(200, 200);
        plot->addGraph();
        plot->addGraph();
        QCOMPARE(plot->legend->itemCount(), 2);
        auto* const row = qobject_cast<QCPPlottableLegendItem*>(plot->legend->item(0).get());
        QVERIFY(row);
        const QCPHandle<QCPPlottable> subject = row->plottable();
        bool stillListed = true;
        connect(
            row, &QObject::destroyed, plot,
            [plot, subject, &stillListed] { stillListed = plot->hasPlottable(subject); },
            Qt::DirectConnection);
        QCOMPARE(graphsOnly ? plot->clearGraphs() : plot->clearPlottables(), 2);
        QCOMPARE(plot->plottableCount(), 0); // every plottable has left, not only the row's subject
        runDeferredDeletes(); // the rows go with their plottable, freed after the call
        QVERIFY2(!stillListed, "a row was destroyed while its plottable was still listed");
        delete plot;
    }
    QCOMPARE(gMisuses, 0);
}

namespace
{
//! A call through a handle with no object to call stops the process. The test makes the call in a
//! child, so the suite survives it and reads the message the report wrote.
struct ChildRun
{
    bool died = false;
    QByteArray output;
};

ChildRun runInAChild(const char* function)
{
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QCP_TEST_CLASS"), QStringLiteral("TestHandle"));
    env.insert(QStringLiteral("QCP_TEST_FUNCTION"), QLatin1String(function));
    env.insert(QStringLiteral("QCP_HANDLE_FATAL_CHILD"), QStringLiteral("1"));
    // A Windows runner has no console: Qt sends the child's messages to the debugger and its
    // test output does not reach the pipe. The child also writes its log to a file, read here.
    const QTemporaryDir logDir;
    env.insert(QStringLiteral("QCP_TEST_LOG_DIR"), logDir.path());
    env.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
    process.setProcessEnvironment(env);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(QCoreApplication::applicationFilePath(), { QStringLiteral("auto-tests") });
    process.waitForFinished(120000);
    QFile log(logDir.filePath(QStringLiteral("TestHandle.txt")));
    QByteArray output = process.readAll();
    if (log.open(QIODevice::ReadOnly))
        output += log.readAll();
    return { process.exitStatus() == QProcess::CrashExit || process.exitCode() != 0, output };
}
} // namespace

void TestHandle::callThroughAnEmptyHandle()
{
    if (qEnvironmentVariableIsEmpty("QCP_HANDLE_FATAL_CHILD"))
        QSKIP("the parent runs this one in a child process");
    QCPHandle<QCPAxis> none;
    none->setVisible(false);
    QFAIL("the call through an empty handle went on");
}

void TestHandle::callThroughAHandlePastItsType()
{
    if (qEnvironmentVariableIsEmpty("QCP_HANDLE_FATAL_CHILD"))
        QSKIP("the parent runs this one in a child process");
    QCustomPlot plot;
    plot.setAutoAddPlottableToLegend(false);
    auto grouped = plot.addGraph();
    // The plain handle, not the fluent one: the fluent form forwards the getters and answers
    // quietly, and this test is about the call through `->`.
    const QCPHandle<QCPGraph> plain(grouped.get());
    const QCPHandle<QCPPlottableGroup> group = plot.addPlottableGroup(QStringLiteral("dying"));
    group->addMember(grouped);
    // The slot runs in ~QCPPlottable: the object is still there, and no QCPGraph any more.
    connect(
        group.get(), &QCPPlottableGroup::membersChanged, &plot,
        [&] { [[maybe_unused]] const QPen pen = plain->pen(); });
    delete grouped.get();
    QFAIL("the call through a handle past its type went on");
}

// A handle that names nothing has no object to call: the call reports and stops the process. Once
// the object has left T, there is no T to call, and the process stops the same way.
void TestHandle::aCallThroughAnEmptyHandleIsFatal()
{
    const ChildRun child = runInAChild("callThroughAnEmptyHandle");
    QVERIFY2(child.died, child.output.constData());
    QVERIFY2(child.output.contains("call through a handle that names nothing"),
             child.output.constData());
}

void TestHandle::aCallThroughAHandlePastItsTypeIsFatal()
{
    const ChildRun child = runInAChild("callThroughAHandlePastItsType");
    QVERIFY2(child.died, child.output.constData());
    QVERIFY2(child.output.contains("call through a handle whose object has left its type"),
             child.output.constData());
}
