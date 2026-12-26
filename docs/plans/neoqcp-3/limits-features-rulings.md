# Known limits and four new calls: rulings

Design: `docs/superpowers/specs/2026-12-26-neoqcp-3-limits-design.md`, with its "Rulings after the critique".
What follows was decided while the code was written and reviewed.

1. **Interval ids are optional, and unique.** Without ids, `setData()` numbers the rows from 0 and `addData()` goes on from one past the
   greatest id. An id that is already present is misuse and changes nothing. It does not throw: a feed's call runs in the event loop.
2. **One centre along an axis is accepted** (correction of L9). A window of data may hold one spectrum. One warning names the edges form.
3. **A click event without a hit** carries `QCPDataPoint { .row = -1, .component = -1 }`, and this is the default value.
4. **`QCPLayoutGrid::setWrap()` moves nothing.** It says where the next free cell is; `setFillOrder(order, true)` places again.
5. **`QCP::AxisRatio` on a polar area is a fraction of the area's rect.** Before, x was a fraction of the turn and y of the radius: two
   fractions of one struct with different meanings. A label in the corner of a polar plot is the common case. `QCP::Data` places by
   angle and radius.
6. **Polar rubber band and `rescaleAxes()`** (a16). The band asks the pixel of each row, so nothing is selected through the disc.
   `rescaleAxes()` still moves a polar radial axis, and stays documented.
7. **A y with as many numbers as z is 2-D**, the rows of each column in turn. With two columns, a y in order is read as the edges of one
   column and its rows instead: both have the same counts. One row per column is a lone centre, with its warning.
8. **Queries are quiet.** `QCPIntervals::pixelOf()` and `hitTest()` answer nothing without axes; only a draw reports the lost system.
9. **The Python generator sees a row plottable as its base class.** shiboken loses every base behind a template, so curves, bars, candles,
   boxes and polar graphs were no plottables in Python. For the parser alone, `QCPPlottable1D<Row, Base>` is an alias of `Base`; the
   module checks at import that the base sits at offset zero, which that view needs.
10. **No return-value heuristic.** It made one result, the inset, a Python child of the rect asked, and it died with that wrapper.

## Reviews

- The design had one critique by another model before the code.
- The code had two reviews by other models. One bug of the second is fixed: fixed row heights and column widths
  were lost after `setWrap()` and `setFillOrder(order, true)`.
- The first form of ruling 1 had two faults, found when read again: a second `addData()` without ids always clashed, and a clash through
  a feed threw in the event loop.
- The first test run of the whole stage found three bugs no review had: the picture of a colour map ignored the given cell edges (clicks
  and fits used them), `yAt()` too, and a map of two columns with drifting rows was read as one column. The axis tag drew again at each pan
  that changed the ink of a label.
- The first Python run found the two binding faults of rulings 9 and 10, both older than this stage, and a flat y per cell refused beside
  a 2-D z.
- The new bases of the row plottables in Python (ruling 10) had a review of their own. It feared that boxes had lost `setKeyAxis()`: they inherit
  it, as every plottable does. One change stays on purpose: `curve.setPen(None)` is a `TypeError`. It used to do nothing.
