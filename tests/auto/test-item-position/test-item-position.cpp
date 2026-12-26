#include "test-item-position.h"
#include "../../../src/polar/angularaxis.h"
#include "../../../src/polar/polar-area.h"
#include "../../../src/polar/radialaxis.h"
#include "../misuse-recorder.h"
#include "../retire-helper.h"
#include "qcustomplot.h"
#include <functional>
#include <concepts>
#include <limits>
#include <type_traits>
#include <optional>

namespace
{
//! A text that says how many times it recorded.
class CountingText : public QCPItemText
{
public:
    using QCPItemText::QCPItemText;
    int recordings() const { return mCore.recordingCount(); }
};

//! An item whose anchor is a function: it may be built before it has a plot.
// The callout's shape: no position of its own, one anchor that names a place in whatever terms
// the item likes.
class AnchorItem : public QCPItem
{
public:
    AnchorItem() = default;
    explicit AnchorItem(QCP::Position where) : where(std::move(where)) { }

    QCP::Position where;
    const QCPItemAnchorOps at = createAnchor(QStringLiteral("at"), [this] { return where; });

    quint64 generation() const { return mCore.generation(); }

    void draw(QCPDrawContext&) const override { }
};

class FollowerItem : public QCPItem
{
public:
    const QCPItemPositionOps position = createPosition(QStringLiteral("position"));

    quint64 generation() const { return mCore.generation(); }

    void draw(QCPDrawContext&) const override { }
};

// The axis rect only has a meaningful geometry once the layout has run.
QCPItemText* laidOutTextItem(QCustomPlot* plot)
{
    plot->replot();
    return plot->add<QCPItemText>();
}
}

void TestItemPosition::init()
{
    mPlot = new QCustomPlot(nullptr);
    mPlot->resize(640, 480);
    mPlot->show();
}

void TestItemPosition::cleanup()
{
    delete mPlot;
    mPlot = nullptr;
}

void TestItemPosition::viewportRatioAndRatioOffsetRoundTrip()
{
    auto* item = laidOutTextItem(mPlot);
    const QRect viewport = mPlot->viewport();
    item->position->set(QCP::ViewportRatio { 0.25, 0.75 });
    const QCP::Position viewportPosition = item->position->asPosition();
    QVERIFY(std::holds_alternative<QCP::ViewportRatio>(viewportPosition));
    QCOMPARE(std::get<QCP::ViewportRatio>(viewportPosition), (QCP::ViewportRatio { 0.25, 0.75 }));
    QCOMPARE(item->position->pixelPosition(),
             QPointF(viewport.left() + 0.25 * viewport.width(),
                     viewport.top() + 0.75 * viewport.height()));
    QCOMPARE(item->position->type(), QCPItemPosition::ptViewportRatio);

    const QCP::RatioOffset offset { QCP::AxisRatio { 0.5, 0.25 }, QCP::PixelOffset { 10, -4 } };
    item->position->set(offset);
    const QCP::Position ratioPosition = item->position->asPosition();
    QVERIFY(std::holds_alternative<QCP::RatioOffset>(ratioPosition));
    QCOMPARE(std::get<QCP::RatioOffset>(ratioPosition), offset);
    QCOMPARE(item->position->type(), QCPItemPosition::ptAxisRectRatio);
    const QCP::Pixels corner = mPlot->axisRect()->ratioTransform().map(offset.at);
    QCOMPARE(item->position->pixelPosition(), QPointF(corner.x + 10, corner.y - 4));

    // setPixelPosition keeps the space and type: a ratio-offset position moves to the new pixel.
    item->position->setPixelPosition(QCP::Pixels { corner.x + 20, corner.y + 30 });
    QVERIFY(std::holds_alternative<QCP::AxisRatio>(item->position->asPosition()));
    QCOMPARE(item->position->type(), QCPItemPosition::ptAxisRectRatio);
}

void TestItemPosition::axisRectAbsoluteIsOffsetByAxisRectOrigin()
{
    QCPItemText* item = laidOutTextItem(mPlot);
    const QPoint origin = mPlot->axisRect()->topLeft();
    // A non-trivial left/top margin is what makes this distinct from ptAbsolute.
    QVERIFY(origin.x() > 0);
    QVERIFY(origin.y() > 0);

    item->position->setType(QCPItemPosition::ptAxisRectAbsolute);
    item->position->setCoords(10, 20);

    QCOMPARE(item->position->pixelPosition(), QPointF(origin.x() + 10, origin.y() + 20));
}

void TestItemPosition::axisRectAbsoluteFollowsAxisRectOnResize()
{
    QCPItemText* item = laidOutTextItem(mPlot);
    item->position->setType(QCPItemPosition::ptAxisRectAbsolute);
    item->position->setCoords(10, 20);

    mPlot->resize(900, 700);
    mPlot->replot();
    const QPoint origin = mPlot->axisRect()->topLeft();

    QCOMPARE(item->position->pixelPosition(), QPointF(origin.x() + 10, origin.y() + 20));
    // The stored coords are the offset; only the resolved pixel position moves.
    QCOMPARE(item->position->coords(), QPointF(10, 20));
}

