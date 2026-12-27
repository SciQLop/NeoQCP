# Styling

Everything you see is drawn with a Qt pen, brush or font that you can replace.
The quickest way to restyle a whole plot is a theme: one object with a handful of colours, applied to axes, grids, legends, texts and items at once.
This page starts with themes, then goes through pens and brushes, scatter symbols, line endings, the legend, backgrounds, and the axes and grid.

## Apply a theme

`QCPTheme` holds named colours. NeoQCP ships two:

- `QCPTheme::light(owner)`: black on white, the classic QCustomPlot look.
- `QCPTheme::dark(owner)`: light grey on `#1e1e1e`.

Both hand out a handle, and the object named as the owner keeps the theme: `QCPTheme::dark(customPlot)` is a theme the plot deletes with itself.
There is no ownerless theme: `QCPTheme::light(nullptr)` is one misuse report and no theme at all.

`setTheme()` applies one:

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_dark_theme]
:end-before: // [/styling_dark_theme]
:language: cpp
:dedent:
```

![Two graphs on the dark theme](images/styling-dark-theme.png)

`setTheme()` does not take ownership: the owner you passed to the factory keeps the theme, as above.
`setTheme(nullptr)` goes back to the plot's own default theme.

A colour nobody set follows the theme, at any time and in any order of calls. A colour you set stays.

So it does not matter whether you call `setTheme()` first or last, or whether an axis, a legend or an item joins the plot before or after it.
A pen or a brush you set is yours with its colour, even if you only meant its width.
Naming the colour a part already has keeps that colour too.

These colours follow the theme:

- the plot background, and the background of an inset;
- every axis, cartesian or polar, of a rect, an inset or a colour scale: line, ticks, sub-ticks, tick labels and label, plus their selected versions;
- the grids, sub-grids and zero lines;
- every legend: background, border and text, plus their selected versions;
- text elements and titles;
- the items drawn in one colour: lines and arrows, curves, ellipses, rectangles, brackets, tracers, annotations, zoom indicators and texts, and the border of spans, plus their selected pens;
- error bars, statistical boxes and one-coloured candles;
- the pen of the selection rectangle, which stays grey in the light theme;
- the colour of every other plottable that was given none: it comes from the theme's [colour cycle](#the-colour-cycle).

These keep their own look, whatever the theme: the brushes of items, the translucent blue of a span included, selection decorators, the outliers of a statistical box and the up and down colours of candles.
Pen widths and dash styles stay as they were. Only the colours change.

A part taken out of a plot and put into another one takes the other theme, and keeps the colours you set.
There is no call that gives a colour you set back to the theme.

A plot starts with its own default theme, with the light colours: the classic QCustomPlot look.

### Share a theme and change it live

One theme can serve many plots: pass the same handle to each `setTheme()`.
Name as the owner the plot that uses the theme, though.
A theme owned by plot A and applied to plot B dies with A: B keeps the colours it last applied, its `theme()` handle reads as gone, and nothing crashes.
Changing a colour on the theme emits `QCPTheme::changed`. Every plot using it re-applies it on the next turn of the event loop, so several changes cost a single update.

## Make your own theme

Create a `QCPTheme` and set the colours you want. Unset ones keep the light values.

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_custom_theme]
:end-before: // [/styling_custom_theme]
:language: cpp
:dedent:
```

![A plot in warm, solarized-like colours](images/styling-custom-theme.png)

The colour roles:

- `background`: the plot background.
- `foreground`: axes, tick labels, labels and text.
- `grid` and `subGrid`: grid lines. The zero line uses `grid`.
- `selection`: everything selected, and the selection rectangle.
- `legendBackground` and `legendBorder`.
- `tooltipBackground`, `tooltipBorder`, `tooltipText`, `tooltipCornerRadius` and `crosshairColor`: NeoQCP draws no tooltips or crosshairs itself. These roles let an application that does follow the theme.
- `busyIndicatorSymbol`, `busyFadeAlpha`, `busyShowDelay` and `busyHideDelay`: the {doc}`busy indicator <interactions>`.

## Theme from a Qt stylesheet

The plot exposes seven theme colours as Qt properties: `themeBackground`, `themeForeground`, `themeGrid`, `themeSubGrid`, `themeSelection`, `themeLegendBackground` and `themeLegendBorder`.
A stylesheet can set them, so plots follow your application's style sheet with no C++ theme code:

