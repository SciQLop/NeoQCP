# Examples findings

Collected while migrating the programs under `examples/` to the 3.0 API. Each row is something an example
needed and the library did not offer: **Needed** says what the example wanted to do, **API should offer** says
what the library ought to give it. **Status** is the commit that closed the gap, or `backlog`.

| # | Example | Needed | API should offer | Status |
|---|---|---|---|---|
| 1 | any | An HTML `QCPItemRichText` that follows the text colour and the theme. | The HTML path draws with the item's resolved colour; today `mDoc.drawContents` uses the document default, black on a dark theme. | backlog |
| 2 | plots | A replot of a plot that has not been laid out yet must not abort. | An item measured in an area of no size draws nothing and reports nothing; a ratio still maps a rect of no size, degenerately, so only a ratio whose area is gone is reported. | 6d27e808 |
| 3 | plots | Discs drawn before a plot is laid out must not be built from NaN pixels. | A plottable scatter on an axis rect of no size is skipped or mapped degenerately; today `painter.drawEllipse` is given NaN and Qt warns `QPainterPath::arcTo: Adding arc where a parameter is NaN, results are undefined` for the disc scatter of `QCPGraph` (demos 2, 3, 4, 5) and one item (demo 14). | backlog |
