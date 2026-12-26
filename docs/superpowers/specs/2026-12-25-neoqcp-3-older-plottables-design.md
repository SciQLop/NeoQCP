# NeoQCP 3.0, project 3 step 4: the older plottables on data sources

Date 2026-12-25. Maintainer's order: "don't stop working on 3.0 at least until you have done the whole backlog".
The direction was set in `2026-12-20-neoqcp-3-project-3-data-threading-design.md` ("Older plottables: inventory
first, then its own design"). Written by the builder; the choices are open to change until the push.

## Inventory

| Plottable | A row today | Holder | Missing against `QCPGraph` |
|---|---|---|---|
| `QCPCurve` | t, key, value | `QCPDataContainer` | views, feed, removal, source |
| `QCPBars` | key, value | `QCPDataContainer` | same |
| `QCPFinancial` | key, open, high, low, close | `QCPDataContainer` | same |
| `QCPStatisticalBox` | key, 5 statistics, a list of outliers | `QCPDataContainer` | same |
| `QCPPolarGraph` | key, value | `QCPDataContainer` | same |
| `QCPPlottable1D<D>` of a user | D | `QCPDataContainer<D>` | same |
| `QCPErrorBars` | minus, plus; row i belongs to row i of another plottable | `QVector` | same |
| `QCPHistogram` | n columns | `QCPMultiDataSource` | `setData()`, `addData()`, views, feed |
| `QCPIntervals` | columns of its own struct (text, ids) | that struct | feed |

What the container costs a user:

1. `data()` gives a shared, mutable container. An edit through it reaches the plot behind every setter: no signal, no
   repaint, no check. Removing rows is only possible that way.
2. A worker thread cannot send data (only `QCPGraph`, `QCPHistogram2D` and `QCPColorMap` have a feed).
3. Big arrays are copied, whatever their type.
4. Two ways to hold rows means two sets of names, limits and docs.

Sizes: about 300 uses in `src/`, 250 `data()->` reads in tests, 10 in examples and docs.

## Goal

One way to hold and send rows, for every plottable: the one `QCPGraph` has. `QCPDataContainer` goes, no forwarder.

```cpp
auto bars = rect->add<QCPBars>(keys, heights);
bars->addData(12, 3.4);
bars->removeDataBefore(2);                       // 2.x: bars->data()->removeBefore(2)
double h = bars->at(0).value;                    // 2.x: bars->data()->at(0)->value

QCPBarsFeed feed = bars->feed();                 // any thread may use it
std::jthread worker([feed] { feed.addData(13, 2.1); });

candles->setData(QCPFinancial::timeSeriesToOhlc(time, price, day)); // rows, as they come
curve->viewData(t, x, y, keeper);                // no copy, float or double
```

Non-goals: thinning big curves or bars on worker threads (speed work); a source for the text columns of intervals.

## Approaches

- **A. Keep the container, add feeds and removal.** Small. Leaves two data models and the mutable `data()`. Refused: the
  rule is no interim designs.
- **B. Every plottable reads columns by index from `QCPMultiDataSource`.** One model, but a user's plot type loses its row
  type and writes `source->valueAt(2, i)`.
- **C. (picked) Columns inside, rows outside.** `QCPPlottable1D<D>` holds a `QCPMultiDataSource` and hands out rows of
  type `D`. A user type keeps its `D`, and gains `setData`, `addData`, removal, views and a feed for free.

## Design

### Rows

`D` stays the row type (`QCPBarsData`, `QCPFinancialData`, a user's own). Its rule: a trivially copyable struct whose
members are doubles, the sort key first. Its other functions stay (`sortKey`, `mainKey`, `mainValue`, `valueRange`,
`fromSortKey`, `sortKeyIsMainKey`). The number of columns is `sizeof(D) / sizeof(double) - 1`: nothing to declare. The
concept `qcp::RowOfNumbers` names the rule. `D{...}` must take one double per member: braces refuse a narrowing, so a
float or an int among the members does not compile. That the sort key is first is checked once per type, with
`fromSortKey()`.

`qcp::Rows<D>` reads rows from a source: `size()`, `operator[](i)` gives a `D` by value, `findBegin`, `findEnd`, and random
access iterators. It takes the raw columns once, so a loop does not pay a virtual call per number.

### QCPPlottable1D<D>

```cpp
void setData(const QVector<D>& rows, bool alreadySorted = false);   // any range of D
void addData(const D& row);
void removeDataBefore(double sortKey);
void removeDataAfter(double sortKey);
void removeData(double from, double to);
void viewData(std::span<const K> keys, std::span<const V>... columns, qcp::Keeper keeper);
void setDataSource(std::shared_ptr<QCPMultiDataSource> source);      // one column per member after the first
D at(qsizetype index) const;                                         // by value
qcp::Rows<D> rows() const;
```

- The named forms (`setData(keys, open, high, low, close)`) stay on the built-in types and call one protected
  `setColumns()`. The `(keys, values)` constructor stays.
- `addData()` and the removals edit a `QCPGrowableMultiDataSource`. On a view or a source from outside they are a misuse
  and change nothing, as on a graph.
- A key that is not finite is refused with one misuse report, as on a graph. (The container took it, and lost rows
  later.) Removing at NaN is reported too: that limit goes.
- There is no `dataSource()` getter: `rows()` reads the rows, and a caller who shares a source already holds it.
- A subclass that keeps something beside the rows is told by two virtual calls: `rowsChanged()` (a curve drops colours of
  another size, bars tell their group) and `rowsRemoved(from, to)` (a box drops outliers).
- Every data call emits `dataCommitted()` (a histogram once its bars are there, so calls in quick succession share one), marks the layer and bumps the revision the recording is keyed on.
- Equal keys keep the order they came in. A single row used to go before its equals, on a graph too: a stream with
  repeated timestamps came out reversed, and each such row moved others. It goes behind them now.

### Boxes and outliers

`QCPStatisticalBoxData` loses its `outliers` list: a row is numbers. Outliers are points of their own, `(key, value)`, that
belong to the box with that key.

```cpp
box->setOutliers(keys, values);          // replaces them all
box->addData(3, 1, 2, 3, 4, 5, {0.2, 9.1}); // as today
QVector<double> far = box->outliers(3);  // of the box at key 3
```

`setData()` clears the outliers (as today: the container was replaced). The removals remove them too. An outlier without a
box is not drawn and does not count in the ranges; one that has a box does. The key must be the box's, exactly. Several
boxes at one key share their outliers, which are drawn once, with the look of the first of those boxes: they were drawn at
the same place before. An outlier that is not finite is kept and not drawn.

### Error bars

Row i belongs to row i of the data plottable; there is no key to sort by. The errors move to a source of two columns. A
source wants a key, so theirs counts the rows that ever came. That key is never read: error bars find their rows by
index, as today, and take the place on the key axis from the data plottable.

```cpp
errors->setData(minus, plus);
errors->addData(0.1);
errors->viewData(minus, plus, keeper);
errors->removeFirst(100);   // the plottable lost its first 100 rows: a rolling window
double up = errors->at(4).errorPlus;
```

### Histogram

`QCPHistogram` gains the graph's data calls: `setData(values)`, `setData(columns)`, `addData(values)`,
`viewData(...)`, `feed()`. A histogram counts values and has no key: the source's key counts the rows, and
nobody reads it. A view gets its keys from an `iota` range, which holds no memory.
`setDataSource()` stays.

### Feeds

`QCPRowsFeed<P>` is one template for the plottables whose data calls take columns: its `setData(...)`, `addData(...)`,
`removeData*(...)` and `viewData(...)` copy borrowed ranges, then run the plottable's own call on the plot's thread.
Aliases: `QCPBarsFeed`, `QCPCurveFeed`, `QCPFinancialFeed`, `QCPStatisticalBoxFeed`, `QCPPolarGraphFeed`,
`QCPErrorBarsFeed`, `QCPHistogramFeed`. A user's `QCPPlottable1D<D>` gets one from `feed()` too.
`QCPIntervalsFeed` has `setData(columns)`.

### One source interface

`QCPDataSource` (one value column) is used by `QCPHistogram2D` alone. It goes: the histogram reads a source of one column.
Then `QCPMultiDataSource` takes the short name `QCPDataSource`, and its classes follow: `QCPSoADataSource`,
`QCPRowMajorDataSource`, `QCPGrowableDataSource`, `QCPResampledDataSource`. `QCPDataSource2D` stays (a grid).

### Python

Same names. `setData()` copies arrays for these plottables. `at()` gives the row object. The feeds are bound like
`QCPGraphFeed`. `QCPGraphPlottable1D` (the Python base for user types) gets the inherited calls.

## Order of the work

1. `qcp::Rows`, `QCPPlottable1D` on a source, the five built-in types with it, and the outliers (one commit cannot build
   without them). The tests, snippets, examples and the Python glue that used the container.
2. Error bars.
3. Feeds; histogram data calls; intervals feed.
4. One source interface and the renames, in the bindings too.
5. Python (the new calls on each class, the row types), docs, migration page, limits.

Each step ends green. Pictures must not change: this is storage, not drawing. The benches of bars, curve and hit tests stay
within noise, or the cost is written down.

## From the review of this design

A second model read it against the code. Taken: the outliers and the users of the container belong to step 1; the row rule
let floats through; the `dataSource()` getter could not compile for these types; error bars must not look rows up by their
key; what outliers do at a shared key. Not taken: keeping two source interfaces, and plain vectors for error bars and
histograms. Both would leave a second set of names, and those two types without views or feeds.

## Risks

- Reading rows from columns touches several arrays: a loop over candles may get slower. Measured before the merge.
- `at()` by value: `const auto& row = bars->at(i)` still compiles; a pointer to the row does not.
- A user row type with an int, a string or a colour no longer fits `QCPPlottable1D`. The `static_assert` says so, and the
  guide shows the way out: keep those beside the plottable, by row, or derive from `QCPPlottable`.
