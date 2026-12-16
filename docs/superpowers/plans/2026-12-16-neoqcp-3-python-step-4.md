# Python bindings step 4: own items and plottables

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Python subclass of `QCPItem` or of a plottable base overrides `draw()` and the mouse handlers and joins the plot with `plot.add(obj)`; `brick-breaker`, `asteroids` and `lollipop` run as pure-Python twins that draw the C++ pictures.

**Architecture:** Typesystem declarations first, converters second, `add-function`s last, as in step 2. The draw
context and the item mouse event are object types with no constructor, invalidated after the call. `plot.add` is an
`add-function` on `QCustomPlot` over the existing `add(std::unique_ptr<T>)`. No C++ library change.

**Tech Stack:** Shiboken6 6.12.0 typesystem `python/NeoQCPBindings/typesystem.xml`, glue headers
`python/NeoQCPBindings/glue*.h`, pytest in `python/tests`, the twins in `examples/user-code`.

**Spec:** `docs/superpowers/specs/2026-12-16-neoqcp-3-python-step-4-design.md`. Parent:
`docs/superpowers/specs/2026-12-03-neoqcp-3-python-bindings-design.md`. Code survey with file:line evidence (copy it
into the plan workspace at setup): `/tmp/claude-6516/-home-jeandet-Documents-prog-SciQLopPlots/4c7a1091-8652-4436-a2b1-3b6775c6f7cc/scratchpad/step4-recon.md`.

## Global Constraints

- PySide6, shiboken6 and shiboken6_generator pinned to exactly 6.12.0.
- Class and method names as in C++. No Python-only API: `plot.add(obj)` binds `QCustomPlot::add(std::unique_ptr<T>)`;
  `QCPGraphPlottable1D` is the binding's name for `QCPPlottable1D<QCPGraphData>`; `QCP.PixelLength(n)` and the
  `QCPTextStyle` keywords mirror C++ aggregate initialisation.
- No C++ library change (`src/` untouched). Binding-side code lives in `python/NeoQCPBindings`.
- Anti-goal: no Python program crashes the interpreter. Misuse gives a Python exception or a `NeoQCP.MisuseWarning`,
  never a segfault and never a `qFatal` abort.
- Ownership: a Python-made object adopted by C++ must not keep an owner link to its plot (released ownership is a
  self-reference, a cycle, and the plot never dies). The rule follows the wrapper's state, not a type list.
- Builds and tests on the Coder workspace `neoqcp` (`~/NeoQCP-3.0`, trees `build` = C++, `build-py` = bindings,
  venv `.venv-py`), one build or test at a time, in the foreground, timeout 600000. rsync `-rlpc` with an ABSOLUTE
  source path. Every Coder call starts with `. ~/.config/lpp-coder/env` and ends with `< /dev/null` when run from a
  script. Never stop or delete the workspace; never touch `~/proj`. Never `meson setup`/`--reconfigure` yourself (a
  reconfigure ninja triggers on its own is fine). A stale generated wrapper: delete that one `*_wrapper.cpp` and build
  twice.
- Shiboken drops every method whose signature uses a type with no type entry, silently: read the generator's
  "does not have a type entry" warnings as missing API.
- Test first, and watch it fail. Explicit pathspecs on commit; never commit `.superpowers`, `qt.ini`, `images/`,
  `plot.png`, `x/`, `subprojects/*`, `opencode.json`, `*.orig`, `dist/`. Never run clang-format. `[[nodiscard]]` on
  queries, no `(void)` casts. Never open `.png` files. Use `command cat`, not `cat`.
- Docs in plain, short sentences.

Test command (Coder), from outside the source tree:
`cd /tmp && PYTHONPATH=$HOME/NeoQCP-3.0/build-py/python QT_QPA_PLATFORM=offscreen $HOME/NeoQCP-3.0/.venv-py/bin/python -m pytest $HOME/NeoQCP-3.0/python/tests -q -rs`
Baseline before this plan: 955 passed, 8 skipped, 1 xfailed.
Picture check (C++ examples next to the bindings): build the targets in `build`
(`meson compile -C build user-code-<name>`) and set `NEOQCP_CPP_BUILD=$HOME/NeoQCP-3.0/build` for the test run.

