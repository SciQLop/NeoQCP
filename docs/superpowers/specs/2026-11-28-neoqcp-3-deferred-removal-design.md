# NeoQCP 3.0 — "remove means gone now, freed later"

Status: v3, approved direction 2026-11-28 ("stick to the Qt model"). Replaces the open-ended defence of rounds 16–23.

## Why

3.0 promises that a user slot may delete anything, at once, even the plot. Every library function that
can reach user code then has to survive its object, its list or its plot vanishing under it. Rounds
16–23 closed those windows one by one and each round found new ones. The promise was never a design
decision: it grew from crash fixes (NeoQCP main, 2026-10-23/24) and was written into `migrating.md` and
the 3.0 plans afterwards.

Qt already has the answer, the same one game engines use (Unity `Destroy`, Godot `queue_free`): removing
always works, from anywhere; the object is gone *now* for every query; the memory is freed later, by
`deleteLater()`. Nothing removed can disappear while library code is on the stack.

## The Qt model this follows

Qt keeps two events apart. *Removed* is a notice of its own: `rowsRemoved` for a model,
`QGraphicsScene::removeItem` handing the item back, a `ChildRemoved` event for a widget. *Freed* is
`destroyed()`, which Qt documents as "emitted immediately before the object is destroyed" — it is
about memory, and says nothing about when that happens relative to the removal. To delete from a slot,
Qt's rule is `deleteLater()`: "the object will be deleted when control returns to the event loop".
NeoQCP 3.0 follows exactly that, and adds nothing of its own on top.

## The contract (user-facing)

1. Every removal — `plot.remove(h)`, `h.remove()`, `removeGraph`, `removePlottable`, `removeItem`,
   `removeLayer`, `removeAxis`, layout `remove`, legend `removeItem`, `clear*` — works from anywhere:
   plain code, any slot, an input handler, a `destroyed()` slot. A second removal of the same object is
   quiet.
2. **Removed now.** When the call returns the object is out of every list, layer, legend, group, stack
   and colour-scale link, off screen, and unparented; every query already reflects it. Its handle reads
   `GoingAway`: not live, quiet for setters and removals. The plot emits the matching *removed* signal
   (`plottableRemoved(QCPPlottable*)`, `itemRemoved(QCPItem*)`; the axis rect `axisRemoved(QCPAxis*)`;
   the layout `elementRemoved(QCPLayoutElement*)`), through the thread's emission queue like every other
   plot signal. The object emits nothing afterwards.
3. **Freed with `deleteLater()`.** The library calls `deleteLater()` on the removed object: Qt deletes
   it when control returns to the event loop, and `destroyed()` fires then, with its Qt meaning.
   Without a running event loop Qt's documented rules apply (deleted when the loop starts, or when the
   thread finishes); `~QCustomPlot` also deletes the objects it removed that are still pending, so a
   batch export that destroys its plot leaks nothing.
4. **Plain `delete`** is Qt's business: fine in plain code; from a slot, Qt's rule is `deleteLater()`.
   NeoQCP keeps today's guards so a plain delete in a deferred slot still works, and reports a plain
   delete of a part while an operation is open ("use remove() or deleteLater()"); the queue is the
   thread's, so an operation on one plot holds a part of another just the same.
5. **The plot widget** follows the same Qt rule; the existing guards for a plot deleted from a mouse
   slot stay.
6. Removing inside a draw, hit-test or layout virtual stays out of contract (round-22 ruling), reported.
7. Plot teardown keeps the 11-26 rulings (dying plot quiet, Rule A/B, `destroyed()` fires).

## The mechanism (library)

- **Remove = take + `deleteLater()`.** Every removal path ends in one function,
  `qcp::detail::retire(std::unique_ptr<QObject>)`: it marks the object retired, blocks its signals and
  calls `release()->deleteLater()`. The take side is the existing `take`/`takeAt` logic, which already
  leaves lists, legend rows, groups, bars stacks, colour scales, layers and axes, and unparents
  (core.h:492-503). Axes, layers, plottable groups, bars groups and radial axes get the leave code
  they lack today. `qcp::detail::removeObject`, the `remove*` members, `clear*`, `deletePlottable(s)`,
  `deleteALegendRow`, `deleteLooseElements`, `deleteUnlistedItems` all go through it.
- **The library's own `destroyed()` listeners** (legend row → subject, fill-between → its two sides,
  zoom indicator → its inset, and any other `connect(..., &QObject::destroyed, ...)` in `src/`) react
  at removal: their work moves into the leave path. `destroyed()` stays connected only as the backstop
  for a plain `delete`.
- **A retired object is inert.** Signals blocked; its queued plot emissions dropped; its pipeline jobs
  and debounce timer stopped at retire. Fluent setters through its handle are quiet (`GoingAway`).
- **The plot remembers what it retired** (a list of `QPointer<QObject>`) only so `~QCustomPlot` can
  delete those still pending; nothing else reads it.
- **Detecting rule 4:** a part's `beginTeardown` reports when the part is not retired (so the delete is
  not the library's own `deleteLater()`), its plot is not tearing down, and the thread's emission queue is
  open.

## What this removes, and what stays

Goes: `qcp::drain` and the guarded loops in `clearPlottables`, `clearGraphs`, `clearItems`, layout
`clear`, legend `clearItems`; most of `~QCPPlottableGroup`'s loop; the "emit last, touch nothing after"
discipline in setters of plot-owned objects; the round-23 queued `busyChanged` (stash
`round23-partial-busy-queued` is dropped). Stays: the plot event handlers' `alive(this)` guards (the plot
is a widget a slot may still delete); guards on paths where a *plain* delete can still happen; the
handle gate; the teardown rules. A guard is removed only when a test shows the removal path covers it.

Recorded debt, so it is not read as an oversight: about twenty `alive` guards stay in
`plottable-graph.cpp`, `plottable-histogram.cpp`, `plottable-colormap2.cpp` and
`plottable-colormapped.cpp`. What they cover is not a `qcpEmit` but `QCPAsyncPipeline::submit()`,
which may run its job inline, and the pipeline's own `busyChanged(true)`, a direct Qt signal no
emission scope can hold: a slot reached there can still plain-delete the plottable. The way out is to
send `busyChanged` through the thread's emission queue, after which the same rule as below applies to
them.

## Behaviour changes (accepted)

- `destroyed()` of a removed object fires when Qt runs the deferred delete, as with any `deleteLater()`.
  Code that wants "it was removed" listens to the new *removed* signals; code that checks "is it gone"
  asks the handle. Tests that checked a `QPointer` right after a removal call
  `QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete)` first, or check the handle.
- Memory of a removed object is held until the deferred delete runs.
- `docs/concepts.md:243`, `migrating.md:129` and `interactions.md` are rewritten to this contract.
- Future Python bindings: a Python-owned part's dealloc calls remove, not `delete`.

## Non-goals

No change to handles exposing `T*` (no-raw-pointers plan). No change to signal deferral itself. No
NeoQCP free list or safe points of its own: Qt's deferred delete is the only one.

## Tests (new)

Remove from a slot, then query (removed now) and get the *removed* signal; `destroyed()` fires only after
the deferred delete; a second remove is quiet; clear from a slot; remove from a timer and from an
unscoped direct emit (pipeline `busyChanged`) — ASan clean; remove a cross-plot colour scale; a fill,
legend row and zoom indicator stop using a removed object at once; a retired object's queued signal and
late pipeline job do nothing; plain `delete` inside an operation reports; remove inside a draw override
reports; a plot destroyed with removals still pending leaks nothing (ASan leak check on).
