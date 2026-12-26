# NeoQCP 3.0: API clean-up (project 4)

Everything the 3.0 milestones put off to "project 4". After this stage the public API stops moving, except for
additions. The base is `docs/superpowers/plans/2026-11-22-neoqcp-3-strong-types.md`, approved on 2026-11-22 and never
run. Its 14 rulings hold unless this file says otherwise. The features (items on polar areas, click signals with
handles, axis tags, ...) are the next stage: they are additions.

## Why

A bare number hides its unit. `setPadding(5)` is pixels, `setWidth(5)` is hours or pixels, `setAngle(5)` is degrees.
Two numbers in a row can be swapped and nobody notices. Names left over from the renames say what is no longer true.
Enums of one class share a prefix with another class' enums.

## Rules

1. **A number in the coordinates of an axis is a plain `double`.** `setRange(0, 5)`, `setGraphKey(3)`, `setWidth(0.8)`
   for bars in key units. Any other unit has a type.
2. **One quantity, one type.** `QCP::PixelLength` (`8_px`), `QCP::Degrees` (`45_deg`), `std::chrono::milliseconds`
   (`200ms`), `QCP::Position` for a point of an item, `QCP::CellIndex` and `QCP::GridSize` for cells.
3. **No type for a number whose function already names it.** Counts, factors, fractions. A value out of range is a
   misuse and changes nothing.
4. **Three values or more, or values with defaults: a struct** with designated initialisers.
5. **The typed call replaces the bare one**, in the class and in its `*Ops`. No twin, no forwarder.
6. **Python takes a plain number where the type has one number in it.** `axis.setPadding(5)` and
   `axis.setPadding(QCP.PixelLength(5))` do the same. The function name and the docs give the unit. Reading gives the
   value type, and `float(length)` works. Durations are whole numbers of milliseconds, both ways, as
   in PySide (`QTimer.setInterval()`).
7. No behaviour change in a typing step. No picture moves.

## What changes against the November plan

| Plan | Now | Why |
|---|---|---|
| `Length` is a variant of three types, bars are `setWidth(DataLength{0.8})` | `QCP::Length` converts from `double` (axis units), `PixelLength` and `RatioLength`: `setWidth(0.8)`, `setWidth(12_px)`, `setWidth(QCP::RatioLength{0.1})`. No `DataLength` | rule 1; the common call stays short |
| `DataLength` for the width and whiskers of a box | plain `double` | rule 1 |
| `QCP::Fraction` for `setRescaleMargin`, `setColorStopAt` | no type; a value outside the range is a misuse | rule 3 |
| `QCP::Anchor` for the position alignment of a text | dropped | `setPositionAlignment` names it |
| Python: a value type per C++ type | the same, plus rule 6 | short calls |

## Types (`src/coords.h`)

```cpp
namespace QCP {
struct PixelLength { double px = 0; };            // exists; + - between two, * / by a double, <=>, unary -
struct RatioLength { double ratio = 0; };         // a share of the axis rect
struct Degrees { double degrees = 0; };           // the function says the direction
class  Length;                                    // axis units (double), PixelLength or RatioLength
struct CellIndex { int key = 0; int value = 0; }; // which cell
struct GridSize { int key = 0; int value = 0; };  // how many
struct Extent { QCPRange key; QCPRange value; };
struct NumberFormat { char format = 'g'; bool beautiful = true; bool multiplyCross = false; };
}
```
`Length` is a class, not a `std::variant`: `setWidth(1)` with an `int` must compile. Literals: `_px`, `_deg`.
All of them: `constexpr`, compared with `==`, printed by `QDebug`, declared as metatypes, equal hash not needed.

## Steps

Each step ends with every caller moved (src, tests, examples, snippets, docs, Python), a row in `docs/migrating.md`
per removed spelling, `tests/check-old-idioms.py` knowing the removed spellings, and the suites green.

1. **Names.** `QCPGraphComponent` becomes `QCPLineComponent` (graphs and curves share it). `TestMultiGraph` and
   `TestMultiDataSource` lose "Multi", with their directories. The enums NeoQCP added are `enum class` with plain names:
   `QCPIntervals::{HitPart, EditMode, SnapMode, Style, StackMode}`, `QCPHistogram::Style`, `QCPLaneLayout::Placement`,
   `QCPWaterfallGraph::OffsetMode`, `HitPart` of the spans, the three of `QCPOverlay`, `QCPPipelineScheduler::Priority`,
   `QCPItemCreationState::State`: `QCPIntervals::Style::Wave`. Enums that come from QCustomPlot keep their spelling.
2. **Rows are counted in `qsizetype`.** `QCPDataRange`, `QCPDataSelection`, the `plottableClick` signals, hit details.
   Clicks, hover and selections work past 2^31 rows; the limit leaves `docs/limits.md`.
3. **Theme shortcuts.** `setThemeBackground()` and its six siblings (a stylesheet uses them) write to the plot's own
   theme. On a plot that shows a shared theme they first copy it: the other plots do not change.
4. **The types, and positions.** `src/coords.h` as above. Position setters of the item handles take `QCP::Position`;
   `setCoords()` and `setPixelPosition()` go, `set()` covers them. `zoomAt(QCP::Pixels, double)`,
   `panByPixels(QCP::PixelOffset)`, `addInset(QCP::AxisRatio topLeft, QCP::AxisRatio bottomRight)`.
5. **Cells and drag axes** (plan task 3).
6. **Pixel lengths** (plan tasks 4 and 5).
7. **Angles and widths** (plan task 6, with `Length` as above). The `WidthType` and `SpacingType` enums go.
8. **Structs and durations** (plan task 7 without `Fraction` and `Anchor`). `Ms` leaves the names of the delays.

## Tests that matter

- For every retyped setter a `static_assert` that the bare number no longer compiles, and one runtime check that the
  number arrives unchanged.
- A stylesheet still sets the theme of a plot, and only of that plot.
- A selection and a click past `INT_MAX` rows, on a source that computes its values (no memory).
- Python: number, value type and wrong type for each converter; a property set by a number.
- Reference pictures and the 94 guide pictures do not move.