## Review Focus

1. `plot.add(obj)` given an object that already belongs to a plot (a built-in part from `plot.addLine()`, or the
   same Python object twice, or one added to another plot): `MisuseWarning` and `None`, the object stays valid and
   owned where it was. C++ `add` destroys what it refuses, so the glue must refuse before handing it over.
2. A Python `draw()` that raises, or calls `self.update()` (a setter inside draw is misuse in C++): no crash, the
   exception reaches `sys.unraisablehook`, the other objects still paint, and the next replot calls `draw()` again.
3. A plot deleted while a Python item is in it, then the Python item used: `RuntimeError` (wrapper invalidated),
   never a dangling call. And the reverse: the last Python reference to an added item dropped: the item lives on
   in the plot and still draws.
4. A context, a `QCPMouseEvent` or a `QPainter` from `painter()` kept past the call and used later: `RuntimeError`.
5. Wrong arguments to the draw context (a position of the wrong type, a ragged point array, NaN coordinates, an
   empty list): a Python `TypeError`/`ValueError` or a `MisuseWarning`, never a crash, and the recording so far stays
   usable.

---

### Task 1: The small types a draw needs

**Files:** `typesystem.xml`, glue as needed, `python/tests/test_draw_types.py` (new), `python/tests/test_opaque_types.py`.

**Interfaces — produces:**
- `QCP.PixelLength(value: float)`; `QCP.PixelLength(5).value == 5.0` (field name as in C++).
- `QCPTextStyle(font=, color=, pen=, brush=, alignment=, textFlags=, rotationDegrees=, padding=, mathText=)`, every
  keyword optional, defaults as in C++ (`alignment = AlignLeft|AlignTop`, `textFlags = AlignLeft`); fields read and
  write as attributes.
- `QCPGraphData(key, value)` value type with `key`, `value`.
- `QCPDataRange(begin, end)` and `QCPDataSelection` value types with their public C++ members (`contains(int)`,
  `dataPointCount()`, `dataRangeCount()`, `dataRange(i)`, `addDataRange(...)`, `isEmpty()`, equality). The members
  step 2 removed because the type was opaque (`selection()`, `setSelection()` and the others the survey lists in §5)
  are restored; `test_opaque_types.py` drops what is no longer opaque.
- `QCPKeyWindow` value type with its fields; `QCPTransform` value type with `map(QCP.Data) -> QCP.Pixels`,
  `map(keys, values) -> numpy (n, 2)` (the span overloads, numpy in and out), `inverse(QPointF) -> QCP.Data`,
  `polarFraction`, `polarValue`, `isTranslationOf(other) -> (bool, QPointF)`, `keyIsVertical`, `valid`, `kind`,
  equality, and the static `fitted(box, rect)` and `polar(angular, radial)`. `custom(...)` waits for step 4b
  (it takes a `QCPCustomMapping`): remove it with a comment naming step 4b.

- [ ] Step 1: tests in `test_draw_types.py`: construction, defaults, attribute round-trips, equality, and for
  `QCPDataSelection` `contains` on a selection made by a click-free route (`setSelection` on a graph, read back).
  `QCPTransform`: get one from a bound route (a fitted transform of a known box and rect) and check `map` and
  `inverse` round-trip on three points, and `map(keys, values)` against the per-point `map`.
- [ ] Step 2: run: they fail (types missing or not constructible).
- [ ] Step 3: bind. Shiboken warnings "does not have a type entry" for any of these types must be gone from the build
  log; list the count before and after in the report.
- [ ] Step 4: full suite: baseline plus the new tests, nothing else changes except `test_opaque_types.py`.
- [ ] Step 5: commit `feat(python): the value types a draw needs (PixelLength, text style keywords, graph data, data selection, transform, key window)`.

### Task 2: Python items: draw, mouse, plot.add

**Files:** `typesystem.xml`, glue, `python/tests/test_python_items.py` (new), `docs/plans/neoqcp-3/python-step2-coverage.md` (row 30).

