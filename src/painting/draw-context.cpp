#include "draw-context.h"

#include "draw-commands.h"
#include "raster-fallback.h"

#include "../axis/axis.h"
#include "../coordinate-system.h"
#include "../core.h"
#include "../datasource/graph-resampler.h"
#include "../items/item.h"
#include "../layoutelements/layoutelement-axisrect.h"
#include "../misuse.h"
#include "../theme.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>
#include <variant>

namespace
{
using Limit = std::numeric_limits<double>;

bool finite(double value)
{
    return std::isfinite(value);
}

//! The data box one command contributes, before it is merged into the recording's.
struct Extent
{
    bool keyBounded = true;
    bool valueBounded = true;
    //! True when the command carries no sample at all: it is neutral, it does not touch the box.
    bool empty = false;
    double keyLower = Limit::infinity();
    double keyUpper = -Limit::infinity();
    double valueLower = Limit::infinity();
    double valueUpper = -Limit::infinity();
    //! True when a position here is a data point carrying a pixel offset: its box names the point,
    //! not where the command lands, so it feeds the data extent but never the index.
    bool holdsOffset = false;

    void key(double value)
    {
        if (!finite(value))
            return;
        keyLower = std::min(keyLower, value);
        keyUpper = std::max(keyUpper, value);
    }

    void value(double value)
    {
        if (!finite(value))
            return;
        valueLower = std::min(valueLower, value);
        valueUpper = std::max(valueUpper, value);
    }

    //! A side with no usable sample is not bounded by this command: a NaN or a gap says nothing.
    void settle()
    {
        if (!(keyLower <= keyUpper))
            keyBounded = false;
        if (!(valueLower <= valueUpper))
            valueBounded = false;
    }

    void merge(const Extent& other)
    {
        empty = empty && other.empty;
        keyBounded = keyBounded && other.keyBounded;
        valueBounded = valueBounded && other.valueBounded;
        keyLower = std::min(keyLower, other.keyLower);
        keyUpper = std::max(keyUpper, other.keyUpper);
        valueLower = std::min(valueLower, other.valueLower);
        valueUpper = std::max(valueUpper, other.valueUpper);
        holdsOffset = holdsOffset || other.holdsOffset;
    }
};

//! Every point is data on both axes, which is what a data-space series gives.
Extent extentOf(const std::vector<QPointF>& data)
{
    Extent extent;
    extent.empty = data.empty();
    for (const QPointF& point : data)
    {
        extent.key(point.x());
        extent.value(point.y());
    }
    extent.settle();
    return extent;
}

Extent extentOf(std::span<const QCP::Position> positions)
{
    Extent extent;
    extent.empty = positions.empty();
    for (const QCP::Position& position : positions)
    {
        if (const auto* data = std::get_if<QCP::Data>(&position))
        {
            extent.key(data->x);
            extent.value(data->y);
        }
        else if (const auto* offset = std::get_if<QCP::DataOffset>(&position))
        {
            // The data point is the only data here: the offset is a pixel displacement, and no data
            // box can hold it.
            extent.key(offset->at.x);
            extent.value(offset->at.y);
            extent.holdsOffset = true;
        }
        else if (const auto* mixed = std::get_if<QCP::DataXRatioY>(&position))
        {
            extent.valueBounded = false;
            extent.key(mixed->x);
        }
        else if (const auto* mixed = std::get_if<QCP::RatioXDataY>(&position))
        {
            extent.keyBounded = false;
            extent.value(mixed->y);
        }
        else // pixels, an axis-rect ratio or an anchored offset: no data coordinate at all
        {
            extent.keyBounded = false;
            extent.valueBounded = false;
        }
    }
    extent.settle();
    return extent;
}

Extent unboundedExtent()
{
    Extent extent;
    extent.keyBounded = false;
    extent.valueBounded = false;
    extent.settle();
    return extent;
}

//! A command that says nothing about the data box: neutral, it leaves the box as it was.
Extent neutralExtent()
{
    Extent extent;
    extent.empty = true;
    return extent;
}

//! The data box of a single position: its coordinates when both are data, nothing otherwise. A
//! glyph hangs off its anchor by an amount only the painter knows, so the anchor is all it claims.
Extent extentOfPosition(const QCP::Position& position)
{
    Extent extent;
    if (const auto* data = std::get_if<QCP::Data>(&position))
    {
        extent.key(data->x);
        extent.value(data->y);
        extent.settle();
        return extent;
    }
    if (const auto* offset = std::get_if<QCP::DataOffset>(&position))
    {
        extent.key(offset->at.x); // the offset is pixels: the data box knows only the point
        extent.value(offset->at.y);
        extent.holdsOffset = true;
        extent.settle();
        return extent;
    }
    return neutralExtent();
}

QCPDataBox boxOf(const Extent& extent)
{
    return QCPDataBox { extent.keyBounded ? extent.keyLower : -Limit::infinity(),
                        extent.keyBounded ? extent.keyUpper : Limit::infinity(),
                        extent.valueBounded ? extent.valueLower : -Limit::infinity(),
                        extent.valueBounded ? extent.valueUpper : Limit::infinity() };
}

bool holdsAnchor(const QCP::Position& position)
{
    return std::holds_alternative<QCP::AnchorOffset>(position);
}

//! Whether any position of \a command satisfies \a predicate. The one place a command's positions
//! are read: a new command registers here once, for anchors and offsets alike.
template <typename Predicate>
bool anyPosition(const qcp::QCPDrawCommand& command, Predicate predicate)
{
    const auto anyOf = [&predicate](std::span<const QCP::Position> positions)
    { return std::any_of(positions.begin(), positions.end(), predicate); };
    return std::visit(
        [&anyOf, &predicate](const auto& value) -> bool
        {
            using Command = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<Command, qcp::PolylinePositionsCmd>
                          || std::is_same_v<Command, qcp::PolygonCmd>)
                return anyOf(value.points);
            else if constexpr (std::is_same_v<Command, qcp::RectCmd>
                               || std::is_same_v<Command, qcp::EllipseCmd>
                               || std::is_same_v<Command, qcp::ImageCmd>
                               || std::is_same_v<Command, qcp::LineCmd>
                               || std::is_same_v<Command, qcp::RoundedRectCmd>
                               || std::is_same_v<Command, qcp::BoxedTextCmd>)
                return predicate(value.a) || predicate(value.b);
            else if constexpr (std::is_same_v<Command, qcp::CircleCmd>)
                return predicate(value.centre);
            else if constexpr (std::is_same_v<Command, qcp::TextCmd>)
                return predicate(value.at);
            else if constexpr (std::is_same_v<Command, qcp::PathCmd>)
                return predicate(value.origin);
            else
                return false;
        },
        command);
}

