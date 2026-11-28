# Deferred Removal Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every removal takes the object out at once and frees it at the next safe point, never inside the removal call.

**Architecture:** One per-thread free list and operation depth (`src/retire.h/.cpp`). Every removal path becomes "take it, mark it retired, queue the `unique_ptr`". The list is drained when the outermost `QCPEmissionScope` of the thread closes (after its signals), by a posted event when nothing closes, at `~QCustomPlot` and at thread exit. Guards that existed only to survive a mid-operation delete are then removed.

**Tech Stack:** C++23, Qt 6.12, meson, QtTest (one `auto-tests` executable), ASan build on Coder.

**Spec:** `docs/superpowers/specs/2026-11-28-neoqcp-3-deferred-removal-design.md` (approved 2026-11-28). Design check: `.superpowers/sdd/2026-11-22-neoqcp-3-no-raw-pointers/design-check-deferred-removal.md`.

## Global Constraints

- No reformatting; never run clang-format. `git diff -w --stat` must stay close to the plain stat.
- Teardown rulings stand: a dying plot is quiet; dying objects neither take nor are taken, quietly, through the shared helper; `beginTeardown` blocks signals, `destroyed()` still fires; misuse on live objects stays reported; no downcast of a partly destroyed object.
- `[[nodiscard]]` on getters/queries; success-bool actions return void; never `(void)` casts.
- No interim designs, no forwarders kept for old internal names.
- Tests first, red before green; for every use-after-free test show the red ASan output at the task's BASE.
- Builds and suites on Coder `neoqcp` (`build` and `build-asan`, `ASAN_OPTIONS=detect_leaks=0` except where a task turns leak checks on). Local: `build-qt612`, `ninja -j 4`, one build at a time, never `meson setup`.
- Never push. Commit with explicit pathspecs; never commit `.superpowers`, `qt.ini`, `images/`, `plot.png`, `x/`, `subprojects/`.

## Review Focus

