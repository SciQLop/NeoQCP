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
| 5 | plots (ScatterPixmap) | A title of its own style, the 12 pt bold `QCPTextElement` the classic demo used. | A title style (`QCPTextStyle`) or the title element's handle, and `styleTitle()` leaving a style the caller set alone; today `setTitle(const QString&)` takes text only, the element is private and every layout overwrites its font and colour with the top axis label font ×1.2. | backlog |