//! True when a command names a QCP::AnchorOffset, which an item owns and may take away.
bool holdsAnchor(const qcp::QCPDrawCommand& command)
{
    return anyPosition(command, [](const QCP::Position& position)
                       { return holdsAnchor(position); });
}

//! An unbounded side of \a extent says nothing about \a box: boxOf() leaves it at ±inf, so merging
//! keeps the recording's side unbounded too. A neutral extent never touches the box.
void mergeExtent(QCPDrawList::Box& box, const Extent& extent)
{
    if (!extent.empty)
        box.merge(boxOf(extent), extent.keyBounded, extent.valueBounded);
}

//! Records \a command with its \a data box (ranges, legend icon) and its \a index box (item index,
//! culling). A side is bounded only while every command so far is.
void record(QCPDrawList& list, qcp::QCPDrawCommand command, const Extent& data,
            const Extent& index)
{
    if (holdsAnchor(command))
        list.anchorDependent = true;
    if (list.commands.empty())
        list.id = qcpNextDrawListId(); // a re-recorded list is a new recording
    // A run opens where the tag changes, an untagged command included: a later tagged command must
    // not inherit the run that came before an untagged stretch. A recording that never tags a
    // command keeps no run at all.
    const auto open = list.tags.empty() ? QCPDrawList::Tag { } : list.tags.back();
    if (open.dataIndex != list.nextDataIndex || open.part != list.nextPart)
        list.tags.push_back(QCPDrawList::Tag { int(list.commands.size()), list.nextDataIndex,
                                               list.nextPart });
    mergeExtent(list.data, data);
    mergeExtent(list.index, index);
    if (qcp::needsRaster(command))
        ++list.rasterCommands;
    // The call-order facts a replay reads: a marker has a layer of its own, so it neither submits
    // to this one's GPU nor paints into its painter.
    const bool marker = std::holds_alternative<qcp::MarkersCmd>(command);
    const bool gpu = qcp::isGpuCommand(command);
    if (gpu && !marker)
        list.hasGpuContent = true;
    else if (!gpu)
    {
        list.hasPainterOnly = true;
        if (list.hasGpuContent)
            list.painterOverGpu = true;
    }
    list.commands.push_back(std::move(command));
}

void record(QCPDrawList& list, qcp::QCPDrawCommand command, const Extent& extent)
{
    // A data point with a pixel offset moves the command away from the point this box names: the
    // box feeds the data extent, and the index stays unbounded, as it does for a text at a data
    // anchor. extentOf() reported the offset, so the points are walked once.
    record(list, std::move(command), extent, extent.holdsOffset ? unboundedExtent() : extent);
}