```css
QCustomPlot {
    qproperty-themeBackground:       #1e1e1e;
    qproperty-themeForeground:       #d4d4d4;
    qproperty-themeGrid:             #3c3c3c;
    qproperty-themeSubGrid:          #2a2a2a;
    qproperty-themeSelection:        #264f78;
    qproperty-themeLegendBackground: #252526;
    qproperty-themeLegendBorder:     #3c3c3c;
}

QCustomPlot#lightPlot {
    qproperty-themeBackground:       #ffffff;
    qproperty-themeForeground:       #1e1e1e;
}
```

These properties write into the plot's own theme.
On a plot that shows a theme shared with other plots, the first write copies the shared theme's
values into the plot's own theme, makes the plot use it, and then sets the colour. The shared theme
and the other plots that use it do not change.
The tooltip, crosshair and busy values have no stylesheet property. Set them in C++.

## The colour cycle

A plottable that draws a plain colour takes it from the theme's cycle, in the order it joins an
axis rect: the first draws in the first colour, the next in the second, and a graph with several
value columns takes one colour per column. The default cycle is matplotlib's tab10, the ten colours
a graph column already used, so the first line of a fresh plot is still blue.

The plottables that take a colour are the ones that draw one: graphs (and polar graphs), scatter
plots, curves, bars, fills between lines, and histograms, one colour per column. The ones whose
colour is their own take none, and leave the cycle where they found it: colour maps, 2D histograms,
intervals, waterfalls, financial charts, statistical boxes and error bars.

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_color_cycle]
:end-before: // [/styling_color_cycle]
:language: cpp
:dedent:
```

- `setColorCycle()` replaces the colours, on the theme: every plot that shares the theme follows.
- An explicit pen or brush wins, whatever the cycle holds, and so does an explicit component colour.
  Naming a colour the plottable already shows claims it too, so `line->setPen(line->pen())` stops
  following the cycle.
- A theme change recolours the plottables that take their colour from the cycle, and leaves the others
  alone. `cycleIndex()` says which colour a plottable takes; removing a plottable leaves the others on
  theirs.
- The colour is copied when the plottable joins the rect, and again at every theme change, so a
  plottable added before a theme change follows it.

## Pens and brushes

Plottables and items take a `QPen` for lines and a `QBrush` for fills, like any Qt drawing.
A graph with a brush is filled down to the zero line. `axisRect()->fillBetween(first, second, { .brush = ... })` fills between two graphs instead:

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_pens_brushes]
:end-before: // [/styling_pens_brushes]
:language: cpp
:dedent:
```

![A line inside a shaded band, with a dashed threshold](images/styling-pens-brushes.png)

- `Qt::NoPen` hides a line but keeps its fill.
- Semi-transparent colours (alpha below 255) let the grid and other graphs show through.
- A pen width of 0 is a cosmetic pen: always one device pixel wide, even when an export is scaled up. A new graph uses it: column *i* takes the colour *i* places after the graph's own in the cycle.

On screen, `QCPGraph` and `QCPCurve` draw solid lines and fills on the GPU.
Dashed and dotted lines are drawn with QPainter instead, so they work, but cost more on large data.
The same goes for fills: a plain colour, with alpha if you want, is filled on the GPU. Gradient and pattern brushes are painted with QPainter.

## Scatter symbols

`QCPScatterStyle` describes the symbol drawn at each data point.
Give it a shape, and optionally a size, a pen colour, a fill or a full pen and brush:

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_scatter_gallery]
:end-before: // [/styling_scatter_gallery]
:language: cpp
:dedent:
```

![Every built-in scatter shape](images/styling-scatter-gallery.png)

- The size is a `QCP::PixelLength` (`5_px`). `ssDot` is always a single pixel and ignores it.
- `ssDisc` is filled with the pen colour. The other closed shapes use the brush.
- `ssPixmap` draws your own `QPixmap`, centred on each point. Pass the pixmap to the constructor.
- `ssCustom` draws your own `QPainterPath`, scaled by the size. Pass the path, pen, brush and size to the constructor.
- A graph without lines is `setLineStyle(QCPGraph::lsNone)`.

{doc}`graphs` covers scatter skipping and the GPU scatters of `QCPGraph`.

## Line endings

`QCPLineEnding` is the decoration at the end of a line: arrows, discs, bars.
It is used by `QCPItemLine` and `QCPItemCurve` (`setHead()`, `setTail()`), and by axes (`setLowerEnding()`, `setUpperEnding()`).

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_line_endings]
:end-before: // [/styling_line_endings]
:language: cpp
:dedent:
```

![Every built-in line ending](images/styling-line-endings.png)