void TestItemPosition::axisRectAbsoluteSetPixelPositionRoundTrips()
{
    QCPItemText* item = laidOutTextItem(mPlot);
    item->position->setType(QCPItemPosition::ptAxisRectAbsolute);
    const QPoint origin = mPlot->axisRect()->topLeft();

    item->position->setPixelPosition(QCP::Pixels { double(origin.x() + 33), double(origin.y() + 44) });

    QCOMPARE(item->position->coords(), QPointF(33, 44));
    QCOMPARE(item->position->pixelPosition(), QPointF(origin.x() + 33, origin.y() + 44));
}

void TestItemPosition::axisRectAbsoluteRespectsParentAnchor()
{
    QCPItemText* anchorItem = laidOutTextItem(mPlot);
    anchorItem->position->setType(QCPItemPosition::ptAbsolute);
    anchorItem->position->set(QCP::Pixels { 100, 50 });

    QCPItemText* item = mPlot->add<QCPItemText>();
    item->position->setType(QCPItemPosition::ptAxisRectAbsolute);
    item->position->set(anchorItem->position + QCP::PixelOffset { 10, 20 });

    // A parent anchor takes precedence over the axis rect origin, mirroring
    // ptAxisRectRatio's behaviour.
    QCOMPARE(item->position->pixelPosition(), QPointF(110, 70));
}

void TestItemPosition::absoluteRemainsWidgetRelative()
{
    QCPItemText* item = laidOutTextItem(mPlot);
    item->position->setType(QCPItemPosition::ptAbsolute);
    item->position->set(QCP::Pixels { 10, 20 });

    // Guards against a fix that makes every static type axis-rect-relative.
    QCOMPARE(item->position->pixelPosition(), QPointF(10, 20));
}

void TestItemPosition::textRotatedHitTest()
{
    // The hit test is the rotated box, not the box the text was measured in.
    QCPItemText* item = laidOutTextItem(mPlot);
    item->setText(QStringLiteral("abcdefgh")); // wide, so a rotation moves the corners far
    item->position->setType(QCPItemPosition::ptAxisRectRatio);
    item->position->set(QCP::AxisRatio { 0.5, 0.5 });
    item->setPositionAlignment(Qt::AlignCenter);
    mPlot->replot();

    const QPointF centre = item->position->pixelPosition();
    const QPointF flatCorner = item->topRight->pixelPosition();

    item->setRotation(QCP::Degrees { 45 });
    mPlot->replot();
    const QPointF rotatedCorner = item->topRight->pixelPosition();
    QVERIFY2(QLineF(flatCorner, rotatedCorner).length() > 10,
             "the rotation did not move the corner: the case proves nothing");

    const auto hits = [item](const QPointF& at)
    {
        const double distance = item->selectTest(at, false);
        return distance >= 0 && distance <= item->parentPlot()->selectionTolerance().px;
    };
    QVERIFY2(hits(centre + 0.9 * (rotatedCorner - centre)),
             "a point inside the rotated box is not hit");
    QVERIFY2(!hits(centre + 0.95 * (flatCorner - centre)),
             "a point outside the rotated box is hit");
}

void TestItemPosition::textAnchorParentDeletedKeepsPlace()
{
    // The child is anchored to the parent's corner: deleting the parent must not move the child,
    // least of all to pixel zero.
    auto* parent = laidOutTextItem(mPlot);
    parent->position->setType(QCPItemPosition::ptAbsolute);
    parent->position->set(QCP::Pixels { 120, 90 });
    parent->setText(QStringLiteral("parent"));

    auto child = mPlot->add<QCPItemText>();
    child->position->setType(QCPItemPosition::ptAbsolute);
    child->position->set(parent->bottomRight + QCP::PixelOffset { 5, 7 });
    mPlot->replot();
    const QPointF before = child->position->pixelPosition();
    QVERIFY2(before.x() > 100 && before.y() > 100, "the child is not where the anchor is");

    mPlot->removeItem(QCPHandle<QCPItem>(parent)); // deletes it
    mPlot->replot();
    const QPointF after = child->position->pixelPosition();
    QVERIFY2(qAbs(after.x() - before.x()) <= 1.0,
             qPrintable(QStringLiteral("x moved from %1 to %2").arg(before.x()).arg(after.x())));
    QVERIFY2(qAbs(after.y() - before.y()) <= 1.0,
             qPrintable(QStringLiteral("y moved from %1 to %2").arg(before.y()).arg(after.y())));
}