/*!
  True when \a brush can join a batch whose brush is \a batchBrush.

  A batch keeps one brush, so a pattern, a texture or a gradient has to be the very same one: two
  different gradients with the same style would silently paint as one. A solid colour may differ,
  though - it becomes a per-box fill, which is how a selected bar keeps its colour in the batch.

  A brush the GPU cannot fill needs the raster fallback, and a batch that needs one is a single image
  over the whole run: its fill would land under the strokes of every box beside it, where a command
  per box interleaves fill and stroke. Such a box keeps its own command.
*/
bool joinsBatch(const QBrush& batchBrush, const QBrush& brush)
{
    if (qcp::fillNeedsRaster(brush) || qcp::fillNeedsRaster(batchBrush))
        return false;
    return brush == batchBrush
        || (brush.style() == Qt::SolidPattern && batchBrush.style() == Qt::SolidPattern);
}

/*!
  The payload of \a batch, mutable.

  The command holds it as const - a recording is read-only once it is made - while the recorder is
  the one writer. It hands out a mutable reference only when it owns the payload alone; a copy of the
  recording that shares it gets a copy of its own first, so a recording already taken never changes
  under the one that keeps appending.
*/
template <class Batch>
qcp::BatchBoxes& editableBoxes(Batch& batch)
{
    if (batch.boxes.use_count() > 1)
        batch.boxes = std::make_shared<qcp::BatchBoxes>(*batch.boxes);
    return const_cast<qcp::BatchBoxes&>(*batch.boxes);
}

//! Appends \a a, \a b and \a brush to \a batch, keeping its fills, its sort flag and its box.
template <class Batch>
void appendBox(Batch& batch, const QPointF& a, const QPointF& b, const QBrush& brush)
{
    qcp::BatchBoxes& boxes = editableBoxes(batch);
    // The batch's own brush needs no entry; the first colour that differs gives every box one.
    if (boxes.fills.empty() && brush.color().rgba() != batch.brush.color().rgba())
        boxes.fills.assign(boxes.aKey.size(), batch.brush.color().rgba());
    if (!boxes.fills.empty())
        boxes.fills.push_back(brush.color().rgba());
    batch.sortedByKey = batch.sortedByKey && (boxes.aKey.empty() || a.x() >= boxes.aKey.back());
    boxes.aKey.push_back(a.x());
    boxes.aValue.push_back(a.y());
    boxes.bKey.push_back(b.x());
    boxes.bValue.push_back(b.y());
    batch.bounds.keyLower = std::min(batch.bounds.keyLower, std::min(a.x(), b.x()));
    batch.bounds.keyUpper = std::max(batch.bounds.keyUpper, std::max(a.x(), b.x()));
    batch.bounds.valueLower = std::min(batch.bounds.valueLower, std::min(a.y(), b.y()));
    batch.bounds.valueUpper = std::max(batch.bounds.valueUpper, std::max(a.y(), b.y()));
}

/*!
  Appends one more box to the \a Batch the previous command holds, or turns the single \a Single it
  holds into one: the second rect of a run is what makes the batch, so a recording of one rect stays
  the command it always was.

  False when the new box cannot join it - another shape, another pen, a brush of another kind - and
  the caller records a single command instead.
*/
template <class Batch, class Single>
bool appendShape(QCPDrawList& list, const QPointF& a, const QPointF& b, const QPen& pen,
                 const QBrush& brush, const Extent& extent)
{
    if (list.commands.empty())
        return false;
    // A batch carries one datum and one part for all its boxes, so a tag change starts a command of
    // its own: without this, a scatter recording its rows would keep only the first row's identity.
    const QCPDrawList::Tag* previousTag = list.tagAt(int(list.commands.size()) - 1);
    const qsizetype previousDataIndex = previousTag ? previousTag->dataIndex : -1;
    const int previousPart = previousTag ? previousTag->part : -1;
    if (previousDataIndex != list.nextDataIndex || previousPart != list.nextPart)
        return false;
    qcp::QCPDrawCommand& previous = list.commands.back();
    if (auto* batch = std::get_if<Batch>(&previous))
    {
        if (!(batch->pen == pen) || !joinsBatch(batch->brush, brush))
            return false;
        appendBox(*batch, a, b, brush);
    }
    else if (const auto* single = std::get_if<Single>(&previous))
    {
        const auto* firstA = std::get_if<QCP::Data>(&single->a);
        const auto* firstB = std::get_if<QCP::Data>(&single->b);
        if (!firstA || !firstB || !(single->pen == pen) || !joinsBatch(single->brush, brush))
            return false;
        Batch batch;
        batch.pen = single->pen;
        batch.brush = single->brush;
        batch.boxes = std::make_shared<qcp::BatchBoxes>();
        batch.bounds
            = QCPDataBox { std::min(firstA->x, firstB->x), std::max(firstA->x, firstB->x),
                           std::min(firstA->y, firstB->y), std::max(firstA->y, firstB->y) };
        appendBox(batch, QPointF(firstA->x, firstA->y), QPointF(firstB->x, firstB->y),
                  single->brush);
        appendBox(batch, a, b, brush);
        // The pen and the brush style did not change, so what the replay asks of the raster cannot
        // either: the count record() took for the single command stays right.
        previous = std::move(batch);
    }
    else
        return false;
    // The box is kept as the recorder appends, so a batch is never re-scanned to answer its range.
    mergeExtent(list.data, extent);
    mergeExtent(list.index, extent);
    return true;
}
} // namespace