**Interfaces — produces:**
- `class MyItem(QCPItem)` with a working `super().__init__()`; `draw(self, context)` and
  `drawLegendIcon(self, context)` overridable; the four `mousePressEvent`/`mouseMoveEvent`/`mouseReleaseEvent`/
  `mouseDoubleClickEvent(self, event: QCPMouseEvent)` overridable. The `QMouseEvent` forms stay final.
- `QCPMouseEvent`: object type, no constructor, `pixels()`, `lastPixels()`, `moved()`, `data()`, `lastData()`,
  `part()`, `button()`, `buttons()`, `modifiers()`, `accept()`, `ignore()`, `isAccepted()`, `details()`; invalid
  after the call.
- `QCPDrawContext` as an object type with no Python constructor, invalid after the call (`invalidate-after-use` on
  `draw`'s and `drawLegendIcon`'s context argument, as the typesystem already does for `QMouseEvent*` in
  `QCPLayerable`), with only `rect(QRectF, pen, brush)` bound here; Task 3 binds the rest.
- `QCustomPlot.add(obj) -> obj | None` for a `QCPItem` or a `QCPPlottable` made in Python. The glue checks first that
  Python owns the object (never handed over, never parented): otherwise `MisuseWarning` and `None` without calling C++.
  Then it releases Python's ownership and calls `add(std::unique_ptr<T>)`. On a refusal C++ deletes the object: the
  wrapper is invalidated, and the result is `None`. The adopted wrapper keeps no owner link to the plot.

- [ ] Step 1: tests: a Python item draws (pixel check), `update()` after a state change redraws, `dataRect()` reflects
  the recording; a synthetic press-move-release through `QTest` on the item's pixels calls the overrides with the
  right `data()`; Review Focus 1, 2, 3 and 4 (a kept event and a kept context) each get a test; `removeItem(obj)` then using `obj` raises
  `RuntimeError`; the plot is freed when the user drops it (a weakref to the plot dies) with an added Python item.
- [ ] Step 2: run: they fail.
- [ ] Step 3: bind.
- [ ] Step 4: port `draggable_cursor` (coverage row 30) and mark the row ported.
- [ ] Step 5: full suite green; commit `feat(python): Python items with draw and mouse overrides, plot.add`.

### Task 3: The draw context, whole

**Files:** `typesystem.xml`, `python/NeoQCPBindings/glue-draw.h` (new, included like the other glue headers),
`python/tests/test_draw_context.py` (new).

**Interfaces — consumes:** Task 1's types; Task 2's Python item, `plot.add` and the `QCPDrawContext` object type;
`positionFromPython(PyObject*, QCP::Position&)` in `glue-positions.h`.
**Produces:** every public member of
`src/painting/draw-context.h` except `drawList()`, `takeDrawList()`, `frame()` (library internals: a comment says so):
- Position arguments accept any bound position type (`QCP.Data`, `QCP.AxisRatio`, `QCP.Pixels`, ...); a wrong type
  is a `TypeError` naming the argument.
- `polyline(points, pen)`, `polyline(points, colors, pen)`, `markers(points, style)`, `markers(points, colors,
  style)`, `fillBetween(upper, lower, brush)`, `errorBars(...)` (both forms): points are an (n, 2) float array or a
  sequence of `QPointF`; colors an (n,) uint32 array of `QRgb` or a sequence of `QColor`. Copied into the
  `std::shared_ptr<const std::vector<...>>` the C++ takes. A ragged array or wrong length is a `ValueError`.
- `polyline(positions, pen)` and `polygon(positions, pen, brush)` take a sequence of positions (the `span` and
  `initializer_list` forms); `polygon(QPolygonF, pen, brush)` stays.
- `circle(pos, radius: float | QCP.PixelLength, pen, brush)` and `roundedRect(a, b, QCP.PixelLength, pen, brush)`.
- `text` (three forms), `path`, `image`, `line`, `rect` (both forms), `ellipse`, `setDataIndex`, `setPart`,
  `recordEveryFrame`, `noteTransformDependency`, `transform()`, `clip()`, `theme()`, `keyWindow()`, `exporting()`.