void TestItemPosition::oneAxisAnchoredTextFollowsItsAnchor()
{
    // A position QCP::Position cannot express (here: x on an item's anchor, y a ratio) is recorded
    // as the pixels it had at that instant. Nothing in the recording moves them, so the recording
    // must be remade; the count is the observable, because a text always re-records on an export.
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    auto anchorItem = mPlot->add<QCPItemText>();
    anchorItem->setText(QStringLiteral("anchor"));
    anchorItem->position->set(QCP::Data { 2.0, 5.0 }); // plot coordinates: a pan moves it
    anchorItem->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);

    auto text = mPlot->add<CountingText>();
    text->setText(QStringLiteral("label"));
    text->position->setType(QCPItemPosition::ptAxisRectRatio);
    text->position->set(QCP::AxisRatio { 0, 0.5 });
    text->position->setParentAnchorX(anchorItem->bottomRight);
    mPlot->replot();

    const int recorded = text->recordings();
    const double before = text->position->pixelPosition().x();
    QVERIFY2(recorded > 0, "the first frame must record");

    mPlot->xAxis->setRange(4, 14); // a pan: the anchor moves, nothing marks the text
    mPlot->replot();

    QVERIFY2(text->position->pixelPosition().x() < before - 50,
             "the anchor did not move: the case proves nothing");
    QVERIFY2(text->recordings() > recorded, "the text did not follow its anchor");
}

void TestItemPosition::axisRectAbsoluteTextFollowsTheAxisRect()
{
    // The same snapshot problem in its other form: an axis-rect pixel position follows a margin
    // change, so the recording that holds its pixels must be remade when the frame is redrawn.
    auto text = mPlot->add<CountingText>();
    text->setText(QStringLiteral("label"));
    text->position->setType(QCPItemPosition::ptAxisRectAbsolute);
    text->position->setCoords(20, 30);
    mPlot->replot();

    const int recorded = text->recordings();
    const double before = text->position->pixelPosition().x();
    QVERIFY2(recorded > 0, "the first frame must record");

    QCPAxisRect* axisRect = mPlot->axisRect();
    axisRect->setAutoMargins(axisRect->autoMargins() & ~QCP::msLeft);
    axisRect->setMargins(axisRect->margins() + QMargins(40, 0, 0, 0));
    text->layer()->invalidatePaintBuffer(); // a layout change alone leaves this layer's buffer
    mPlot->replot();

    QVERIFY2(text->position->pixelPosition().x() > before + 20,
             "the axis rect did not move: the case proves nothing");
    QVERIFY2(text->recordings() > recorded, "the text did not follow the axis rect");
}

void TestItemPosition::parentDeletedBeforeAnyFrameKeepsPlace()
{
    // A child of a live parent reports where it is; the one whose parent is deleted before any frame
    // or hit test asked for a pixel must keep exactly that pixel, not zero. Each way of attaching
    // holds its own side, so all three are checked.
    const auto attach = [](QCPItemText* parent, const QCPItemPositionOps child, int axes)
    {
        if (axes & 1)
            child.setParentAnchorX(parent->bottomRight);
        if (axes & 2)
            child.setParentAnchorY(parent->bottomRight);
    };
    const auto newText = [this]()
    {
        auto text = mPlot->add<QCPItemText>();
        text->position->setType(QCPItemPosition::ptAbsolute);
        text->position->set(QCP::Pixels { 400, 300 });
        text->setText(QStringLiteral("reference"));
        return text;
    };
    const auto newChild = [this]()
    {
        auto child = mPlot->add<QCPItemText>();
        child->position->setType(QCPItemPosition::ptAbsolute);
        child->position->set(QCP::Pixels { 5, 7 });
        return child;
    };

    for (const int axes : { 3, 1, 2 }) // both, x only, y only
    {
        auto reference = newText();
        QCPItemText* live = newChild();
        attach(reference, live->position, axes);
        mPlot->replot(); // a frame: the anchor reports its pixel
        const QPointF expected = live->position->pixelPosition();

        auto doomed = newText(); // the same box, so the same anchor pixel
        QCPItemText* orphan = newChild();
        attach(doomed, orphan->position, axes);
        mPlot->removeItem(QCPHandle<QCPItem>(doomed));; // no frame and no hit test between attach and delete

        const QPointF after = orphan->position->pixelPosition();
        QVERIFY2(qAbs(after.x() - expected.x()) <= 1 && qAbs(after.y() - expected.y()) <= 1,
                 qPrintable(QStringLiteral("axes %1: the child moved from %2,%3 to %4,%5")
                                .arg(axes)
                                .arg(expected.x())
                                .arg(expected.y())
                                .arg(after.x())
                                .arg(after.y())));
    }
}

// SciQLop#151: an item anchored far outside the view has a pixel position beyond int range (or NaN).
// QRect arithmetic on it overflowed, which Qt 6.11's checked QRect turns into an abort on mouse move
// (selectTest) or on draw.
using ItemFactory = std::function<QCPItem*(QCustomPlot*)>;
Q_DECLARE_METATYPE(ItemFactory)

