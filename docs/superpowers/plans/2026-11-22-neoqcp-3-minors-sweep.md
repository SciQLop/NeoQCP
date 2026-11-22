# NeoQCP 3.0 minors sweep Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development to implement this plan
> task-by-task.

**Goal:** fix the deferred items of milestones 1-6h and the examples migration that a user can still meet.

**Architecture:** five independent batches, each one commit series with a failing test first. No new concepts: every
new API reuses an existing 3.0 shape (fluent handles via `qcp::HandleFor<T>` + an `Ops` class, `setTitle(text,
QCPTextStyle)` + `titleElement()` as on `QCPAxisRect`, the misuse handler for refusals).

**Tech Stack:** C++23, Qt 6.12, meson, QtTest.

**Spec:** the maintainer's go-ahead of 2026-11-22 ("address those minors and maybe some others from previous
steps"). Triage of all ~200 deferred items against `3198886c`: the reports quoted per task below (evidence lines).
Left out on purpose: maintainer decisions (findings rows 8, 19-22, R-10, strong-type inventory, rect colour-bar gap),
new features (grid spans, click-signal handles, axis value tag, polar items/tracers, vertical-key intervals), perf
notes, test-gap/cleanup rows, Python-binding rows.

## Global Constraints

- Branch `neoqcp-3.0`, worktree `/home/jeandet/Documents/prog/NeoQCP-3.0`. Commit with explicit pathspecs; never
  commit `.superpowers`, `qt.ini`, `images/`, `plot.png`, `x/`, `subprojects/*`. Never push.
- A failing test before every fix (QtTest under `tests/auto/`, new files listed in `tests/auto/meson.build`).
- 3.0 style: no forwarders, no deprecated twins, handles not raw pointers, small functions, short names.
- `tests/check-old-idioms.py` and `check-sources.py` stay green; public API changes get a line in `docs/` where the
  API is documented and in `docs/migrating.md` if a 2.x user would notice.

## Review Focus

- A plottable or item moved between two plots: it must follow the new plot only (Task 1).
- A refused add: the object must be left exactly as before the call (Task 1).
- Ranges of different lengths, empty ranges, rvalue vectors (Task 2).
- A handle to a deleted grid/legend/polar axis: chained setters report misuse, never crash (Task 3).
- Log axes with a negative or tiny range (Task 4); annotation text sitting on its target (Task 5).

---

### Task 1: lifetime bugs

- `QCPColorMap2` connects to its first plot's `afterLayout` once and never reconnects after a move to another plot
  (`src/plottables/plottable-colormap2.cpp:63-70`). Test: move a colour map from plot A to plot B; a layout of B
  updates it, a layout of A no longer does.
- An add refused after a partial adopt leaves the object half moved: for items, `setParent` runs before the axes
  check (`src/core.cpp` ~2047 vs 2056); `registerJoinedPlottable` can fail after `setParent`; an item position bound
  to another plot's axes keeps them (~2054). Fix: run every check before the first mutation. Tests: each refusal
  leaves parent, plot and positions unchanged.
- `QCPPolarArea::add<T>` builds the object before the capability refusal (`src/construct.h` ~235, 253): refuse
  first. Test: a refused type is never constructed (a counting test type).

### Task 2: data API

- `QCPPlottable1D(keys, values)` truncates silently to the shorter range (`src/plottables/plottable1d.h:343-348`);
  `setData` reports a length mismatch. Make the constructor go through the same check and report.
- `QCPGraphOps::setData` takes `const std::vector&` only (`plottable-graph.h:561`): accept rvalues without a copy
  (one by-value parameter moved in, not two overloads).
- `ax->line(keys, columns)` does not compile (`axisrect-shortcuts.h:38`) while `add<QCPGraph>(keys, columns)` does:
  add the columns form of the shortcut, same options.
- `setData` of bars, curve, financial, statistical box and error bars takes `QVector` only (bars.h:248,
  curve.h:132-134, financial.h:169, statisticalbox.h:148, errorbar.h:141-142): take the n11 ranges
  (`QCPNumberRange`/`QCPNumbersOnly` as `QCPGraph::setData` does); `QVector` callers keep compiling through the
  range form. Tests: a `std::vector`, a `std::span` and a view per type.

### Task 3: handles and messages

- `QCPPolarArea::angularAxis()`/`radialAxis()` return plain handles (`polar-area.h:65,69`) though
  `QCPPolarAxisAngularOps`/`QCPPolarAxisRadialOps` exist: return the fluent handles, as `QCPAxisRect::xAxis()` does.
- `QCPAxis::grid()` hands out a plain handle (`axis.h:301`): add `QCPGridOps` (the grid's own setters: pens, sub-grid
  visibility, zero-line pen, visibility, layer) and return the fluent handle. `ax->xAxis().grid().setPen(...)` chains.
- Legend title: `QCPLegend::setTitle(text, QCPTextStyle = {})` and `titleElement()`, same behaviour as the axis
  rect's title (row 0 above the items, on the legend's layer, empty text removes it).
- Item ops repeat `setPen` already in `QCPItemOps` (`items/item.h:543` vs the bracket, curve, ellipse, pixmap, rect,
  straightline, text, tracer ops): delete the copies if the base returns the derived handle; if it cannot (return
  type), say so in the report and leave them.
- Misuse messages name the guard (`checkAlive`, the macro's `Q_FUNC_INFO`), not the public method the user called
  (`src/misuse.h:21,31`, `src/handle.h:147-149`): carry the caller with a defaulted `std::source_location` so the
  message names the user's call site function. Test: a dead-handle call's message names the ops method.

### Task 4: drawing details

- Error-bar caps on a log key axis are symmetric in data, lopsided on screen (`docs/limits.md:12-14`): make the cap
  half-width symmetric in pixels; remove the limit line.
- Financial and error-bar legend icons assume a plain fit transform (`plottable-financial.cpp:687-694`, the error-bar
  icon likewise): draw them through the icon transform as the other icons do (milestone 5d).
- Graph scatter setters have no equality guard (`plottable-line.cpp:215-233`), and `setColorValues`
  (`plottable-line.cpp:258`) and bars `moveAbove/Below` (`plottable-bars.cpp:884`) mark before their no-op paths:
  no repaint when nothing changes. Tests: the repaint counter used in `tests/auto/test-repaint`.

### Task 5: annotation parity and stale docs

- Text placed within `shrink` of its target draws no connector (`connector.cpp:394-397`); matplotlib keeps a short
  stub. A target inside the text box draws no connector; matplotlib draws the uncut path. Follow matplotlib 3.11
  (`patches.py` `ConnectionPatch`/`FancyArrowPatch` shrink, `text.py` `_AnnotationBase`) and pin both with tests on
  the built path.
- `docs/limits.md:59-60` says there is no data+pixel-offset position; `DataOffset` exists (`src/coords.h:99`):
  delete the limit. Fix the stale lines of `baseline.md:8` and `multi-axisrect-perf.md:78` named in the triage.
