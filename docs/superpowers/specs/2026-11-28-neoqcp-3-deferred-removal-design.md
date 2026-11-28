# NeoQCP 3.0 — "remove means gone now, freed later"

Status: draft v2 for the maintainer, 2026-11-28. Replaces the open-ended defence of rounds 16–23.
v2 folds in the design check (`.superpowers/sdd/2026-11-22-neoqcp-3-no-raw-pointers/design-check-deferred-removal.md`,
holes H1–H8, simpler variants S1–S3).

## Why

3.0 promises that a user slot may delete anything, at once, even the plot. Every library function that
can reach user code then has to survive its object, its list or its plot vanishing under it. Rounds
16–23 closed those windows one by one and each round found new ones. The promise was never a design
decision: it grew from crash fixes (NeoQCP main, 2026-10-23/24) and was written into `migrating.md` and
the 3.0 plans afterwards.

The contract game engines use (Unity `Destroy`, Godot `queue_free`) is the least error-prone for users:
removing always works, from anywhere; the object is gone *now* for every query; the memory is freed at a
safe point. Nothing removed can disappear while library code is on the stack.

## The contract (user-facing)

1. Every removal — `plot.remove(h)`, `h.remove()`, `removeGraph`, `removePlottable`, `removeItem`,
   `removeLayer`, `removeAxis`, layout `remove`, legend `removeItem`, `clear*` — works from anywhere:
   plain code, any slot, an input handler, a `destroyed()` slot. A second removal of the same object is
   quiet.
2. **Gone now.** When the call returns the object is out of every list, layer, legend, group, stack and
   colour-scale link, off screen, and unparented; every query already reflects it. Its handle reads
   `GoingAway`: not live, quiet for setters and removals. No signal of it is delivered afterwards.
3. **Freed later.** The C++ object is deleted at the next safe point (below); its `destroyed()` fires
   then. Never inside the removal call itself.
4. **Plain `delete`** stays fine in plain code and in a slot delivered at the end of an operation (most
   slots: every deferred signal). Inside an operation — a direct emit, an input-event override, a
   draw/hit-test/layout virtual — it is misuse, reported where the library can see it ("use remove()").
5. **The plot widget** follows Qt's rule: from a slot, `deleteLater()` is always safe; the existing
   guards for a plot deleted from a mouse slot stay (no change for users).
6. Removing inside a draw, hit-test or layout virtual stays out of contract (round-22 ruling), now
   reported instead of undefined.
7. Plot teardown keeps the 11-26 rulings (dying plot quiet, Rule A/B, `destroyed()` fires).

## The mechanism (library)

- **Retire = take + queue (S1).** Every removal path ends in one function: it calls the existing
  `take`/`takeAt` logic (which already leaves lists, legend rows, groups, bars stacks, colour scales,
  layers and axes, and unparents — core.h:492-503), blocks the object's signals, and pushes the returned
  `unique_ptr` on the free list. Axes, layers, plottable groups and radial axes get the leave code they
  lack today. `qcp::detail::removeObject`, the `remove*` members, `clear*`, `deletePlottable(s)`,
  `deleteALegendRow`, `deleteLooseElements`, `deleteUnlistedItems` all go through it.
- **One per-thread free list and depth (S2).** `thread_local` operation depth, counted by every
  `QCPEmissionScope` (plot or plotless), and a `thread_local` list of retired objects. Objects are only
  ever retired on the GUI thread (thread guards). Cross-plot colour scales, alignment groups, taken
  objects, the pipeline and the lane layout need no plot to look up.
- **Safe points — where the list is drained:** (a) when the outermost scope on the thread closes, after
  the queued signals are delivered as today (S3); (b) a posted event, queued once when the list becomes
  non-empty, for removals made where no scope is open (an unscoped direct emit, a timer, plain code);
  (c) the start of `~QCustomPlot`, and thread exit. Draining holds the depth at 1 and marks "freeing", so
  destructors run with no flush of their own and child-cascade deletes are not reported (H4); it loops
  until the list is empty, since a `destroyed()` slot may retire more.
  A removal therefore never frees inside its own call, even where no scope covers the caller: the H3
  coverage gap (326 emitting functions, timers, internal slots) no longer matters for removals.
- **Retired object is inert (H7).** Signals blocked at retire; its queued emissions are dropped (the
  queue already drops dead senders: also drop retired ones); its pipeline jobs and timers are cancelled
  at retire. Fluent setters through its handle are quiet (`GoingAway`).
- **Detecting rule 4:** a part's destructor reports when the thread's depth is > 0 and it was not
  freed by the drain. Draw/hit-test/layout virtuals already carry an inside-draw flag; a removal there
  reports.

## What this removes, and what stays (H7 of the check)

Goes: `qcp::drain` and the guarded loops in `clearPlottables`, `clearGraphs`, `clearItems`; most of
`~QCPPlottableGroup`'s loop; the "emit last, touch nothing after" discipline in setters for plot-owned
objects; the round-23 queued `busyChanged` (stash `round23-partial-busy-queued` is dropped).
Stays: the `alive(this)` guards in the plot's event handlers (the plot stays deletable from a slot);
guards on timer/pipeline/cross-plot paths where a *plain* delete can still happen; `drain` in layout
`clear` until layout elements retire too; the handle gate; the teardown rules.
Each removal of a guard keeps its tests green; a guard is only removed when a test shows the retire
path covers it.

## Behaviour changes (accepted)

- `destroyed()` of a removed object fires at the next safe point, not inside `remove()`. Tests that check
  a `QPointer` right after `remove()` check the handle (`GoingAway`) instead, or drain first (a test
  helper that drains the free list).
- Memory of a removed object is held until the safe point (normally the end of the current event).
- At a drain, queued signals come before `destroyed()`s.
- `docs/concepts.md:243` and `migrating.md:129` are rewritten to the contract above.
- Future Python bindings: a Python-owned part's dealloc calls retire, not `delete`.

## Non-goals

No change to handles exposing `T*` (no-raw-pointers plan). No change to signal deferral itself.

## Tests (new)

Remove from a slot, then query (gone now); `destroyed()` fires at the drain, not before; a second remove
is quiet; a `destroyed()` slot that removes the next object (chain); clear from a slot; remove from a
timer and from an unscoped direct emit (freed by the posted event, no UAF under ASan); remove a
cross-plot colour scale; plain `delete` inside a direct emit reports; remove inside a draw override
reports; export with no event loop then plot destruction frees everything (ASan leak check on).