void TestItemPosition::setRefusedAnchorIsReported()
{
    mPlot->replot();
    auto parent = mPlot->add<QCPItemText>();
    parent->position->set(QCP::Data { 100, 100 });
    auto child = mPlot->add<QCPItemText>();
    child->position->set(QCP::Data { 200, 200 });

    // The child follows the parent: an anchor the plot can resolve.
    child->position->set(parent->position + QCP::PixelOffset { 5, 6 });
    QCOMPARE(child->position->parentAnchor(), parent->position);

    // The reverse link closes a cycle: set() must leave the position alone and say why.
    QTest::ignoreMessage(QtDebugMsg, QRegularExpression(QStringLiteral("the anchor was refused")));
    test_misuse::calls.clear();
    const auto previous = qcp::setMisuseHandler(test_misuse::record);
    const QPointF before = parent->position->pixelPosition();
    parent->position->set(child->position + QCP::PixelOffset { 5, 6 });
    qcp::setMisuseHandler(previous);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY2(!parent->position->parentAnchor(), "a refused anchor was attached");
    QCOMPARE(parent->position->pixelPosition(), before);
}

// The conversion once called itself: clang proved the endless recursion undefined and trapped.
void TestItemPosition::aPositionConvertsToItsAnchor()
{
    auto item = mPlot->add<QCPItemText>();
    const QCPItemAnchorOps anchor = item->position;
    QVERIFY(anchor.get() == item->position.get());
    const QCP::AnchorOffset offset = item->position + QCP::PixelOffset { 5, 6 };
    QVERIFY(offset.anchor && offset.anchor->get() == item->position.get());
}

void TestItemPosition::mixedPlotCoordinatePairsKeepTheKeyAndValueRole()
{
    // A position with one plot-coordinate slot is a key and a value (milestone 3, round C): the X
    // slot holds the key, the Y slot the value. On a vertical key axis the key runs along screen y
    // and the value along screen x, so the plot slot's number goes through its own axis and the
    // other slot's number takes the other screen axis with its own type's formula. A horizontal key
    // axis keeps every slot on the screen axis it names.
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();
    const QRectF rect(mPlot->axisRect()->rect());
    const QRectF viewport = mPlot->viewport();

    using Type = QCPItemPosition::PositionType;

    struct Case
    {
        Type type;
        bool plotOnX; // the X slot holds the plot coordinate (the key), the Y slot the other number
        bool keyVertical;
        double plotCoord;
        double otherCoord;
    };

    const QList<Case> cases = {
        { Type::ptAbsolute, true, true, 3.0, 111.5 },
        { Type::ptAbsolute, false, true, 7.0, 111.5 },
        { Type::ptViewportRatio, true, true, 3.0, 0.25 },
        { Type::ptViewportRatio, false, true, 7.0, 0.25 },
        { Type::ptAxisRectRatio, true, true, 3.0, 0.25 },
        { Type::ptAxisRectRatio, false, true, 7.0, 0.25 },
        { Type::ptAxisRectAbsolute, true, true, 3.0, 40.0 },
        { Type::ptAxisRectAbsolute, false, true, 7.0, 40.0 },
        // The horizontal-key controls: unchanged, each slot on the screen axis it is named for.
        { Type::ptAbsolute, true, false, 3.0, 111.5 },
        { Type::ptAbsolute, false, false, 7.0, 111.5 },
        { Type::ptViewportRatio, true, false, 3.0, 0.25 },
        { Type::ptViewportRatio, false, false, 7.0, 0.25 },
        { Type::ptAxisRectRatio, true, false, 3.0, 0.25 },
        { Type::ptAxisRectRatio, false, false, 7.0, 0.25 },
        { Type::ptAxisRectAbsolute, true, false, 3.0, 40.0 },
        { Type::ptAxisRectAbsolute, false, false, 7.0, 40.0 },
    };
    const auto name = [](const Case& c)
    {
        return QStringLiteral("type %1, plot on %2, %3 key")
            .arg(int(c.type))
            .arg(c.plotOnX ? "x" : "y")
            .arg(c.keyVertical ? "vertical" : "horizontal");
    };

    for (const Case& c : cases)
    {
        QCPAxis* keyAxis = c.keyVertical ? mPlot->yAxis : mPlot->xAxis;
        QCPAxis* valueAxis = c.keyVertical ? mPlot->xAxis : mPlot->yAxis;
        auto item = mPlot->add<QCPItemRect>();
        const QList<QCPItemPosition*> positions = qcp::pointers(item->positions());
        for (QCPItemPosition* position : positions)
        {
            position->setAxes(QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis));
            position->setTypeX(c.plotOnX ? Type::ptPlotCoords : c.type);
            position->setTypeY(c.plotOnX ? c.type : Type::ptPlotCoords);
            position->setCoords(c.plotOnX ? c.plotCoord : c.otherCoord,
                                c.plotOnX ? c.otherCoord : c.plotCoord);
        }
        const QCPItemPosition* position = positions.first();

        // The other slot's screen axis: with the key on screen y, the value slot (Y) owns screen x;
        // with the key on screen x, the Y slot owns screen y.
        const bool otherHorizontal = c.keyVertical ? c.plotOnX : !c.plotOnX;
        double other = 0;
        switch (c.type)
        {
            case Type::ptAbsolute:
                other = c.otherCoord;
                break;
            case Type::ptViewportRatio:
                other = otherHorizontal ? viewport.left() + c.otherCoord * viewport.width()
                                        : viewport.top() + c.otherCoord * viewport.height();
                break;
            case Type::ptAxisRectRatio:
                other = otherHorizontal ? rect.left() + c.otherCoord * rect.width()
                                        : rect.top() + c.otherCoord * rect.height();
                break;
            case Type::ptAxisRectAbsolute:
                other = (otherHorizontal ? rect.left() : rect.top()) + c.otherCoord;
                break;
            case Type::ptPlotCoords:
                QFAIL("the case names a plot-coordinate type as the other slot");
        }

        // The plot slot's axis follows its slot: X is the key, Y the value, whatever the
        // orientation.
        const QCPAxis* plotAxis = c.plotOnX ? keyAxis : valueAxis;
        const double plotPixel = plotAxis->coordToPixel(c.plotCoord);
        const bool plotHorizontal = (c.plotOnX != c.keyVertical);
        const QPointF expected
            = plotHorizontal ? QPointF(plotPixel, other) : QPointF(other, plotPixel);

        QVERIFY2(qFuzzyCompare(position->pixelPosition().x() + 1, expected.x() + 1)
                     && qFuzzyCompare(position->pixelPosition().y() + 1, expected.y() + 1),
                 qPrintable(QStringLiteral("%1: pixelPosition %2,%3, expected %4,%5")
                                .arg(name(c))
                                .arg(position->pixelPosition().x())
                                .arg(position->pixelPosition().y())
                                .arg(expected.x())
                                .arg(expected.y())));

        // The item index boxes the same numbers as key and value, so its box must agree with the
        // pixels: a mismatch here is the same slot-crossing bug on the culling path.
        const std::optional<QCPItemExtent> extent = static_cast<const QCPItem*>(item)->indexExtent();
        QVERIFY2(extent.has_value(), qPrintable(name(c)));
        QCOMPARE(extent->keyAxis, keyAxis);
        QCOMPARE(extent->valueAxis, valueAxis);
        const double infinity = std::numeric_limits<double>::infinity();
        if (c.plotOnX)
        {
            QCOMPARE(extent->box.keyLower, c.plotCoord);
            QCOMPARE(extent->box.keyUpper, c.plotCoord);
            QCOMPARE(extent->box.valueLower, -infinity);
            QCOMPARE(extent->box.valueUpper, infinity);
        }
        else
        {
            QCOMPARE(extent->box.keyLower, -infinity);
            QCOMPARE(extent->box.keyUpper, infinity);
            QCOMPARE(extent->box.valueLower, c.plotCoord);
            QCOMPARE(extent->box.valueUpper, c.plotCoord);
        }
    }
}

