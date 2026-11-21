# Examples findings

Collected while migrating the programs under `examples/` to the 3.0 API. Each row is something an example
needed and the library did not offer: **Needed** says what the example wanted to do, **API should offer** says
what the library ought to give it. **Status** is the commit that closed the gap, or `backlog`.

| # | Example | Needed | API should offer | Status |
|---|---|---|---|---|
| 1 | any | An HTML `QCPItemRichText` that follows the text colour and the theme. | The HTML path draws with the item's resolved colour; today `mDoc.drawContents` uses the document default, black on a dark theme. | backlog |
| 2 | plots | A replot of a plot that has not been laid out yet must not abort. | A ratio-positioned item whose area has no frame draws nothing and reports the misuse once; today the drawn frame is dropped and the ratio resolver qFatals in a debug build. | backlog |
