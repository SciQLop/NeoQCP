# Items

An item joins an axis rect or a polar area with `add<QCPItemText>()` on it: its positions use that area's system and it clips to the area.

Items are annotations: text, arrows, shapes, markers, highlighted ranges.
They are not data, so they never appear in the legend and `rescaleAxes()` ignores them.
This page shows each item type, how to position items and tie them together, and the NeoQCP additions: spans, the message overlay, and interactive item creation.

Every item derives from <a href="api/classQCPItem.html">QCPItem</a>.
Create it with `customPlot->add<QCPItemText>()`, or on an axis rect with
`axisRect->add<QCPItemText>()`: the arguments are the item's own, the call places it, clips it to that
area and binds its positions to the area's first bottom and left axes. The plot owns it.
Remove it with `customPlot->removeItem(item)`, or all of them with `clearItems()`.

## Text and arrows

```{literalinclude} snippets/items.cpp
:start-after: // [items_annotations]
:end-before: // [/items_annotations]
:language: cpp
:dedent:
```

![Two peaks, one labelled with a boxed text and a straight arrow, one with a curved arrow](images/items-annotations.png)

<a href="api/classQCPItemText.html">QCPItemText</a> draws a text at its `position`.

- `setPositionAlignment()` says which point of the text sits on the position. The default is the centre.
- `setTextAlignment()` aligns the lines of a multi-line text.
- `setPadding()`, `setPen()` and `setBrush()` draw a box around the text.
- `setRotation()` takes a `QCP::Degrees` (`45_deg`) and turns the text.
- `$...$` spans are typeset as LaTeX, like axis labels.

`axisRect->text(at, text, style)`, `arrow()`, `ellipse()`, `rect()`, `axvline()`, `axhspan()` and the others make an item in one call.
Their options hold a field per setter: `ax->axvspan(2, 4, { .brush = QColor(255, 200, 0, 80) })`. A pen or a brush you leave out stays the item's own.

<a href="api/classQCPItemLine.html">QCPItemLine</a> joins `start` to `end`.
<a href="api/classQCPItemCurve.html">QCPItemCurve</a> does the same with a Bézier curve.
Its `startDir` and `endDir` positions are the control points: the curve leaves `start` towards `startDir` and arrives at `end` from `endDir`.

Both take line endings with `setHead()` and `setTail()`.
A <a href="api/classQCPLineEnding.html">QCPLineEnding</a> is a style plus a size: `esSpikeArrow`, `esFlatArrow`, `esLineArrow`, `esDisc`, `esSquare`, `esDiamond`, `esBar`, `esHalfBar`, `esSkewedBar`.

## Axis tags

An axis tag is an arrow-shaped label that follows one value on an axis, outside the axis rect over
the tick labels:

```{literalinclude} snippets/items.cpp
:start-after: // [items_axis_tag]
:end-before: // [/items_axis_tag]
:language: cpp
:dedent:
```