void TestItemPosition::farOffscreenItemsDoNotOverflow_data()
{
    QTest::addColumn<ItemFactory>("make");
    QTest::addColumn<double>("coord");
    const QList<QPair<const char*, ItemFactory>> items = {
        {"text", [](QCustomPlot* p) { auto i = p->add<QCPItemText>(); i->setText("label"); return i; }},
        {"richtext", [](QCustomPlot* p) { auto i = p->add<QCPItemRichText>(); i->setHtml("<b>label</b>"); return i; }},
        {"pixmap", [](QCustomPlot* p) { auto i = p->add<QCPItemPixmap>(); i->setPixmap(QPixmap(16, 16)); return i; }},
        {"tracer", [](QCustomPlot* p) { return p->add<QCPItemTracer>(); }},
        {"rect", [](QCustomPlot* p) { return p->add<QCPItemRect>(); }},
        {"ellipse", [](QCustomPlot* p) { return p->add<QCPItemEllipse>(); }},
        {"line", [](QCustomPlot* p) { return p->add<QCPItemLine>(); }},
        {"curve", [](QCustomPlot* p) { return p->add<QCPItemCurve>(); }},
        {"bracket", [](QCustomPlot* p) { return p->add<QCPItemBracket>(); }},
        {"straightline", [](QCustomPlot* p) { return p->add<QCPItemStraightLine>(); }},
        {"vspan", [](QCustomPlot* p) { return p->add<QCPItemSpan>(Qt::Vertical); }},
        {"hspan", [](QCustomPlot* p) { return p->add<QCPItemSpan>(Qt::Horizontal); }},
        {"rspan", [](QCustomPlot* p) { return p->add<QCPItemRSpan>(); }},
    };
    for (const auto& [name, make] : items)
    {
        QTest::newRow(qPrintable(QString("%1/huge").arg(name))) << make << 1e12;
        QTest::newRow(qPrintable(QString("%1/nan").arg(name))) << make << qQNaN();
    }
}