namespace
{
//! An axis-ratio position has nowhere to land in an area without an axis rect (a polar disc): the
//! command is dropped, and the misuse is told once rather than once per frame.
void reportRatioWithoutRect()
{
    static const bool once = []
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          "a position measured in axis ratios needs an area that maps them: it is not drawn");
        return true;
    }();
    Q_UNUSED(once);
}

//! A mixed position is a key and a value, one mapped by the frame and one by the ratio: a polar
//! ratio maps the two together (an angle and a radius), so there is no key/value side to split.
void reportMixedOnANonSeparableRatio()
{
    static const bool once = []
    {
        qcp::reportMisuse(Q_FUNC_INFO,
                          "a position mixing plot coordinates and axis ratios needs a separable "
                          "ratio: it is not drawn");
        return true;
    }();
    Q_UNUSED(once);
}
} // namespace

QPointF qcpResolvePosition(const QCPDrawFrame& frame, const QCP::Position& position,
                             bool report)
{
    if (const auto* data = std::get_if<QCP::Data>(&position))
    {
        const QCP::Pixels pixels = frame.transform.map(*data);
        return QPointF(pixels.x, pixels.y);
    }
    if (const auto* absolute = std::get_if<QCP::Pixels>(&position))
        return QPointF(absolute->x, absolute->y);
    if (const auto* viewport = std::get_if<QCP::ViewportRatio>(&position))
    {
        return QPointF(frame.viewport.left() + viewport->x * frame.viewport.width(),
                       frame.viewport.top() + viewport->y * frame.viewport.height());
    }
    if (const auto* ratio = std::get_if<QCP::AxisRatio>(&position))
    {
        if (report && !frame.ratio.mapsSomewhere())
            reportRatioWithoutRect();
        const QCP::Pixels pixels = frame.ratio.map(*ratio);
        return QPointF(pixels.x, pixels.y);
    }
    if (const auto* anchored = std::get_if<QCP::AnchorOffset>(&position))
    {
        const QCPItemAnchor* const anchor = anchored->anchor ? anchored->anchor->get() : nullptr;
        return (anchor ? anchor->pixelPosition() : QPointF())
            + QPointF(anchored->offset.dx, anchored->offset.dy);
    }
    if (const auto* offset = std::get_if<QCP::DataOffset>(&position))
    {
        // The data point maps through the frame like a plain Data, and the offset is added in
        // pixels: a pan moves the point, the offset stays what it was.
        return qcpResolvePosition(frame, offset->at, report)
            + QPointF(offset->offset.dx, offset->offset.dy);
    }
    if (const auto* offset = std::get_if<QCP::RatioOffset>(&position))
    {
        if (report && !frame.ratio.mapsSomewhere())
            reportRatioWithoutRect();
        const QCP::Pixels pixels = frame.ratio.map(offset->at);
        return QPointF(pixels.x + offset->offset.dx, pixels.y + offset->offset.dy);
    }
    // A mixed position is a key and a value, like QCP::Data, one of them a fraction of the axis
    // rect. A vertical key axis runs along screen y, so each number takes the screen axis of its
    // own side.
    const bool keyVertical = frame.transform.keyIsVertical();
    const auto keyAndValue = [keyVertical](QCP::Pixels keySide, QCP::Pixels valueSide)
    { return keyVertical ? QPointF(valueSide.x, keySide.y) : QPointF(keySide.x, valueSide.y); };
    const bool mixedKinds
        = std::get_if<QCP::DataXRatioY>(&position) || std::get_if<QCP::RatioXDataY>(&position);
    const bool polarFrame = frame.transform.kind() == QCPTransform::Kind::Polar;
    if (report && mixedKinds && !frame.ratio.mapsSomewhere())
        reportRatioWithoutRect();
    if (report && mixedKinds && frame.ratio.mapsSomewhere()
        && (!frame.ratio.separable() || polarFrame))
        reportMixedOnANonSeparableRatio();
    if (mixedKinds && (!frame.ratio.separable() || polarFrame))
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        return QPointF(nan, nan); // not drawn
    }
    if (const auto* mixed = std::get_if<QCP::DataXRatioY>(&position))
        return keyAndValue(frame.transform.map(QCP::Data { mixed->x, 0.0 }),
                           frame.ratio.map(QCP::AxisRatio { mixed->y, mixed->y }));
    if (const auto* mixed = std::get_if<QCP::RatioXDataY>(&position))
        return keyAndValue(frame.ratio.map(QCP::AxisRatio { mixed->x, mixed->x }),
                           frame.transform.map(QCP::Data { 0.0, mixed->y }));
    // Every alternative has its branch above. The assert fails the build, not a paint, when a new
    // one is added and not handled here.
    static_assert(std::variant_size_v<QCP::Position> == 9,
                  "a new QCP::Position alternative needs its branch above");
    return QPointF();
}

