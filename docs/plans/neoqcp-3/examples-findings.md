# Examples findings

Collected while migrating the programs under `examples/` to the 3.0 API. Each row is something an example
needed and the library did not offer: **Needed** says what the example wanted to do, **API should offer** says
what the library ought to give it. **Status** is the commit that closed the gap, or `backlog`.

| # | Example | Needed | API should offer | Status |
|---|---|---|---|---|
| 1 | any | An HTML `QCPItemRichText` that follows the text colour and the theme. | The HTML path draws with the item's resolved colour; today `mDoc.drawContents` uses the document default, black on a dark theme. | backlog |
| 2 | plots | A replot of a plot that has not been laid out yet must not abort. | An item measured in an area of no size draws nothing and reports nothing; a ratio still maps a rect of no size, degenerately, so only a ratio whose area is gone is reported. | 6d27e808 |
| 3 | plots | Discs drawn before a plot is laid out must not be built from NaN pixels. | A scatter shape at a position the transform could not place is not drawn, so no NaN reaches Qt's arc code: the 282 `QPainterPath::arcTo: Adding arc where a parameter is NaN, results are undefined` warnings the demos printed (disc scatter of `QCPGraph` in demos 2, 3, 4, 5 and one item in demo 14) are gone. | f2acd36e |
| 4 | plots | `ax->line(x, y)` to draw the colour a new graph takes, as `add<QCPGraph>()` plus `setData` does. | An option left at its default leaves the graph's own: no pen keeps the plottable colour, no name an unnamed graph, no scatter style a plain line. | 75dfdd53 |
| 5 | plots (ScatterPixmap) | A title of its own style, the 12 pt bold `QCPTextElement` the classic demo used. | `setTitle(text, QCPTextStyle)`, with `styleTitle()` leaving what the caller set alone instead of overwriting the font and colour with the top axis label font ×1.2 on every layout. | f118792d |
| 6 | plots | Axis setters in a chain, `ax->xAxis().setLabel("x").setRange(-1, 1)`, and a frame axis in one line (`setTicks(false).setTickLabels(false)`). | `QCPAxisOps` with `setTicks`/`setSubTicks`/`setTickLabels`, and the rect's `axis()`/`xAxis()`/`yAxis()` handing out the fluent handle rather than the plain one. | 5ef32c86 |
| 7 | plots | `ax->line(x, y, options).setBrush(...)`: the brush is not one of the line options, so a filled graph cannot be written in one chain. | The rect's plottable shortcuts (`line()`, `fillBetween()`, `colorMap()`) hand out the fluent handle like `add<T>` does, even though their header only forward-declares those types. | d81e2ea6 |
| 8 | plots | The axes of a rect in one chain, as `ax->xAxis()` already allows. | `axes()` could return fluent handles in about two lines per overload, at the cost of callers that store the plain `QList<QCPHandle<QCPAxis>>` type; `allAxes()` cannot without changing the virtual it overrides, which hands out `QCPAxisBase` handles. | backlog |
| 9 | plots (Bar chart, Statistical) | The country labels rotated inside the axis chain, `xAxis.setRange(...).setTickLabelRotation(60)`. | `QCPAxisOps::setTickLabelRotation`, which was the one tick-label setter missing from the chain. | ecab033d |
| 10 | plots (Bar chart) | A stacked bar chart written in chains: antialiasing off, gap set, and the stack raised above another bar. | `setAntialiased` in the layerable chain ops, and `moveAbove`/`moveBelow` taking the handle the rect shortcut returned instead of a raw `QCPBars*`. | 8c38cca7 |
| 11 | plots | Bar stacking written as one chain: `bars2.moveAbove(bars1)`. | A chain op for `QCPBars::moveAbove`/`moveBelow` on `QCPBarsOps`, like the other bar setters; today the demos write `bars2->moveAbove(bars1)` through the handle. | backlog |