void TestItemPosition::farOffscreenItemsDoNotOverflow()
{
    QFETCH(ItemFactory, make);
    QFETCH(double, coord);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();
    QCPItem* item = make(mPlot);
    const auto positions = item->positions();
    for (int i = 0; i < positions.size(); ++i)
        positions[i]->set(QCP::Data { coord + i, coord + 2 * i });

    QVERIFY(item->selectTest(QPointF(100, 100), false) != 0);
    QVERIFY(!mPlot->toPixmap(QCPExportOptions { .size = QSize(400, 300) }).isNull());
}

void TestItemPosition::setPixelPositionWithAVerticalKeyRoundTrips()
{
    // A vertical key axis puts the key on screen y and the value on screen x: the X slot holds the
    // key, the Y slot the value, so setPixelPosition must take the key from the screen y and the
    // value from the screen x. Reading the already-overwritten slot number is the old bug.
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->replot();
    QCPAxis* keyAxis = mPlot->yAxis;
    QCPAxis* valueAxis = mPlot->xAxis;
    QCOMPARE(keyAxis->orientation(), Qt::Vertical);
    QCOMPARE(valueAxis->orientation(), Qt::Horizontal);

    auto item = mPlot->add<QCPItemText>();
    QCPItemPosition* position = item->positions().first().get();
    position->setAxes(QCPHandle<QCPAxis>(keyAxis), QCPHandle<QCPAxis>(valueAxis));
    position->setType(QCPItemPosition::ptPlotCoords);
    position->set(QCP::Data { 3.0, 7.0 });
    const QPointF pixel = position->pixelPosition();

    position->set(QCP::Data { 0.0, 0.0 });
    position->setPixelPosition(QCP::Pixels { pixel });

    QVERIFY2(qFuzzyCompare(position->key() + 1.0, 4.0),
             qPrintable(QStringLiteral("key %1, expected 3").arg(position->key())));
    QVERIFY2(qFuzzyCompare(position->value() + 1.0, 8.0),
             qPrintable(QStringLiteral("value %1, expected 7").arg(position->value())));
    QVERIFY2(qFuzzyCompare(position->pixelPosition().x() + 1.0, pixel.x() + 1.0)
                 && qFuzzyCompare(position->pixelPosition().y() + 1.0, pixel.y() + 1.0),
             qPrintable(QStringLiteral("pixel %1,%2, expected %3,%4")
                            .arg(position->pixelPosition().x())
                            .arg(position->pixelPosition().y())
                            .arg(pixel.x())
                            .arg(pixel.y())));
}

void TestItemPosition::nanCoordsGiveZeroPixel_data()
{
    QTest::addColumn<int>("path");
    QTest::newRow("plain: plot coordinates on live axes") << 0;
    QTest::newRow("frame: plot coordinates on a system without axes") << 1;
    QTest::newRow("anchored frame: plot coordinates on a system with parent anchors") << 2;
    QTest::newRow("data and ratio: plot key and axis-rect ratio value on live axes") << 3;
}

void TestItemPosition::nanCoordsGiveZeroPixel()
{
    QFETCH(int, path);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    QCPItemText* item = mPlot->add<QCPItemText>();
    if (path == 0 || path == 3)
    {
        item->position->setAxes(QCPHandle<QCPAxis>(mPlot->xAxis), QCPHandle<QCPAxis>(mPlot->yAxis));
    }
    else
    {
        auto* polar = new QCPPolarArea(mPlot);
        QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(polar)));
        polar->angularAxis()->setRange(0, 360);
        polar->radialAxis()->setRange(0, 1);
        mPlot->replot();
        item->position->setSystem(polar->system(polar->angularAxis(), polar->radialAxis()));
    }
    if (path == 2)
    {
        QCPItemText* anchorItem = mPlot->add<QCPItemText>();
        anchorItem->position->setType(QCPItemPosition::ptAbsolute);
        anchorItem->position->set(QCP::Pixels { 100, 50 });
        item->position->setParentAnchor(anchorItem->position);
    }
    // Typed last: attaching a parent anchor can reset the type.
    item->position->setType(QCPItemPosition::ptPlotCoords);
    if (path == 3)
        item->position->setTypeY(QCPItemPosition::ptAxisRectRatio);
    if (path == 3)
        item->position->set(QCP::DataXRatioY { qQNaN(), 0.5 });
    else
        item->position->set(QCP::Data { qQNaN(), qQNaN() });

    const QPointF pixel = item->position->pixelPosition();
    if (path == 3)
    {
        // Only the NaN key is clamped: the ratio value still lands on the axis rect's centre line.
        const QRectF areaRect(mPlot->axisRect()->rect());
        QCOMPARE(pixel.x(), 0.0);
        QCOMPARE(pixel.y(), areaRect.top() + 0.5 * areaRect.height());
        return;
    }
    QCOMPARE(pixel, QPointF(0, 0));
}

