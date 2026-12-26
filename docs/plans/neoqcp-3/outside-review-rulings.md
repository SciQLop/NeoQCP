# NeoQCP 3.0 — a review of the whole library by another model: rulings and results

`cb1cd9dd..` the commit that adds this file. Mistral 5 Flash read the library with four questions: what has bugs, what is
easy to misuse, what is slow, what takes too many lines. Every claim was checked before anything changed.

## What changed

1. **Nine bugs**: a tick past the last category, a zoom lost to a new category, arrows without a length in one row, the
   colours of hexagonal bins after `setMinimumCount()`, the value fit of polar bars, an angle without a radial axis, the
   lines of `events()` and the names of `stack()` in Python, and the radius of a circle drawn in Python (pixels instead of
   data units, found by the picture check in CI).
2. **Streamlines are traced on a worker.** A dense field blocked the window for seconds.
3. **An edit of a graph is shown once per burst.** Every `addData()` drew the plot: 500 appends made 500 frames.
4. **Shorter calls**: `twinY()`, `twinX()`, `polarArea()` in C++, and the setters the chained form missed.
5. **Two things say so instead of going on**: swapped bounds in `setRange()`, and axes or areas of another plot in an item
   position.

## Speed: what was measured

| Claim | Result |
|---|---|
| Edits drop the gap cache | true, costs nothing: the cache covers the visible rows only |
| Ticks are made again on each replot | true, below 3 % of a frame with 16 axis rects |
| The layer offsets are computed several times a frame | true, 0.4 ms of a pan over 1000 graphs; left as it is |
| *not claimed* | the automatic fit read every value after each append: 9 ms a frame on 10 million rows. It reads the summary of the graph now: 0.24 ms |
| *not claimed* | removing graphs was cubic, because each removal laid the whole legend out again, hidden or not |

## Rulings made on the way

1. **`alreadySorted = true` is never checked** in a release build (maintainer): the flag exists to skip that check.
2. **`setCategories()` refits the axis only when it showed every category**, or had none.
3. **`twinY()` takes the hidden right axis first**, then adds one. It has no grid: two grids on one plot are unreadable.
4. **`polarArea()` replaces an axis rect only when it is unused.** One with data or items stays, and the call is refused.
5. **A hidden inset, the legend among them, is not laid out.** Its rect is the one of its last layout until it shows again.
6. **The density of streamlines stops at 10**: 40 took nine seconds, for a picture that is black.
7. **Coordinate types stay as they are.** Fewer of them would bring back numbers without a unit.
8. **An edit made in a `beforeReplot()` slot asks for no second replot**: the one that follows shows it. Edits are queued
   since this round, and a slot that edits on every frame would have replotted for ever.
9. **A hidden element takes no part in an alignment group.** A hidden inset keeps an old rect, which moved the others.
10. **Every program of `examples/user-code` runs in Python and a test starts it.** `callout` and `peak-fit` were drafts that
    never ran.
11. **C++ code called during a replot must not throw**, as for any Qt event handler. The library does not catch it.