QCPDrawFrame qcpMakeFrame(const QCPAxis* keyAxis, const QCPAxis* valueAxis,
                          const QCPAxisRect* axisRect, const QRectF& clip)
{
    const QCustomPlot* plot = axisRect ? axisRect->parentPlot().get() : nullptr;
    return QCPDrawFrame { QCPTransform(keyAxis, valueAxis), QCPRatioTransform(axisRect), clip,
                          plot ? QRectF(plot->viewport()) : clip };
}

QCPDrawFrame qcpMakeFittedFrame(const QCPDataBox& box, const QRectF& rect)
{
    return QCPDrawFrame { QCPTransform::fitted(box, rect), QCPRatioTransform::fitted(rect), rect,
                          rect };
}

QCPRange QCPKeyWindow::widened(double pixels) const
{
    const double span = std::abs(scale.toScale(keys.upper) - scale.toScale(keys.lower));
    if (!(span > 0.0) || !(pixelsPerScale > 0.0))
        return keys;
    return scale.widened(keys, pixels / (pixelsPerScale * span));
}

double qcpKeyPixelsPerScaleUnit(const QCPAxis* keyAxis)
{
    if (!keyAxis)
        return 0.0;
    if (keyAxis->scale().isLinear())
        return qcpKeyPixelsPerUnit(keyAxis); // a linear axis' scale unit is its data unit
    const QCPRange range = keyAxis->range();
    const QCPScale& scale = keyAxis->scale();
    // Negative keys of a log axis fall in scale space while they rise: only the size counts.
    const double span = std::abs(scale.toScale(range.upper) - scale.toScale(range.lower));
    if (!(span > 0.0))
        return 0.0;
    return std::abs(keyAxis->coordToPixel(range.upper) - keyAxis->coordToPixel(range.lower)) / span;
}

double qcpKeyPixelsPerUnit(const QCPAxis* keyAxis)
{
    if (!keyAxis)
        return 0.0;
    const QCPRange range = keyAxis->range();
    if (!(range.size() > 0.0))
        return 0.0;
    // A magnitude: a reversed or vertical axis reads the same as a plain horizontal one.
    return std::abs(keyAxis->coordToPixel(range.upper) - keyAxis->coordToPixel(range.lower))
        / range.size();
}

QCPDrawContext::QCPDrawContext(const QCPAxis* keyAxis, const QCPAxis* valueAxis,
                               const QCPArea* area, const QCPTheme* theme, bool exporting,
                               const QRectF& clip, const QCPCoordinateSystem* system,
                               double devicePixelRatio)
        : mKeyAxis(keyAxis)
        , mValueAxis(valueAxis)
        , mSystem(system)
        , mList(std::make_unique<QCPDrawList>())
        , mTransform(system ? system->transform() : QCPTransform(keyAxis, valueAxis))
        , mRatio(area ? area->ratioTransform() : QCPRatioTransform())
        , mClip(clip.isNull()
                    ? (system ? system->clipRect() : (area ? QRectF(area->rect()) : QRectF()))
                    : clip)
        , mTheme(theme)
        , mExporting(exporting)
        , mDevicePixelRatio(devicePixelRatio)
{
    const QCPLayerable* layerable = keyAxis ? static_cast<const QCPLayerable*>(keyAxis)
        : valueAxis ? static_cast<const QCPLayerable*>(valueAxis)
        : area ? static_cast<const QCPLayerable*>(area) : nullptr;
    if (const QCustomPlot* plot = layerable ? layerable->parentPlot().get() : nullptr)
        mViewport = QRectF(plot->viewport());
}

QCPDrawContext::~QCPDrawContext() = default;

double QCPDrawContext::devicePixelRatio() const
{
    mList->viewDependent = true;
    return mDevicePixelRatio;
}

void QCPDrawContext::setDataIndex(qsizetype index)
{
    mList->nextDataIndex = index;
}

void QCPDrawContext::setPart(int part)
{
    mList->nextPart = part;
}

QCPDrawFrame QCPDrawContext::frame() const
{
    return { mTransform, mRatio, mClip, mViewport };
}

void QCPDrawContext::noteTransformDependency() const
{
    mList->transformDependent = true;
}

const QCPTransform& QCPDrawContext::transform() const
{
    // A recorder that reads the transform bakes pixels out of it: the recording is only good while
    // the transform keeps translating (a pan), not across a zoom or a resize.
    mList->transformDependent = true;
    return mTransform;
}