void TestItemPosition::aFunctionAnchorFollowsData()
{
    auto item = mPlot->add<AnchorItem>(QCP::Data { 2, 3 });
    const auto expected = [this] {
        return QPointF(mPlot->xAxis->coordToPixel(2), mPlot->yAxis->coordToPixel(3));
    };
    QCOMPARE(item->at->pixelPosition(), expected());

    mPlot->xAxis->setRange(0, 5);
    QCOMPARE(item->at->pixelPosition(), expected());
}

void TestItemPosition::anAnchorResolvedDuringAPaintKeepsTheOuterFrame()
{
    mPlot->yAxis2->setVisible(true);
    mPlot->xAxis->setRange(0, 10);
    mPlot->yAxis->setRange(0, 10);
    mPlot->yAxis2->setRange(0, 100);

    auto rect = mPlot->add<QCPItemRect>();
    rect->topLeft->set(QCP::Data { 1, 1 });
    rect->bottomRight->set(QCP::Data { 2, 3 });

    // The line replays through the second axis pair, and its start names an anchor of the rect,
    // which measures through the first: resolving it must not move the line's own frame.
    auto line = mPlot->add<QCPItemLine>();
    line->start->setAxes(mPlot->xAxis, mPlot->yAxis2);
    line->end->setAxes(mPlot->xAxis, mPlot->yAxis2);
    line->start->setParentAnchor(rect->bottom);
    line->end->set(QCP::Data { 2, 4 });
    mPlot->replot();

    const QPointF onTheSecondAxis(mPlot->xAxis->coordToPixel(2), mPlot->yAxis2->coordToPixel(4));
    const QPointF onTheFirstAxis(mPlot->xAxis->coordToPixel(2), mPlot->yAxis->coordToPixel(4));
    QVERIFY2(qAbs(onTheSecondAxis.y() - onTheFirstAxis.y()) > 20,
             "the two value axes must map 4 far apart");
    const double distance = line->selectTest(onTheSecondAxis, false, nullptr);
    QVERIFY2(distance >= 0.0 && distance < 1.0,
             qPrintable(QStringLiteral("the line must reach the second axis' mapping, not the "
                                       "first: a miss answers -1 (distance %1)").arg(distance)));
}

void TestItemPosition::aFunctionAnchorWithAPixelOffset()
{
    auto item = mPlot->add<AnchorItem>(QCP::Data { 2, 3 } + QCP::PixelOffset { 10, -5 });
    const QPointF expected(mPlot->xAxis->coordToPixel(2) + 10, mPlot->yAxis->coordToPixel(3) - 5);
    QCOMPARE(item->at->pixelPosition(), expected);
}

void TestItemPosition::anAnchorMadeBeforeThePlot()
{
    auto built = std::make_unique<AnchorItem>(QCP::Data { 2, 3 });
    AnchorItem* item = built.get();
    mPlot->add(std::move(built));

    const QPointF expected(mPlot->xAxis->coordToPixel(2), mPlot->yAxis->coordToPixel(3));
    QCOMPARE(item->at->pixelPosition(), expected);

    auto follower = mPlot->add<FollowerItem>();
    follower->position->setParentAnchor(item->at);
    QCOMPARE(follower->position->pixelPosition(), expected);
}

void TestItemPosition::aPositionlessItemOnASystemAreaMeasuresInItsSystem()
{
    // A system area names no axis pair: the item measures in that area's system, as a position on
    // it does, and never falls back to the plot's first Cartesian rect, where the same Data means
    // something else entirely.
    auto* polar = new QCPPolarArea(mPlot);
    QVERIFY(mPlot->plotLayout()->addElement(1, 0, std::unique_ptr<QCPPolarArea>(polar)));
    polar->angularAxis()->setRange(0, 360);
    polar->radialAxis()->setRange(0, 1);
    mPlot->replot();

    auto item = mPlot->add<AnchorItem>(QCP::Data { 90, 0.5 });
    item->setClipArea(QCPHandle<QCPArea>(polar));
    item->setClipToAxisRect(true);

    // What "measuring on that area" means, taken from a position that sits there.
    auto measured = mPlot->add<QCPItemEllipse>();
    measured->topLeft->setSystem(polar->system(polar->angularAxis(), polar->radialAxis()));
    measured->topLeft->setType(QCPItemPosition::ptPlotCoords);
    measured->topLeft->set(QCP::Data { 90, 0.5 });
    mPlot->replot();

    QVERIFY(mPlot->axisRect()); // the Cartesian rect is there, for the wrong answer to land in
    const QPointF onTheArea = measured->topLeft->pixelPosition();
    const QPointF here = item->at->pixelPosition();
    const double dx = here.x() - onTheArea.x();
    const double dy = here.y() - onTheArea.y();
    QVERIFY2(qSqrt(dx * dx + dy * dy) < 1.0,
             "a positionless item clipped to a polar area measures where a position on it does");
    const QPointF cartesian(mPlot->xAxis->coordToPixel(90), mPlot->yAxis->coordToPixel(0.5));
    const double cx = here.x() - cartesian.x();
    const double cy = here.y() - cartesian.y();
    QVERIFY2(qSqrt(cx * cx + cy * cy) > 20.0,
             "a positionless item clipped to a polar area does not measure in the plot's first rect");
}