- `painter(callable)`: the callable gets `(painter: QPainter, transform: QCPTransform)`; the `QPainter` is invalid
  after the call (a kept one raises `RuntimeError`). An exception in the callable reaches `sys.unraisablehook`.

Tests drive the context through a minimal Python item from Task 2.
Ruling to make and ledger: if a member cannot be bound as specified, say which and why; never drop one silently.

- [ ] Step 1: tests: for each member, a Python item whose `draw` calls it, then `plot.replot()` and a `savePng` to a
  temporary file succeed, and for the drawing members the picture is not blank where the command drew (read pixels
  with `QImage.pixelColor` at a point inside the shape, against the background). Wrong arguments per Review Focus 5.
- [ ] Step 2: run: they fail.
- [ ] Step 3: bind.
- [ ] Step 4: full suite green.
- [ ] Step 5: commit `feat(python): the draw context, whole`.

### Task 4: Python plottables and QCPGraphPlottable1D

**Files:** `typesystem.xml`, glue, `python/tests/test_python_plottables.py` (new).

**Interfaces — consumes:** Task 2's `plot.add`; Task 1's `QCPGraphData`, `QCPDataSelection`.
**Produces:**
- `QCPPlottable` subclasses whose `draw`/`drawLegendIcon` overrides are called (today a no-op stub).
- `QCPGraphPlottable1D`: Python name of `QCPPlottable1D<QCPGraphData>`, subclassable; constructors `()` and
  `(keys, values)` (numpy or sequences, through the existing adapters in `glue-columns.h`/`glue-buffers.h`, same
  refusals as `rect.line(x, y)`); `dataCount()`, `at(i) -> QCPGraphData`, plus the pen/brush/selection members of the
  plottable base. Try `<typedef-type>` first; a binding-side subclass in glue only if Shiboken refuses (Ruling line).

- [ ] Step 1: tests: a subclass draws one disc per point (pixel check at two data points), its legend icon comes from
  `drawLegendIcon`, autoscale fits the drawn data, a click on one disc selects that one index
  (`selection().contains(i)`), wrong `(keys, values)` refused like `rect.line`.
- [ ] Step 2: run: they fail.
- [ ] Step 3: bind.
- [ ] Step 4: full suite green; commit `feat(python): Python plottables and QCPGraphPlottable1D`.

### Task 5: The three twins, CI and docs

**Files:** `examples/user-code/{brick-breaker/brick_breaker.py,asteroids/asteroids.py,lollipop/lollipop.py}` (rewritten),
`python/tests/test_pictures.py` (`TWINS`), `.github/workflows/python-wheels.yml` (`TWIN_TARGETS`), `docs/python.md`.

- [ ] Step 1: add the three names to `TWINS` and the three `user-code-*` targets to `TWIN_TARGETS`; run the picture
  test with `NEOQCP_CPP_BUILD` set: the three fail (the sketches are scripts, not `make()`).
- [ ] Step 2: rewrite each twin as `make() -> QCustomPlot` plus an `if __name__ == "__main__"` block handling `--png`
  as `shared_x.py` does, following its C++ program line by line, not the old sketch: the brick-breaker first frame
  has the ball (C++ calls `setCentre` before the loop); lollipop does not call `rescaleAxes()`; `QCPTextStyle` takes
  keywords; bricks leave with `plot.removeItem(brick)`. The game loop (timer, keys) lives in `__main__` only, so the
  picture is the first frame, as in C++.
- [ ] Step 3: picture tests pass with `NEOQCP_CPP_BUILD` set; full suite green.
- [ ] Step 4: `docs/python.md`: a section "Your own items and plottables": subclass, `draw(context)`, `plot.add(obj)`,
  `plot.removeItem(obj)`, the context and the event live only during the call, keys come from the plot's signals,
  an exception in `draw` is reported, not raised. Update the "Not yet in Python" section.
- [ ] Step 5: commit `feat(python): brick-breaker, asteroids and lollipop as Python twins; docs`.