QRectF QCPDrawContext::clip() const
{
    mList->transformDependent = true; // the clip is this frame's: see the doc in the header
    return mClip;
}

const QCPTheme& QCPDrawContext::theme() const
{
    // Theme colours are a view fact: the commands that read them must not be reused across a
    // theme change (the epoch rule picks this flag up).
    mList->viewDependent = true;
    static const QCPTheme fallback;
    return mTheme ? *mTheme : fallback;
}

namespace
{
QCPKeyWindow windowOf(const QCPAxis& axis, double beside)
{
    const QCPScale& scale = axis.scale();
    return { qcp::algo::lineCacheKeyRange(axis.range(), scale, beside), qcpKeyPixelsPerUnit(&axis), scale,
             qcpKeyPixelsPerScaleUnit(&axis) };
}
}

double QCPDrawContext::reach(bool zooms) const
{
    return zooms && mSparesZooms ? qcp::algo::kZoomReach : qcp::algo::kPanReach;
}

QCPKeyWindow QCPDrawContext::keyWindow() const
{
    // A system names the window its frame is drawn for: only it knows what its keys mean. A
    // cartesian frame keeps the axis computation below byte for byte, so its recordings do not move.
    if (mSystem && mSystem->kind() != QCPTransform::Kind::Cartesian)
    {
        const QCPKeyWindow window = mSystem->keyWindow();
        // An empty window is "unbounded", never the range [0, 0]: nothing is recorded for it.
        if (window.keys.size() > 0.0)
            mList->keyWindow = window;
        return window;
    }
    if (!mKeyAxis)
        return { };
    const QCPKeyWindow window = windowOf(*mKeyAxis, keyReach());
    mList->keyWindow = window;
    return window;
}

QCPRange QCPDrawContext::valueWindow() const
{
    if (!mValueAxis || (mSystem && mSystem->kind() != QCPTransform::Kind::Cartesian))
        return { };
    mList->valueWindow = windowOf(*mValueAxis, reach(mValuesZoom));
    return mList->valueWindow->keys;
}

void QCPDrawContext::keepWindows(const QCPKeyWindow& keys, const QCPKeyWindow& values)
{
    mList->keyWindow = keys;
    mList->valueWindow = values;
}

QCPDrawList QCPDrawContext::takeDrawList()
{
    return std::move(*mList);
}

const QCPDrawList& QCPDrawContext::drawList() const
{
    return *mList;
}

void QCPDrawContext::polyline(std::shared_ptr<const std::vector<QPointF>> data, const QPen& pen)
{
    polyline(std::move(data), nullptr, pen);
}

void QCPDrawContext::polyline(std::shared_ptr<const std::vector<QPointF>> data,
                              std::shared_ptr<const std::vector<QRgb>> colours, const QPen& pen)
{
    QCP_CHECK_OR_RETURN(!colours || colours->size() == data->size(),
                        "a polyline needs one colour per point");
    const Extent extent = extentOf(*data);
    record(*mList, qcp::PolylineDataCmd { std::move(data), std::move(colours), pen }, extent);
}

void QCPDrawContext::polyline(std::span<const QCP::Position> points, const QPen& pen)
{
    const Extent extent = extentOf(points);
    record(
        *mList,
        qcp::PolylinePositionsCmd { std::vector<QCP::Position>(points.begin(), points.end()), pen },
        extent);
}

void QCPDrawContext::line(QCP::Position a, QCP::Position b, const QPen& pen)
{
    // Two ends in a fixed command: a lollipop records ten thousand of these a frame, and a vector
    // per call would allocate ten thousand times.
    const QCP::Position ends[] = { a, b };
    record(*mList, qcp::LineCmd { a, b, pen }, extentOf(ends));
}

void QCPDrawContext::polygon(std::span<const QCP::Position> points, const QPen& pen,
                             const QBrush& brush)
{
    const Extent extent = extentOf(points);
    record(*mList,
           qcp::PolygonCmd { std::vector<QCP::Position>(points.begin(), points.end()), pen, brush },
           extent);
}

void QCPDrawContext::polygon(const QPolygonF& dataPoints, const QPen& pen, const QBrush& brush)
{
    // The shape is in data units: a QTransform moves and rotates it before the call, so the replay
    // only ever sees the vertices the caller meant.
    std::vector<QCP::Position> positions;
    positions.reserve(std::size_t(dataPoints.size()));
    for (const QPointF& point : dataPoints)
        positions.push_back(QCP::Data { point.x(), point.y() });
    polygon(std::span<const QCP::Position>(positions), pen, brush);
}

void QCPDrawContext::polygon(std::initializer_list<QCP::Position> points, const QPen& pen,
                             const QBrush& brush)
{
    polygon(std::span<const QCP::Position>(points.begin(), points.size()), pen, brush);
}