void TestItemPosition::aPositionHangingFromAFunctionAnchorRepaintsWhenItMoves()
{
    auto source = mPlot->add<AnchorItem>(QCP::Data { 2, 3 });
    auto follower = mPlot->add<FollowerItem>();
    follower->position->setParentAnchor(source->at);

    const quint64 quiet = follower->generation();
    mPlot->replot();
    QCOMPARE(follower->generation(), quiet);

    source->where = QCP::Data { 4, 1 };
    source->update();
    QVERIFY2(follower->generation() > quiet, "the follower follows the anchor's move");
}

void TestItemPosition::positionMemberIsAHandle()
{
    static_assert(std::same_as<std::remove_cv_t<decltype(QCPItemText::position)>,
                               QCPItemPositionOps>);
}

void TestItemPosition::memberHandleReadsNoneAfterRemoval()
{
    test_misuse::Scoped misuse;
    QCPItemText* text = mPlot->add<QCPItemText>();
    auto kept = text->position;
    mPlot->removeItem(QCPHandle<QCPItem>(text));
    runDeferredDeletes();

    QVERIFY(!kept);
    kept.set(QCP::Data { 1, 2 });
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

void TestItemPosition::memberHandleReadsNoneRightAfterRemoval()
{
    test_misuse::Scoped misuse;
    QCPItemText* text = mPlot->add<QCPItemText>();
    auto kept = text->position;
    auto keptAnchor = text->left;
    mPlot->removeItem(QCPHandle<QCPItem>(text));

    QVERIFY(!kept);
    QVERIFY(!keptAnchor);
    kept.set(QCP::Data { 1, 2 });
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
}

void TestItemPosition::anchorOffsetKeptPastRemovalIsRefused()
{
    test_misuse::Scoped misuse;
    QCPItemText* label = mPlot->add<QCPItemText>();
    QCPItemText* other = mPlot->add<QCPItemText>();
    other->position->setType(QCPItemPosition::ptAbsolute);
    other->position->set(QCP::Pixels { 40, 50 });
    const QCP::Position stored = label->left + QCP::PixelOffset { 5, 5 };
    const QPointF before = other->position->pixelPosition();

    mPlot->removeItem(QCPHandle<QCPItem>(label));
    runDeferredDeletes();
    other->position->set(stored);

    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QCOMPARE(other->position->pixelPosition(), before);
    QVERIFY(!other->position->parentAnchor());
}

void TestItemPosition::attachingToARemovedItemsAnchorReports()
{
    test_misuse::Scoped misuse;
    QCPItemText* parent = mPlot->add<QCPItemText>();
    auto keptAnchor = parent->left;
    QCPItemText* child = mPlot->add<QCPItemText>();
    mPlot->removeItem(QCPHandle<QCPItem>(parent));

    child->position->setParentAnchor(keptAnchor);

    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY(!child->position->parentAnchor());
}

void TestItemPosition::deadPositionAsParentAnchorIsRefused()
{
    test_misuse::Scoped misuse;
    QCPItemText* parent = mPlot->add<QCPItemText>();
    auto deadPosition = parent->position;
    QCPItemText* child = mPlot->add<QCPItemText>();
    child->position->setType(QCPItemPosition::ptAbsolute);
    child->position->set(QCP::Pixels { 200, 200 });
    const QPointF before = child->position->pixelPosition();

    mPlot->removeItem(QCPHandle<QCPItem>(parent));
    runDeferredDeletes();
    child->position->setParentAnchor(deadPosition);

    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY2(!child->position->parentAnchor(), "a dead position was attached as a parent");
    QCOMPARE(child->position->pixelPosition(), before);
}

void TestItemPosition::parentAnchorTakesAHandle()
{
    QCPItemText* label = mPlot->add<QCPItemText>();
    QCPItemLine* arrow = mPlot->add<QCPItemLine>();
    arrow->start->setParentAnchor(label->left);
    QCOMPARE(arrow->start->parentAnchor().name(), QStringLiteral("left"));
}

void TestItemPosition::axesAndAreasOfAnotherPlotAreRefused()
{
    const test_misuse::Scoped misuse;
    QCustomPlot other;
    const auto line = mPlot->add<QCPItemLine>();
    line->start->setAxes(other.xAxis, other.yAxis);
    QCOMPARE(test_misuse::calls.size(), std::size_t(1));
    QVERIFY(line->start->keyAxis() == mPlot->xAxis);
    line->start->setAxisRect(other.axisRect());
    QCOMPARE(test_misuse::calls.size(), std::size_t(2));
    QVERIFY(line->start->area() == mPlot->axisRect());
}
