# NeoQCP 3.0 review fixes: rulings and deferred minors

The review-fixes plan (docs/superpowers/plans/2026-12-03-neoqcp-3-review-fixes.md) ran with one implementer and one reviewer per task, then a whole-branch review and one fix wave (6c1b8c4e..2aef0e7f). This page keeps every decision the controller made and every minor finding left open, copied from the run's ledger.

Final review minors left open: M4 (a shortcut given an axis that does not exist falls back to the default axis; follows the rule that asking is not misuse) and M5 (no guide page mentions the 14 matplotlib shortcuts: docs follow-up).

## Rulings

- Ruling: every task also rebuilds the Python bindings (Coder build-py) and runs python/tests — the plan predates the bindings; Task 6/9/16 change bound shapes — cost if wrong: ~1 min per task.
- Ruling: Coder reuses ~/NeoQCP-3.0 (build = C++ debugoptimized with tests+examples, build-py = bindings) for this branch, synced from the review worktree by absolute path — step 1 is pushed and finished, and the existing trees keep rebuilds incremental — cost if wrong: re-sync step-1 sources if they are needed there again.
- Ruling: C++ suite command is `PATH=$HOME/NeoQCP-3.0/.venv-py/bin:$PATH meson test -C build` on Coder; reference-picture failures there are expected (fonts) and pictures are compared locally by the controller.
- Task 1: implementer DONE_WITH_CONCERNS be282847 (TestItemPosition 51/51, meson 7/7, py 42). Ruling: reference pictures accepted from the Coder suite — baseline there now passes every picture test, so a picture change would have failed it — cost if wrong: a font-masked pixel diff, caught at the final local check.
- Task 4: dispatched to fresh Haiku (agent a3fb575155462f40a), 20:05. Ruling: QCPTheme's public constructor stays and class-mechanics tests keep new QCPTheme — the plan only adds the factory; QObject subclasses keep their ctor — cost if wrong: one more removal later.
- Task 5: Ruling: the mutable component(int) is deleted, not made private — a private overload wins overload resolution for non-const objects and then fails access, breaking every non-const read; library code writes through mComponents (or a private accessor with another name if many sites need bounds checks) — cost if wrong: none for users; the brief's 'private overload' is the plan's means, the spec goal is a read-only public component().
- Task 6: dispatched to fresh Haiku (agent a3def72bd807291be), 20:55. Ruling: port add<QCPGraph>(axis, axis) sites to line() only where data is set at that call; empty-then-filled graphs keep add<> (not removed by the plan) — cost if wrong: a few more demo lines to port in Task 10.
- Task 7: dispatched to fresh Haiku (agent a5484f8914c1dc590), 21:25. Ruling: boxplot quartiles by linear interpolation (numpy/matplotlib default), whiskers to the most extreme sample within 1.5 IQR, NaN dropped; statistics in a pure helper header tested directly — cost if wrong: a different quartile convention, one function to change.
- Task 8: Ruling: tracer follows Task 7's candlestick pattern — QCPTracerOptions forward-declared in layoutelement-axisrect.h, defined in axisrect-shortcuts.h; tracer(graph, key) plus tracer(graph, key, const QCPTracerOptions&) — consistent with candlestick, no include-graph surgery mid-plan — cost if wrong: two overloads instead of one default argument; an include cleanup can fold both later.
- Ruling: addToLegend/removeFromLegend void; already-in/not-in are quiet no-ops, callers ask hasItemWithPlottable — matches the success-bool→void rule — cost if wrong: re-add a bool, ~150 test edits
- Ruling: clear* counts are actions, exempt from nodiscard — count is a by-product — cost: one attribute
- Ruling: growable append/remove* keep bool + nodiscard — "rows changed" is a real answer — cost: later void-ing
- Ruling: renameLane and QCPLayout::remove(element not here) become misuse reports — silent refusal hid caller bugs — cost: a UI passing a duplicate name now reports misuse
- Ruling: ensurePipeline continue kept without reproducer — sibling loops do the same, failure not reproducible offscreen — cost: an untested branch
- Ruling: review Minor 1 (refusal tests lost the "row count unchanged" assert) enters the fix round — ruling 1 required it, so it is a spec gap, not polish — cost: a few lines
- Task 10: dispatched Haiku implementer (task-10-dispatch.md). Ruling: QCPDocumentObject new stays (Qt text handler, not a plot part) — cost: one grep hit
- Task 11: Ruling: existing drawAxisLabel(painter, rect) renamed drawLabelInRect so the new step can take the brief's name — cost: one private rename
- Ruling: review Minor 1 (draw still holds the label-cache hash check and the 4-way origin switch) re-graded to a spec gap — the brief says "draw reads as the phase list" — enters fix round 1 — cost: two small extractions
- Task 13: dispatched Haiku implementer (task-13-dispatch.md). Ruling: GPU paths verified by an xvfb auto-tests run at BASE vs after (offscreen skips QRhi) — cost: ~2 extra suite runs
- Task 14: Ruling: a reversed axis must map bit-exactly as before (keep the old per-direction formulas for reversed ranges, shared only where bit-identical) — a pure refactor must not move pixels; the picture diff proves it does — cost if wrong: a few lines of less-shared code in axis.cpp.
- Task 15: Ruling: getSectionSizes simplify: comment says O(n³), not the brief's O(n²) — the reviewer confirmed the loop caps make it cubic — cost if wrong: one comment word.
- Final: Ruling: I4 errorbar draws a line through the values by default, as matplotlib does (the shortcuts are named after matplotlib and it is the yardstick); the options can turn it off — cost if wrong: one default to flip.
- Final: Ruling: fix wave = I1, I2, I3, I4, I5, I6, M1, M8, plus M6 (ExportViewport under updateLayout's doc, a one-move fix) and the stale box-stats.h fence comment (M7); leave M2, M3, M4, M5 and every other deferred minor — the reviewer triaged them LEAVE; M2-M5 go to the user's list — cost if wrong: one more small round later.
- Final: Ruling: I5 (plot deleted inside a layer draw) — no code change. retire.h PassScope already declares delete-during-pass out of contract, reported by ~QCustomPlot, cheap guards only; the fix wave's ASan reproducer frees memory inside QCPLayer::draw before paintLayers could check, so a guard after the loop proves nothing — cost if wrong: a user deleting the plot from a draw override crashes, as they already would inside the layer draw.

## Deferred minors

- Task 1: minor (deferred): setParentAnchor doc comment in item.cpp still says pass nullptr (no longer compiles) — closed by the final fix wave (M1)
- Task 1: minor (deferred): m4i-inventory.md:141 names the old nullptr call (historical doc)
- Task 1: minor (deferred): dead-anchor misuse message names refusesParentAnchor (Q_FUNC_INFO), not the user's setter
- Task 1: minor (deferred): deadPositionAsParentAnchorIsRefused never seen failing
- Task 1: minor (deferred): QCP::AnchorOffset still holds a raw anchor pointer (internal) — closed by the final fix wave (I3)
- Task 2: minor (deferred): FirstParameterOf fragile (generic lambda, function pointer, std::function) — closed by the final fix wave (I1)
- Task 2: minor (deferred): a positioner taking the handle by reference dangles; handle form untested — MUST FIX before push (lifetime bug, not polish) — closed by the final fix wave (I1)
- Task 2: minor (deferred): creatorAdapter lacks static_assert that the returned type derives from QCPItem
- Task 2: minor (deferred): refused press returns false and falls through to other press handling
- Task 3: minor (deferred): most tests wrap stack layouts as QCPHandle(&layout); add<QCPLaneLayout>() covered by 3 tests
- Task 3: minor (deferred): unusable-plot branch of Construct<QCPLaneLayout> untested
- Task 3: minor (deferred): intervalsTakeTheLayoutHandle does not assert no default layout was created
- Task 3: minor (deferred): migrating.md sentence became a very long line
- Task 4: minor (deferred): create() is a pure alias of light() (brief-mandated)
- Task 4: minor (deferred): no test that create(nullptr) reports misuse (inherited from light)
- Task 5: minor (deferred): setComponentPen overwrites selectedPen (as before); list setters now update() once per entry
- Task 5: minor (deferred): ALL one-component setters (Visible, InLegend, LineStyle, ScatterStyle, new Name/Pen/SelectedPen) ignore an out-of-range index silently instead of reporting misuse — pre-existing, final review to triage — closed by the final fix wave (I6)
- Task 6: minor (deferred): no dead-axis-handle test for line() (only the foreign-rect case) — closed by the final fix wave (M8)
- Task 6: minor (deferred): rect missing its default axis + none passed → misuse says "no key axis given" (construct.h:184), blames the user; old text was accurate
- Task 6: minor (deferred): Python line() does not take keyAxis/valueAxis (step 2)
- Task 7: minor (deferred): options untested (candlestick name/style, boxplot brush/pen/name, hist pen/name, errorbar name, precomputed boxplot minimum); hist test checks bin count only
- Task 7: minor (deferred): no dead-axis-handle test for any shortcut — closed by the final fix wave (M8)
- Task 7: minor (deferred): box-stats.h listed in NEOQCP_MOC_HEADERS without Q_OBJECT
- Task 7: minor (deferred): a negative error silently swaps the bounds
- Task 7: minor (deferred): histOfNoSamplesIsEmpty does not wait for the async histogram before asserting null
- Task 8: minor (deferred): axvline/axhline and axvspan/axhspan bodies copied (style rule: no copied logic) — fold in the final review
- Task 8: minor (deferred): every shortcut test uses the plot's first rect; a shortcut landing in the wrong rect would pass
- Task 8: minor (deferred): no test for a tracer graph on another rect of the same plot; arrow non-default head and axvline axes unchecked
- Task 8: minor (deferred): the two-argument tracer overload has no doc comment
- Task 9: minor (deferred): test-handle dead-legend case asserts only the misuse count, not the row count
- Task 9: minor (deferred): hasItemWithPlottable doc (layoutelement-legend.cpp:1060) still says QCPPlottableLegendItem; rewrite not named in commit message
- Task 9: minor (deferred): docs/snippets/migrating.cpp leftover add<QCPGraph>() setup line
- Task 9: minor (deferred): commit trailer names Claude Haiku 5.5 (the authoring model; kept)
- Task 10: minor (deferred): report's boxplot reason wrong (5-stat overload exists; outliers are the blocker)
- Task 10: minor (deferred): unchecked extra ports: arrow (items.cpp:27, styling.cpp:131), axis-parallel straight lines (interactions.cpp:129, performance.cpp:113)
- Task 10: minor (deferred): guide pages never mention the tracer/rect/axvline/bar shortcuts (one-line pointer, like items.md:70 for annotation())
- Task 11: minor (deferred): drawTickLabels returns the margin AND writes the size via a reference (two output channels; a struct would be one)
- Task 11: minor (deferred): `int margin = 0; margin += qMax(...)` → initialise directly; left/right label save/translate/rotate pair duplicated (pre-existing)
- Task 12: minor (deferred): every NaN row has both coords NaN; a one-NaN row would pin the per-component clamp
- Task 12: minor (deferred): invertSlot(X) passes pixelPosition twice (pixel and coords) — reads oddly; dense nested ternary in invertScreenSlot
- Task 12: minor (deferred): invertScreenSlot's `case ptPlotCoords: break; return nullopt` is dead
- Task 13: minor (deferred): ExportViewport ctor/dtor inserted between updateLayout's doc comment and updateLayout (doc now on the wrong function). — closed by the final fix wave (M6)
- Task 13: minor (deferred): forEachRhiLayer protected not private (reviewer accepts; header template next to protected maps).
- Task 13: minor (deferred): setupPaintBuffers scans "all layers can translate" inline; a bufferCanTranslate sibling would flatten it.
- Task 13: minor (deferred): core-rhi.cpp duplicates the 60-line license banner (project convention, no action).
- Task 13: minor (deferred): paintLayers/resetPaintBuffers/recordReplotTime are protected, not private (like their neighbours).
- Task 13: minor (deferred, pre-existing): if the LAST layer's draw deletes the plot, paintLayers returns true, so mLastTranslation.start() and resetPaintBuffers() run on a dying plot before replot's alive check. — final review I5, ruled out of contract (see the last ruling)
- Task 14: minor (deferred): off-log 200 px placement has no direct test row (only mapMatchesCoordToPixel).
- Task 14: minor (deferred): graph helpers are file-local, not private members (no class state; fine on merit).
- Task 14: minor (deferred): nearestMappedPoint still 62 lines; updateNearest re-checks a < in the segment branch.
- Task 14: minor (deferred): pixelSpan() calls orientation() twice.
- Task 14: minor (deferred): pixelSpan doc (axis.cpp ~1741) and PixelSpan struct comment (axis.h) describe the reversed origin pixel wrongly.
- Task 14: minor (deferred): coordToPixelRoundTrips uses 1e-9 relative tolerance; bit-exactness rests on the picture check.
- Task 15: minor (deferred): lines over 100 columns in colorgradient.cpp kPresetSpecs/stop tables and grid-rhi-layer.cpp appendDrawGroup (wrap by hand).
- Task 15: minor (deferred): appendDrawGroup picks log label and failure string via isGridLines ternaries; caller detects failure through mDrawGroups.size().
- Task 15: minor (deferred): paintLegendIcon dispatches via a nullable function pointer; a style table would be more data-driven.
- Task 15: minor (deferred): polar flushMarkers call sites build markerStyle eagerly (harmless timing change).