1. A removal from a slot of a signal emitted with no scope open (pipeline `busyChanged`, a timer, Qt's own `objectNameChanged`) — the object stays valid until the posted drain; no UAF. Test in Task 2.
2. A `destroyed()` slot of a drained object that removes another object, or deletes the plot — the drain loops and stops touching the plot once it is gone. Test in Task 1.
3. A cross-plot colour scale or alignment group removed from a slot of the other plot — freed by the thread's drain, not the plot's. Test in Task 3.
4. A batch export with no event loop, then plot destruction — nothing leaks (ASan leak check on). Test in Task 1.
5. A removal of a retired object, a setter through its handle, and a queued signal of it — all quiet, nothing delivered. Test in Task 4.

---

### Task 1: The free list and its safe points

**Files:**
- Create: `src/retire.h`, `src/retire.cpp` (add to `meson.build` sources next to `src/signal-delivery.cpp`, and to the headers list the same way)
- Modify: `src/signal-delivery.h/.cpp` (thread depth in `QCPEmissionScope`), `src/teardown.h` (retired state), `src/handle.h` (`state()`), `src/core.cpp` (`~QCustomPlot` drains first)
- Test: `tests/auto/test-retire/test-retire.{h,cpp}` (register in `tests/auto/meson.build` and `autotest.cpp` like `test-teardown`)

**Interfaces:**
- Produces:
  - `namespace qcp::detail { QCP_LIB_DECL void retire(std::unique_ptr<QObject> object); }` — marks retired, `blockSignals(true)`, appends to the thread's list, schedules one posted drain if none is pending. Never deletes.
  - `QCP_LIB_DECL void drainRetired();` — if the thread depth is 0: holds depth 1, deletes queued objects in order through `QPointer`, loops until empty, then drops the depth. At depth > 0: does nothing.
  - `[[nodiscard]] QCP_LIB_DECL bool freeingRetired();` — true while `drainRetired` deletes (child destructors use it).
  - `[[nodiscard]] QCP_LIB_DECL int operationDepth();` — the thread's open `QCPEmissionScope` count.
  - `QCPTeardown`: `[[nodiscard]] bool isRetired() const;` and `void markRetired();` (called only by `retire`).
  - `QCPHandle<T>::state()`: a retired object reads `HandleState::GoingAway`.
  - Test helper in `tests/auto/retire-helper.h`: `inline void drainNow() { QCoreApplication::sendPostedEvents(); qcp::detail::drainRetired(); }`.

Every `QCPEmissionScope` counts in the thread depth, inert ones included (plotless, dying plot). Its destructor: existing plot flush first, then, if the thread depth drops to 0, `drainRetired()`. The posted drain is one `QMetaObject::invokeMethod(qApp-independent per-thread QObject, ..., Qt::QueuedConnection)`. `~QCustomPlot` calls `drainRetired()` before any child goes. A `thread_local` list holder deletes what is left at thread exit.

- [ ] **Step 1: Write the failing tests** in `TestRetire` (retire a `QObject` subclass that records its destruction, and a real `QCPGraph` taken from a plot):
  - `aRetiredObjectLivesUntilTheOutermostScopeCloses`: inside `QCPEmissionScope outer(&plot)` and a nested one, `retire(...)`; still alive after the inner closes; dead after `outer` closes.
  - `aRetireOutsideAnyScopeWaitsForTheEventLoop`: `retire(...)` at depth 0 → still alive; `QCoreApplication::sendPostedEvents()` → dead.
  - `aRetiredHandleReadsGoingAway`: handle to a retired graph: `state() == GoingAway`, `read(nullptr, nullptr).live() == nullptr`, no misuse.
  - `theDrainLoopsWhileDestroyedSlotsRetireMore`: A's `destroyed()` retires B, B's retires C → all three dead after one drain.
  - `aDestroyedSlotThatDeletesThePlotEndsTheDrainSafely`: under ASan, a retired graph's `destroyed()` deletes the plot; the rest of the list is still freed; no UAF.
  - `destructorScopesDoNotFlushInsideTheDrain`: a retired object whose destructor opens a scope and emits: the emission is delivered after its destructor returned (`operationDepth()` seen as ≥ 1 inside the destructor).
  - `plotDestructionDrainsTheList`: retire a graph of `plot`, delete `plot` at depth 0 before any event → graph freed, no leak (run with `detect_leaks=1` in this test's Coder run).
- [ ] **Step 2: Run** `QCP_TEST_CLASS=TestRetire build-asan/tests/auto/auto-tests` on Coder. Expected: does not compile (no `retire`) — the red.
- [ ] **Step 3: Implement** `src/retire.{h,cpp}`, the depth in `QCPEmissionScope`, `markRetired`/`isRetired`, the `state()` rule, `~QCustomPlot`'s first-line drain.
- [ ] **Step 4: Run** `TestRetire`, then the full suite on Coder (`build` and `build-asan`). Expected: all pass, totals = before + new.
- [ ] **Step 5: Commit** `feat(retire): a free list the thread drains at its safe points`.

### Task 2: Plottables and items retire

**Files:** Modify `src/core.cpp` (`removeObject(QCPPlottable&)`, `removeObject(QCPItem&)`, `removePlottable`, `removeGraph`, `removeItem`, `clearPlottables`, `clearGraphs`, `clearItems`, `deletePlottable(s)`, `deleteALegendRow`, `deleteUnlistedItems`), `src/core.h`. Test: `tests/auto/test-retire`.

**Interfaces:** Consumes `qcp::detail::retire`. Produces: every plottable/item removal = `retire(take(handle))` (the existing `take`/`detach` already leaves lists, legend rows, groups, bars stack, colour scale, layer, axes, and unparents). A removal of a retired or dying object is quiet.

- [ ] **Step 1: Failing tests:**
  - `aGraphRemovedFromASlotIsGoneAtOnce`: from a `rangeChanged` slot, `plot.removeGraph(g)`; right after, in the slot: `graphCount()` dropped, `legend` has no row for it, `g.state() == GoingAway`; `destroyed()` not yet fired; fires once after the operation.
  - `aSecondRemoveIsQuiet`: remove twice in one slot → no misuse, one `destroyed()`.
  - `clearGraphsFromASlotFreesAfterTheOperation`: `clearGraphs()` from a slot; each graph's `destroyed()` slot deletes the plot → ASan clean.
  - `aRemoveFromAnUnscopedBusySlotWaitsForTheEventLoop`: slot on `histogram.pipeline().busyChanged` calls `plot.remove(histogram)` during `setBins(8)` → ASan clean, histogram freed after `sendPostedEvents()`. (Red at BASE: the round-22 review's UAF.)
  - `aRemoveFromATimerSlotIsSafe`: `QTimer::singleShot(0, ...)` removes an item mid `replot` cycle → ASan clean.
  - Internal `destroyed()` listeners react at removal, not at the free (`destroyed()` now fires later): `aFillStopsUsingARemovedGraphAtOnce` (plottable-fillbetween.cpp:165/170: remove one side from a slot, render before the drain → the fill draws nothing from it); `aLegendRowLeavesWithItsRemovedSubjectAtOnce` (layoutelement-legend.cpp:370); `aZoomIndicatorForgetsARemovedInsetAtOnce` (item-zoom-indicator.cpp:171). Grep every `QObject::destroyed` connect in `src/` and list each in the report with the test that covers it; each one's work moves into the leave path that `take` runs.
- [ ] **Step 2: Run on Coder build-asan** → red (UAF / wrong timing). Paste the ASan top frames into the report.
- [ ] **Step 3: Implement** the removal paths on `retire(take(...))`; `clear*` become a plain loop over a copy of the list calling the same path; `qcp::drain` is no longer called by them.
- [ ] **Step 4: Full suite on Coder, both builds.** Fix tests that checked synchronous destruction by calling `drainNow()` or checking the handle state; list each changed test in the report.
- [ ] **Step 5: Commit** `fix(retire): plottables and items leave at once and are freed after the operation`.

### Task 3: Axes, layers, groups and layout elements retire

**Files:** Modify `src/core.cpp` (`removeObject` for axis, layer, layout element, bars group, plottable group; `removeLayer`, `deleteLooseElements`), `src/layoutelements/layoutelement-axisrect.cpp` (`removeAxis`), `src/layout.cpp` (`remove`, `clear`), `src/layoutelements/layoutelement-legend.cpp` (`removeItem`, `clearItems`), `src/plottables/plottable-group.cpp`, `src/plottables/plottable-bars.cpp` (bars group), `src/polar/` radial axis removal, `src/alignment-group.cpp`. Test: `tests/auto/test-retire`.

**Interfaces:** Consumes `retire`. Produces: one leave function per family that does what its destructor's leave code does today (unlist, detach dependents, unparent) without deleting: `QCPAxisRect::takeAxis(QCPAxis*) -> std::unique_ptr<QCPAxis>`, `QCustomPlot::takeLayer(QCPLayer*) -> std::unique_ptr<QCPLayer>`, `QCPPlottableGroup`/`QCPBarsGroup` leave via a private `takeGroup`, layout elements via the existing `QCPLayout::take`/`takeAt`. All private or `\internal`; the public API stays `remove`.

- [ ] **Step 1: Failing tests:**
  - `anAxisRemovedFromASlotIsGoneAtOnce` (its plottables follow the existing axis-removal rule; queries reflect it in the slot).
  - `aLayerRemovedFromASlotIsGoneAtOnce`, `aLegendRowRemovedFromASlotIsGoneAtOnce`, `aLayoutClearFromASlotFreesAfterTheOperation` (an element's `destroyed()` deletes the plot → ASan clean).
  - `aColourScaleOfAnotherPlotRemovedFromASlotIsSafe`: plot B's colour scale used by a colour map in plot A; a slot of A removes the scale → ASan clean.
  - `anAlignmentGroupMemberRemovedFromASlotIsSafe`.
- [ ] **Step 2: Run on Coder build-asan** → red where BASE had a window; for each test green at BASE say why (guard test).
- [ ] **Step 3: Implement** the take functions and route every removal of these families through `retire`.
- [ ] **Step 4: Full suite, both builds.**
- [ ] **Step 5: Commit** `fix(retire): axes, layers, groups and layout parts leave at once`.

### Task 4: A retired object is inert

**Files:** Modify `src/signal-delivery.cpp` (`flushFrom` skips retired senders), `src/retire.cpp`, the pipeline owners if a landed job emits (`src/plottables/plottable.cpp` debounce timer, `src/datasource/async-pipeline.cpp`). Test: `tests/auto/test-retire`.

**Interfaces:** Consumes `isRetired()`. Produces: a retired object's queued emissions are dropped; its pending pipeline job landing before the drain changes nothing visible and emits nothing; its debounce timer is stopped at retire (`retire` calls a `QCPTeardown` hook `virtual void retireParts() {}` overridden where a timer or pipeline lives — the only virtual this plan adds).

- [ ] **Step 1: Failing tests:** `aRetiredObjectsQueuedSignalIsNotDelivered`; `aJobLandingOnARetiredGraphDoesNothing` (start a heavy job, remove from a slot, let the job land before `drainNow()`: no `dataChanged`, no repaint request, no crash); `aFluentSetterOnARetiredGraphIsQuiet`; `aRemoveOfARetiredLayerIsQuiet`.
- [ ] **Step 2: Run** → red.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Full suite, both builds.**
- [ ] **Step 5: Commit** `fix(retire): a retired object says and does nothing`.

### Task 5: The two misuse reports

**Files:** Modify `src/teardown.h` (or `src/retire.cpp`: one helper the part destructors call), part destructors that already call `beginTeardown` (the helper goes inside `beginTeardown`, not per class), the inside-draw flag users (`src/drawable.cpp`, layer draw, hit test, layout). Test: `tests/auto/test-retire`, misuse recorder from `tests/auto/misuse-recorder.h`.

**Interfaces:** Produces: `beginTeardown` reports "a part was deleted inside an operation: use remove()" when `operationDepth() > 0 && !freeingRetired()` and the plot is not itself being destroyed; `retire` reports "removed inside a draw, hit test or layout pass" when the inside-draw flag of its plot is set, and still retires (the object is unlisted only after the pass: queue the take for the end of the pass).

- [ ] **Step 1: Failing tests:** `aPlainDeleteInsideAnOperationIsReported` (direct-emit slot deletes a graph: one misuse); `aPlainDeleteInADeferredSlotIsFine` (no misuse); `aPlainDeleteInPlainCodeIsFine`; `aCascadeInsideTheDrainIsNotReported` (retire an axis rect with axes and plottables: no misuse); `aRemoveInsideADrawOverrideIsReportedAndSafe` (ASan clean).
- [ ] **Step 2: Run** → red.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Full suite, both builds; the ~98 test sites that delete inside a `connect` lambda must stay green without change except those in direct-emit slots — list every test changed and why.**
- [ ] **Step 5: Commit** `feat(retire): report a delete or removal the safe point cannot cover`.

### Task 6: Remove what only survived mid-operation deletes; docs; lint

**Files:** `src/signal-delivery.h` (`qcp::drain` if no user is left), `src/core.cpp`, `src/plottables/*.cpp`, `src/items/*.cpp` (the "emit last / touch nothing after" `alive` guards and their comments in setters of plot-owned objects), `src/plottables/plottable-group.cpp`, `tests/check-old-idioms.py`, `docs/concepts.md:243`, `docs/migrating.md:129`, `docs/interactions.md` (deleting from slots), `changelog.txt`.

**Interfaces:** Consumes everything above. Keeps (spec "What stays"): the plot event handlers' `alive(this)` guards, guards on timer/pipeline/cross-plot paths where a plain delete can still happen, `drain` in layout `clear` only if a test needs it, the handle gate, the teardown rules.

- [ ] **Step 1:** For each guard you intend to remove, name the test that covers its case through `retire`; a guard with no covering test stays (list both sets in the report).
- [ ] **Step 2:** Remove them in small commits, full suite on Coder (both builds) after each batch.
- [ ] **Step 3:** Lint: a `delete` of a plottable, item, axis, layer, group or layout element in `src/` outside `retire.cpp` and destructors is flagged; one self-test line, proven by mutation.
- [ ] **Step 4:** Docs: rewrite the contract in `concepts.md`, `migrating.md`, `interactions.md` to the spec's seven points; changelog entry under 3.0 ("removal is deferred: `destroyed()` fires after the operation").
- [ ] **Step 5:** Drop the stash `round23-partial-busy-queued` (`git stash list` first: drop only that one). Commit `refactor(retire): drop the guards the safe point replaced` and `docs: remove means gone now, freed later`.

## Report contract (every task)

Report to `.superpowers/sdd/2026-11-28-neoqcp-3-deferred-removal/task-N-report.md`: commits; red-before evidence per test (ASan frames for UAF); tests changed and why; per-file diff stat plus `git diff -w --stat`; Coder `build` + `build-asan` ninja exit codes, summed Totals, testlog time, error-line count, SKIP list if the count changes; clang total (`python3 ~/clangcheck.py`); lint self-test and scan; /tmp files created and deleted.