void QCPDrawContext::fillBetween(std::shared_ptr<const std::vector<QPointF>> upper,
                                 std::shared_ptr<const std::vector<QPointF>> lower,
                                 const QBrush& brush)
{
    Extent extent = extentOf(*upper);
    extent.merge(extentOf(*lower));
    extent.settle();
    record(*mList, qcp::FillBetweenCmd { std::move(upper), std::move(lower), brush }, extent);
}

void QCPDrawContext::triangles(std::shared_ptr<const std::vector<QPointF>> corners,
                               std::shared_ptr<const std::vector<QRgb>> colours)
{
    QCP_CHECK_OR_RETURN(corners && colours && corners->size() == 3 * colours->size(),
                        "triangles need three corners and one colour each");
    const Extent extent = extentOf(*corners);
    record(*mList, qcp::TrianglesCmd { std::move(corners), std::move(colours) }, extent);
}

void QCPDrawContext::rect(QCP::Position a, QCP::Position b, const QPen& pen, const QBrush& brush)
{
    const QCP::Position corners[] = { a, b };
    const Extent extent = extentOf(corners);
    // A run of data-space rects is one batch: a bar chart records ten thousand a frame, and joining
    // it is a constant-time push. A pixel, ratio or anchored corner has no data box to widen.
    const auto* first = std::get_if<QCP::Data>(&a);
    const auto* second = std::get_if<QCP::Data>(&b);
    if (first && second
        && appendShape<qcp::RectsCmd, qcp::RectCmd>(
            *mList, QPointF(first->x, first->y), QPointF(second->x, second->y), pen, brush, extent))
        return;
    record(*mList, qcp::RectCmd { a, b, pen, brush }, extent);
}

void QCPDrawContext::rect(const QRectF& dataRect, const QPen& pen, const QBrush& brush)
{
    // x is the key and y the value: a bar is a rectangle in data space.
    rect(QCP::Data { dataRect.left(), dataRect.top() },
         QCP::Data { dataRect.right(), dataRect.bottom() }, pen, brush);
}

void QCPDrawContext::ellipse(QCP::Position a, QCP::Position b, const QPen& pen, const QBrush& brush)
{
    const QCP::Position corners[] = { a, b };
    const Extent extent = extentOf(corners);
    const auto* first = std::get_if<QCP::Data>(&a);
    const auto* second = std::get_if<QCP::Data>(&b);
    if (first && second
        && appendShape<qcp::EllipsesCmd, qcp::EllipseCmd>(
            *mList, QPointF(first->x, first->y), QPointF(second->x, second->y), pen, brush, extent))
        return;
    record(*mList, qcp::EllipseCmd { a, b, pen, brush }, extent);
}

void QCPDrawContext::circle(QCP::Position centre, double radius, const QPen& pen,
                            const QBrush& brush)
{
    // A data radius is one radius per axis, so the disc is an ellipse in pixels. The corners carry
    // the centre's pixel offset, so the shape still follows the data on a pan.
    if (const auto* data = std::get_if<QCP::Data>(&centre))
        return ellipse(QCP::Data { data->x - radius, data->y - radius },
                       QCP::Data { data->x + radius, data->y + radius }, pen, brush);
    if (const auto* offset = std::get_if<QCP::DataOffset>(&centre))
        return ellipse(QCP::DataOffset { QCP::Data { offset->at.x - radius, offset->at.y - radius },
                                         offset->offset },
                       QCP::DataOffset { QCP::Data { offset->at.x + radius, offset->at.y + radius },
                                         offset->offset },
                       pen, brush);
    QCP_CHECK_OR_RETURN(false, "a data-radius circle needs a data centre");
}

void QCPDrawContext::circle(QCP::Position centre, QCP::PixelLength radius, const QPen& pen,
                            const QBrush& brush)
{
    record(*mList, qcp::CircleCmd { centre, radius.px, pen, brush }, extentOfPosition(centre));
}

void QCPDrawContext::roundedRect(QCP::Position a, QCP::Position b, QCP::PixelLength radius,
                                 const QPen& pen, const QBrush& brush)
{
    const QCP::Position corners[] = { a, b };
    record(*mList,
           qcp::RoundedRectCmd { a, b,
                                 std::make_shared<const qcp::RoundedRectShape>(
                                     qcp::RoundedRectShape { pen, brush, radius }) },
           extentOf(corners));
}

void QCPDrawContext::markers(std::shared_ptr<const std::vector<QPointF>> data,
                             const QCPScatterStyle& style)
{
    markers(std::move(data), nullptr, style);
}