<a href="api/classQCPItemAxisTag.html">QCPItemAxisTag</a> comes from `axis->addTag(value, text)` on
any `QCPAxis` (a colour scale's axis too; polar axes are not `QCPAxis`).
`setValue()` moves it; `setFormat()` takes a `QCP::NumberFormat` (letter, beautiful powers and
multiplication cross), with the axis' precision. With
no text it shows the value through the axis' ticker, so a date axis shows a date.
It hides while the value is outside the axis range or cannot be placed on a logarithmic axis, and it
goes when its axis is removed.
It is recorded: a pan moves the recording without measuring its label again, and it is measured
again when the extent of the tick labels changes.
Its body starts at the axis line with its arrow head, covers the tick labels, and is at least as
wide as they are across the axis.
It asks for no margin, and it has the same pen, brush, font, colour and selected twins as
`QCPItemText`; without styling its fill takes the axis' base pen colour and its text the theme's
background colour.

## Annotations

```{literalinclude} snippets/items.cpp
:start-after: // [items_annotation]
:end-before: // [/items_annotation]
:language: cpp
:dedent:
```

![A peak labelled by a text whose elbow connector ends in an arrow at the peak](images/items-annotation.png)

<a href="api/classQCPItemAnnotation.html">QCPItemAnnotation</a> is a text and the line from it to a target, as one item:
`position` is the text, `target` is what it points at, and each names its own space, so a label pinned in pixels can point at a point that follows the data.

- The connector starts at the centre of the text box and leaves it where its path crosses the box's edge, so the text never has a line drawn through it. An empty text has no box, and the connector starts at `position`.
- `setConnector()` picks the shape, one call each. Angles are degrees counter-clockwise from +x and
  name lines through the ends, not directions: `curve(90, 0)` passes a vertical line through the text
  and a horizontal one through the target, and the corner where the two cross is what bends it, so
  the curve can leave the text the other way round.

  | Ours | matplotlib | Arguments |
  |---|---|---|
  | `arc()` | `arc3` | the bend, 0 for a straight line, positive and negative bending opposite ways |
  | `curve()` | `angle3` | a line of the first angle through the text, a line of the second through the target |
  | `elbow()` | `angle` | the same two angles, met in a corner rounded by the radius |
  | `arms()` | `arc` | the two angles and the length of each arm, the two arm ends joined by one straight segment |
  | `bracket()` | `bar` | how far sideways the bar is pushed, as a share of the start-end distance (may be negative), and the bar's own direction in degrees |
- `setShrink()` stops the connector that many pixels short of both ends, the text's box and the target; a negative length counts as zero.
- `setHead()` puts a line ending at the target, turned along the path where it arrives. There is no tail.
- `setTextStyle()` takes the same `QCPTextStyle` as `QCPAxisRect::text()`; its padding is inside the box the connector leaves.

`axisRect->annotation(target, at, text, options)` makes one in a call: `QCPAnnotationOptions` has a field per setter.
As in matplotlib, a cut that finds nothing to cut leaves the path whole. A target inside the text box keeps its whole
connector, from the text to the target. Text closer to its target than the shrink keeps a short stub: the connector is
not cut at an end it is already within the shrink of.
An annotation is not clipped to its rect, so a label may hang past the edge; a target given in data
space that falls outside the rect hides the whole annotation, as matplotlib's `annotation_clip` does.

## Tracers and brackets

```{literalinclude} snippets/items.cpp
:start-after: // [items_tracer_bracket]
:end-before: // [/items_tracer_bracket]
:language: cpp
:dedent:
```

![A wave packet with a bracket over it and a circle marker on the curve](images/items-tracer-bracket.png)

<a href="api/classQCPItemTracer.html">QCPItemTracer</a> marks a point.
Give it a target with `follow()` and a key with `setKey()`, and it sits on the target's data at that key. A `QCPGraph`, a `QCPCurve` (its key is `t`) and a `QCPPolarGraph` can be followed; any other plottable is a misuse whose message names the three.
For a graph with several columns, follow one with `follow(graph, component)` and change it later with `setComponent(component)`.
`target()`, `key()` and `component()` read them back.

- With `setInterpolating(true)` it follows the line between data points. Without, it snaps to the nearest point.
- Outside the graph's keys, it stays at the first or last point.
- It updates its position when the plot is drawn. To read `position` right after changing the data, call `updatePosition()` first.
- Styles: `tsNone`, `tsPlus`, `tsCrosshair` (the default, across the whole axis rect), `tsCircle`, `tsSquare`.
- It follows one component of a `QCPGraph`: component 0 unless you say otherwise. Without a target it stays where `position` says, and `setComponent()` does nothing.
- A polar target is placed on the polar area of its axes.
- When the target is deleted, or the target loses the component it followed, the tracer becomes inert: it keeps its last position but records no marker. Taking a target out of the plot clears the tracer's target; a deleted target hides the marker.
- `follow(target, component)` sets the component on the new target; a later `setComponent()` changes it.

```{literalinclude} snippets/items.cpp
:start-after: // [items_tracer_curve]
:end-before: // [/items_tracer_curve]
:language: cpp
:dedent:
```

A tracer with `tsNone` draws nothing, but its position still moves along the graph.
Use it as an invisible anchor for a label that follows the data.

<a href="api/classQCPItemBracket.html">QCPItemBracket</a> embraces the span from `left` to `right`.
When `left` is left of `right`, it opens downwards.
`setLength()` takes a `QCP::PixelLength` and sets how far it reaches out.
Styles: `bsSquare`, `bsRound`, `bsCurly`, `bsCalligraphic` (the default).

## Shapes and lines

```{literalinclude} snippets/items.cpp
:start-after: // [items_shapes]
:end-before: // [/items_shapes]
:language: cpp
:dedent:
```

![Scatter points with a trend line, a circled outlier and a shaded region](images/items-shapes.png)

- <a href="api/classQCPItemStraightLine.html">QCPItemStraightLine</a> is an infinite line through `point1` and `point2`. It crosses the whole axis rect, whatever the range.
- <a href="api/classQCPItemRect.html">QCPItemRect</a> and <a href="api/classQCPItemEllipse.html">QCPItemEllipse</a> fill the box from `topLeft` to `bottomRight` with a pen and a brush.

In plot coordinates, a rect or an ellipse stretches with the axes.
A circle stays a circle only if both axes zoom together.

## Rich text and pixmaps

```{literalinclude} snippets/items.cpp
:start-after: // [items_rich_text_pixmap]
:end-before: // [/items_rich_text_pixmap]
:language: cpp
:dedent:
```

![A fit summary box with formatted text, and a small image in the corner](images/items-rich-text-pixmap.png)

<a href="api/classQCPItemRichText.html">QCPItemRichText</a> is a `QCPItemText` that renders HTML.
It understands the subset of HTML that `QTextDocument` does: bold, colours, sub- and superscripts, tables.
`setCornerRadius()` takes a `QCP::PixelLength` and rounds the box.
`clearHtml()` goes back to plain text.

<a href="api/classQCPItemPixmap.html">QCPItemPixmap</a> draws a `QPixmap`.

- By default it is drawn at its natural size, with its top-left corner on `topLeft`.
- `setScaled(true)` fits it into the box from `topLeft` to `bottomRight`, keeping the aspect ratio by default.
- With scaling on, swapping the corners flips the image.

## Positions

Every item places itself through one or more <a href="api/classQCPItemPosition.html">QCPItemPosition</a> members: `position` for a text, `start` and `end` for a line, `topLeft` and `bottomRight` for a rect.
`set(QCP::Position)` sets a position: `QCP::Data { key, value }`, `QCP::Pixels { x, y }`, `QCP::AxisRatio { x, y }`, their mixed forms, or an anchor plus a pixel offset.
The fluent item setters (`setStart()`, `setPosition()`, ...) take the same `QCP::Position`.
The position type set with `setType()` still names the space the coordinates mean:

| Type | Meaning of the coordinates |
|---|---|
| `ptPlotCoords` (default) | Data coordinates on the position's axes. The item moves with pan and zoom. |
| `ptAxisRectRatio` | Fractions of the position's area: (0, 0) top-left, (1, 1) bottom-right. On a polar area the area's bounding rect. |
| `ptAxisRectAbsolute` | Pixels from the top-left corner of the position's area. Prefer `QCP::AxisRatio { 0, 0 } + QCP::PixelOffset { x, y }` or `ptAxisRectRatio`; `ptAxisRectAbsolute` remains as the old spelling. |
| `ptViewportRatio` | Fractions of the whole widget; `QCP::ViewportRatio { x, y }` sets it. |
| `ptAbsolute` | Pixels from the widget's top-left corner. |

```{literalinclude} snippets/items.cpp
:start-after: // [items_positions]
:end-before: // [/items_positions]
:language: cpp
:dedent:
```

![Text items placed in data, axis rect and widget coordinates](images/items-positions.png)

- `setTypeX()` and `setTypeY()` mix types. The event label above follows the data along x, and stays near the top of the axis rect along y.
- Plot coordinates use the bottom and left axes of the item's rect by default. `setAxes()` picks other axes, for example the rect's `axis(QCPAxis::atRight)`. Both axes must belong to the same axis rect.
- Behind `setAxes()`, a position is bound to a coordinate system: `setSystem(area->system(key, value))` does the same for any area, a polar area included. `system()` returns it.
- The ratio and axis-rect types use the first axis rect by default. `setAxisRect()` picks another; `setArea()` does the same for any area. Binding a system also takes its area.
- A position given one axis only (`setAxes(nullptr, axis)`) keeps that axis and has no system, as in 2.x.
- `QCP::ViewportRatio { x, y }` is a fraction of the whole widget. `QCP::AxisRatio { x, y } + QCP::PixelOffset { dx, dy }` is a corner of the axis rect nudged by pixels, "10 pixels from the top-left corner"; prefer it to `ptAbsolute` for pixel offsets inside the data area, because it follows the area when margins or the widget size change.
- `setCoords(double key, double value)` still writes two numbers in the space `setType()`, `setTypeX/Y()` and `setParentAnchorX/Y()` chose; that is the only place a single `QCP::Position` cannot spell the two slots. Use `set(QCP::Position)` everywhere else.
- `setPixelPosition(QCP::Pixels { x, y })` moves the position to a pixel while keeping its space and its type.

## Anchors

A position can hang on an anchor of another item.
`setParentAnchor(anchor)` does it.
The position's coordinates then become a pixel offset from the anchor, and the item follows the anchor wherever it goes.

The annotation example above uses this twice:

- The arrow starts at `label->left`, so it stays attached to the box.
- The curve's `startDir` hangs on `note->bottom` with an offset of (0, 50): 50 pixels below the text.

What you can hang on:

- Every position is also an anchor.
- Items have named anchors besides their positions. A text has `topLeft`, `top`, `topRight`, `right`, `bottomRight`, `bottom`, `bottomLeft` and `left`. A rect has its corners and side centres. An ellipse and a bracket have a `center`.
- `setParentAnchorX()` and `setParentAnchorY()` hang each coordinate on a different anchor.
- `setParentAnchor(QCPItemAnchorOps())`, an empty anchor handle, detaches the position.

When you hang a position that uses `ptPlotCoords`, its type becomes `ptAbsolute`, because plot coordinates make no sense relative to an anchor.
Pass `true` as the second argument to keep the position where it is on screen instead of moving it onto the anchor.

## Clipping

By default, an item is clipped to the first axis rect.
Anything outside the data area is cut off.

- `setClipToAxisRect(false)` lets the item draw anywhere in the widget. The "viewport ratio" text above needs it, since it sits in the margin.
- `setClipAxisRect(rect)` clips to another axis rect. Do this, along with `setAxes()` and `setAxisRect()` on the positions, for items in a second axis rect.
- `setClipArea(area)` is the same for any area. On a polar area a clipped item is cut by the disc, and a click outside the disc misses it.
- Binding a position to another system moves the clip area along when it was that position's area.

## Spans

Spans highlight a range of the data.
They are drawn on the GPU, and the user can drag and resize them with the mouse.

```{literalinclude} snippets/items.cpp
:start-after: // [items_spans]
:end-before: // [/items_spans]
:language: cpp
:dedent:
```

![A vertical span, a horizontal band and a rectangular box over a signal](images/items-spans.png)

- <a href="api/classQCPItemSpan.html">QCPItemSpan</a> covers a range on one axis, across the whole axis rect. `add<QCPItemSpan>(Qt::Vertical)` makes a key range over the full height, `add<QCPItemSpan>(Qt::Horizontal)` a value range over the full width. The orientation is fixed when it is made. Set the range with `setRange()`.
- <a href="api/classQCPItemRSpan.html">QCPItemRSpan</a> covers a key range and a value range. Set them with `setKeyRange()` and `setValueRange()`.

Their style has three parts:

- `setBrush()` fills the span.
- `setBorderPen()` draws the edges the user can grab.
- The border pen may be dashed or dotted, on screen as in exports.

Each has a selected variant: `setSelectedBrush()` and `setSelectedBorderPen()`.
A span has no outline: `setPen()` is kept for compatibility and draws nothing.

The mouse:

- Dragging the fill moves the whole span.
- Dragging an edge moves only that edge.
- An edge moves by as many pixels as the mouse, whatever the type of its position. If the axis moves during the drag, the edge stays under the pointer.
- `setMovable(false)` turns both off.
- A drag only starts within the selection tolerance of an edge, or on a visible fill.

`QCPItemSpan` emits `rangeChanged()` while it moves.
`QCPItemRSpan` emits `keyRangeChanged()` and `valueRangeChanged()`.
Connect to them to react to the user.

Span edges are converted to pixels in double precision on the CPU.
Spans stay exact on axes with large values, such as time in seconds since 1970.

A span is drawn on its layer, after that layer's plottables. Items default to the `"annotations"` layer, above the data; put a span on `"background"` to shade behind the data.

## Create items with the mouse

The plot can let the user draw new items.
You provide two functions:

- An **item creator** builds the item when the user starts.
- An **item positioner** updates its geometry as the mouse moves.

```{literalinclude} snippets/items.cpp
:start-after: // [items_creation]
:end-before: // [/items_creation]
:language: cpp
:dedent:
```

![An empty plot in creation mode, with the Create badge in the corner](images/items-creation.png)

The user then works in three steps:

1. A first click inside the data area calls the creator and starts the item.
2. Moving the mouse calls the positioner with the first point and the current point, in data coordinates of the axis rect's bottom and left axes.
3. A second click finishes the item and emits `itemCreated()`.

Escape or a right click cancels: the item is removed and `itemCanceled()` is emitted.

When does a click start creation?

- With `setCreationModeEnabled(true)`, every left click in a data area does. The cursor becomes a cross and each axis rect shows a small *Create* badge.
- Without it, a click while holding the creation modifier does. The modifier is Shift by default; change it with `setCreationModifier()`.

The creator receives the plot and the axes under the click.
The positions of the new item are bound to those axes and that axis rect before the positioner runs.
If you set no positioner, an item with exactly two positions, such as a `QCPItemLine`, gets them set to the first and current points.

The positioner's first parameter names the item type: a handle to it, by value or by `const&`, or a pointer to it. A lambda or a free function both work. An item of another type is not passed on: the positioner is skipped, with one misuse report.

## Show a message over the plot

<a href="api/classQCPOverlay.html">QCPOverlay</a> shows a status message on top of the whole plot: loading, no data, an error.
Ask the plot for it with `overlay()`. It is created on first use.

```{literalinclude} snippets/items.cpp
:start-after: // [items_overlay]
:end-before: // [/items_overlay]
:language: cpp
:dedent:
```

- `showMessage(text, level, sizeMode, position)` shows a message. `clearMessage()` hides it.
- The level sets the colour: `Level::Info` (green), `Level::Warning` (amber), `Level::Error` (red).
- The size mode: `SizeMode::Compact` (one line), `SizeMode::FitContent` (as tall as the wrapped text), `SizeMode::FullWidget` (covers the plot).
- The position: `Position::Top`, `Position::Bottom`, `Position::Left` or `Position::Right`.
- `setCollapsible(true)` adds a handle that folds the message to its first line.
- `setOpacity()` sets the background opacity.

The overlay is not an item: it is a layerable on its own `notification` layer, kept above all others.
A `FullWidget` message catches mouse clicks, so the plot cannot be dragged while it shows.
Exports leave the overlay out.

## Drag an item from the mouse

An item that draws its own parts can move itself.
Override the mouse handlers and they arrive as <a href="api/classQCPMouseEvent.html">QCPMouseEvent</a>s:

```{literalinclude} snippets/items.cpp
:start-after: // [items_mouse]
:end-before: // [/items_mouse]
:language: cpp
:dedent:
```

- `mousePressEvent`, `mouseMoveEvent`, `mouseReleaseEvent` and `mouseDoubleClickEvent` are protected virtuals of `QCPItem`. All four ignore by default.
- `QCPMouseEvent` arrives accepted; the item's verdict on it is the acceptance of the Qt event the plot sees.
  An item that accepts the press grabs the drag: it gets the moves and the release, and the plot does not pan.
  An item that ignores it leaves the plot to pan, as a press outside the item does.
  All four handlers ignore by default, so an item that overrides none changes nothing.
- The event gives `pixels()` and `lastPixels()` in widget pixels, `data()` and `lastData()` in the item's own axes, `moved()` for a drag that is not the press, `part()` for the part the press hit, held for the whole drag, `button()`, `buttons()` and `modifiers()`.
- `createAnchor(name, function)` makes an anchor that sits wherever the function says, in any space.
  A position can hang from it with `setParentAnchor()`, so a line follows the point an item computes.
- `changed()` is emitted once per `update()`.
  `dataRect()` gives the box the item covers in data coordinates.

A recorded command can name what it draws.
`context.setDataIndex(row)` makes a click on that command select that datum.
`context.setPart(number)` makes a hit report the part, which a slot reads with `qcpHitPart(details)`, and which `QCPMouseEvent::part()` delivers during a drag.

## Selection and layers

Items are selectable by default.
Turn on `QCP::iSelectItems` with `setInteraction(QCP::iSelectItems)` to let the user click them; the call adds the flag to the defaults, so the plot still pans and zooms.
The plot then emits `itemClick()` and `itemDoubleClick()`.
{doc}`interactions` has the details.

Items are created on the `annotations` layer, above the data, whatever the current layer is.
`setLayer()` moves one anywhere else.
{doc}`concepts` explains layers.

An item with no colour of its own draws in the foreground of the plot's {doc}`theme <styling>`, and in its selection colour while selected.
A pen or a colour you set is kept, whatever the theme.
The fills stay as they are: a span is a translucent blue on every theme.