The constructor takes the style, a width and a length, both in pixels.
Discs, squares, diamonds and bars only use the width.
`setInverted(true)` flips the ending, for example to point an arrow back along the line.
An `EndingStyle` converts to a `QCPLineEnding` on its own, so `axis->setUpperEnding(QCPLineEnding::esSpikeArrow)` works.

## Style the legend

The legend is a layout element inside the axis rect, in the top right corner by default.

Every plottable a plot takes in joins its default legend, while `autoAddPlottableToLegend()` stays true.
A helper plottable that must stay out of the legend keeps its row out with `setWantsLegend(false)`.

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_legend]
:end-before: // [/styling_legend]
:language: cpp
:dedent:
```

![A one-row legend at the bottom of the plot](images/styling-legend.png)

- `setFont()` and `setTextColor()` apply to the legend and all its entries.
- `setBrush()` and `setBorderPen()` style the box. `Qt::NoPen` removes the border.
- `setIconSize(QSize)` sets the size of the little line sample next to each name; `setIconTextPadding()` takes a `QCP::PixelLength`.
- `setFillOrder(QCPLayoutGrid::foColumnsFirst)` lays the entries out in a row. `setWrap(n)` starts a new row after `n` entries.
- `insetLayout()->setInsetAlignment()` moves the legend inside the axis rect. Index 0 is the legend in a fresh plot.

To put the legend outside the axis rect, move it to another cell of the plot layout. See {doc}`layout`.

## Group entries

A `QCPPlottableGroup` shows several plottables as one legend row: a model drawn as a median and two dashed bounds, say.

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_legend_group]
:end-before: // [/styling_legend_group]
:language: cpp
:dedent:
```

![One legend row for a median and its two bounds](images/styling-legend-group.png)

- Members lose their own row while grouped, and get it back when they leave.
- The row shows the first visible member's icon, and dims when no member is visible.
- The group holds its members, it doesn't own them. `removePlottable()` takes a plottable out of its group, and `removePlottableGroup()` deletes the group but keeps its members.
- A double-click on the row emits `doubleClicked()`. The group doesn't toggle anything by itself.
- `setWantsLegend(false)` keeps a plottable out of the legend altogether, also after it leaves a group.

## Backgrounds

There are two backgrounds:

- `customPlot->setBackground()`: the whole widget, behind the axes and labels.
- `axisRect()->setBackground()`: only the data area of one axis rect.

Both take a `QBrush`, or a `QPixmap` with a scaling mode.

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_background]
:end-before: // [/styling_background]
:language: cpp
:dedent:
```

![A gradient behind the data area](images/styling-background.png)

The plot background follows the theme until you set one, and the brush you set stays.
`setBackground(Qt::NoBrush)` makes the plot background transparent, which is useful for PNG {doc}`exports <export>`.

## Axes, grid and fonts

Each axis has its own pens, colours and fonts. Each axis also owns a grid, reached with `axis->grid()`.

```{literalinclude} snippets/styling.cpp
:start-after: // [styling_axes_grid]
:end-before: // [/styling_axes_grid]
:language: cpp
:dedent:
```

![Dark axes with arrows, a dashed grid and a dotted sub-grid](images/styling-axes-grid.png)

- `setBasePen()`, `setTickPen()` and `setSubTickPen()`: the axis line and its ticks.
- `setLabelFont()`, `setLabelColor()`, `setTickLabelFont()` and `setTickLabelColor()`: the label and the numbers.
- `setSelectedBasePen()`, `setSelectedLabelFont()` and the other `setSelected...()` setters: the look once {doc}`selected <interactions>`.
- `grid()->setPen()`: the grid lines at major ticks.
- `grid()->setSubGridVisible(true)` and `setSubGridPen()`: lines at the sub-ticks too. They are hidden by default.
- `grid()->setZeroLinePen()`: a separate pen for the line at 0. `Qt::NoPen` draws it like any grid line.

On screen, NeoQCP draws the grid on the GPU. Dashed and dotted grid pens keep their pattern, as in {doc}`exports <export>`.

Tick placement, tick label formats and log axes are on the {doc}`axes` page.

The API reference has the details: <a href="api/classQCPTheme.html">QCPTheme</a>, <a href="api/classQCPScatterStyle.html">QCPScatterStyle</a>, <a href="api/classQCPLineEnding.html">QCPLineEnding</a>, <a href="api/classQCPLegend.html">QCPLegend</a>, <a href="api/classQCPAxis.html">QCPAxis</a>, <a href="api/classQCPGrid.html">QCPGrid</a>.