void QCPDrawContext::markers(std::shared_ptr<const std::vector<QPointF>> data,
                             std::shared_ptr<const std::vector<QRgb>> colours,
                             const QCPScatterStyle& style)
{
    QCP_CHECK_OR_RETURN(!colours || colours->size() == data->size(),
                        "markers need one colour per point");
    const Extent extent = extentOf(*data);
    record(*mList,
           qcp::MarkersCmd { std::move(data), std::move(colours),
                             std::make_shared<const QCPScatterStyle>(style) },
           extent);
}

void QCPDrawContext::errorBars(std::shared_ptr<const std::vector<QPointF>> centres,
                               std::shared_ptr<const std::vector<QPointF>> spans, const QPen& pen)
{
    Extent extent;
    const std::size_t count = std::min(centres->size(), spans->size());
    extent.empty = count == 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const QPointF centre = centres->at(i);
        const QPointF span = spans->at(i);
        extent.key(centre.x() - span.x());
        extent.key(centre.x() + span.x());
        extent.value(centre.y() - span.y());
        extent.value(centre.y() + span.y());
    }
    extent.settle();
    record(*mList,
           qcp::ErrorBarsCmd { std::move(centres), std::move(spans), nullptr, false, 0.0, 0.0,
                               false, pen },
           extent);
}

void QCPDrawContext::errorBars(std::shared_ptr<const std::vector<QPointF>> centres,
                               std::shared_ptr<const std::vector<QPointF>> ends, bool alongKeys,
                               double whiskerWidth, double symbolGap, const QPen& pen,
                               bool inPixels)
{
    Extent extent;
    const std::size_t count = std::min(centres->size(), ends->size() / 2);
    extent.empty = count == 0 || inPixels; // pixels describe no data box
    for (std::size_t i = 0; i < count; ++i)
    {
        const QPointF centre = centres->at(i);
        extent.key(centre.x());
        extent.value(centre.y());
        for (std::size_t side = 0; side < 2; ++side)
        {
            const QPointF end = ends->at(2 * i + side);
            extent.key(end.x());
            extent.value(end.y());
        }
    }
    extent.settle();
    // The whiskers reach across the bar by a pixel width the box cannot know: the index pads the
    // command by half that width (QCPDrawnCore::pixelPad).
    record(*mList,
           qcp::ErrorBarsCmd { std::move(centres), nullptr, std::move(ends), alongKeys,
                               whiskerWidth, symbolGap, inPixels, pen },
           extent);
}

void QCPDrawContext::text(QCP::Position at, const QString& text, const QCPTextStyle& style)
{
    this->text(at, text, style, qcpMeasureText(style, text));
}

void QCPDrawContext::text(QCP::Position at, const QString& text, const QCPTextStyle& style,
                          const QSize& glyphSize)
{
    // The anchor is the only data this command names; its glyphs hang off it by an amount only the
    // painter knows. So it feeds the data box and leaves the index box unbounded, as it always did.
    record(*mList,
           qcp::TextCmd { at, text, std::make_shared<const QCPTextStyle>(style), glyphSize },
           extentOfPosition(at), unboundedExtent());
}

void QCPDrawContext::text(QCP::Position a, QCP::Position b, const QString& text,
                          const QCPTextStyle& style)
{
    // The box is the two corners, so a pan moves it with the data; the wrapping waits for the
    // replay, which is the only place that knows how wide the box is in pixels.
    const QCP::Position corners[] = { a, b };
    record(*mList,
           qcp::BoxedTextCmd { a, b,
                               std::make_shared<const qcp::BoxedText>(
                                   qcp::BoxedText { text, style, {}, {} }) },
           extentOf(corners));
}

void QCPDrawContext::recordEveryFrame()
{
    mList->everyFrame = true;
}

void QCPDrawContext::path(QCP::Position origin, const QPainterPath& path, const QPen& pen,
                          const QBrush& brush)
{
    // The path is pixels from the origin: like text, only the origin can be data.
    record(*mList, qcp::PathCmd { origin, path, pen, brush }, extentOfPosition(origin),
           unboundedExtent());
}

void QCPDrawContext::image(QCP::Position a, QCP::Position b, const QImage& image,
                           const QRectF& source, bool smooth)
{
    const QCP::Position corners[] = { a, b };
    const Extent extent = extentOf(corners);
    const QRectF texels = source.isNull() ? QRectF(QPointF(0, 0), QSizeF(image.size())) : source;
    record(*mList,
           qcp::ImageCmd {
               a, b,
               std::make_shared<qcp::ImagePayload>(qcp::ImagePayload { image, texels, smooth }) },
           extent);
}

void QCPDrawContext::painter(std::function<void(QCPPainter&, const QCPTransform&)> callback)
{
    using Callback = std::function<void(QCPPainter&, const QCPTransform&)>;
    record(*mList, qcp::PainterCmd { std::make_shared<const Callback>(std::move(callback)) },
           neutralExtent(), unboundedExtent());
}
