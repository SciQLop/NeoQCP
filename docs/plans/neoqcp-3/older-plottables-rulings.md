# NeoQCP 3.0 — the older plottables on data sources: rulings and results

Project 3, step 4, the last one. `a6fa7664..` the commit that adds this file. Design:
`docs/superpowers/specs/2026-12-25-neoqcp-3-older-plottables-design.md`. What changes for users: "The data container" in
`docs/migrating.md`.

## Rulings made on the way

1. **`removeData(key, key)` removes the rows at that key**, on graphs too. Both bounds were documented as included, and the
   call did nothing.
2. **A keeper may run the event loop as it goes**, so a slot can delete the plottable meanwhile. Destructors that let go of
   a source end the feed first. `tests/check-old-idioms.py` checks it.
3. **`dataCommitted` of a histogram** says that the bars show all the values given so far. Calls that come faster than the
   bars share one signal. A strict signal per call would need a queue nobody asked for.
4. **The value range of a box holds its outliers**, and boxes at one key draw their outliers once.
5. **A NaN angle or a NaN box position is refused**, like every other key. It was taken, and drawn nowhere.
6. **`QCPDataSource` has N value columns.** The interface with one column had a single user left, the 2-D histogram. The part
   handle over a source is one template for all owners.
7. **A 2-D histogram asks for one column, also from an empty source**: a growing source could get a second one later.
8. **Arrays of unequal lengths give a source without rows, not without columns.** Asking for column 0 aborted.
9. **Whole-number columns are read through the interface** when a 2-D histogram looks for its bounds. `double` and `float`
   columns are read directly. Binning already worked like this, and the bounds are kept.
10. **Hot loops build a whole row**, a `QCPBarsData` for example, from its columns. The figures below say what it costs.

## Reviews

An opencode review of steps 1 to 3 (10 findings: 6 fixed, 2 documented, 1 is the rule for views, 1 measured) and one of the
rename (4 findings: 2 fixed, rulings 7 and 9; a call with `{}` as values no longer compiles, which is fine).

## Results

Suites: C++ 7408 passed, 0 failed, 169 skipped; ASan 7397; Python 1622; with a display 7561. The 94 guide pictures and
the reference pictures are unchanged. One test failed once, under load: `aStagedSourceBecomesReadyInAStream` appended
faster than its worker, enough rows for a second job. It waits a millisecond per turn now.

Coder workspace (GCC 16, Qt 6.12.0), `debugoptimized`, median of 5 rounds in turn against `b0eefa6c`, 2026-12-26.

| Benchmark | Before | After |
|---|---|---|
| Pan: bars, error bars, candles, boxes, 100 000-point curve | 0.54 to 0.56 ms | 0.53 to 0.58 ms |
| Zoom on 10 000 bars | 13 ms | 13 ms |
| Polar graph of 10 000 points: draw, rotate, export | 2.1 to 2.3 ms | 2.2 to 2.3 ms |
| Click beside 100 000 bars, all in view | 14 ms | 14 ms |
| Click beside a curve of 100 000 points, all in view | 6.4 ms | 6.9 ms |
| Click beside 100 000 error bars, all in view | 28 ms | 31 ms |
