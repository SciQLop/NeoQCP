# Python bindings step 4b: own geometry, axis titles and ticks

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Python subclass of `QCPCustomMapping`, `QCPCoordinateSystem`, `QCPAxisRect`, `QCPLabelRenderer` or
`QCPAxisTicker` overrides the same virtuals as in C++, and the sheared plot of `docs/snippets/systems.cpp` runs as a
Python twin that draws the C++ picture.

**Architecture:** Typesystem declarations and overridable virtuals, as in step 4. The mapping's batch `map` crosses
as numpy views over the C++ spans; `QCPTransform.custom` builds a `shared_ptr` whose deleter holds the Python object.
Every Python override reports its errors through the step-4 `OverrideErrorReporter` and gives C++ a safe fallback.
No C++ library change.

**Tech Stack:** Shiboken6 6.12.0 typesystem `python/NeoQCPBindings/typesystem.xml`, glue headers
`python/NeoQCPBindings/glue*.h`, pytest in `python/tests`, the C++ doc pictures from `build/docs/snippets/doc-shots`.

**Spec:** `docs/superpowers/specs/2026-12-17-neoqcp-3-python-step-4b-design.md`. Parent:
`docs/superpowers/specs/2026-12-03-neoqcp-3-python-bindings-design.md`. Code survey with file:line evidence (copy it
into the plan workspace at setup): `/tmp/claude-6516/-home-jeandet-Documents-prog-SciQLopPlots/4c7a1091-8652-4436-a2b1-3b6775c6f7cc/scratchpad/step4b-recon.md`.

## Global Constraints

- PySide6, shiboken6 and shiboken6_generator pinned to exactly 6.12.0.
- Class and method names as in C++. No Python-only API. Protected C++ members stay protected: callable from a Python
  subclass, not made public.
- No C++ library change (`src/` untouched). Binding-side code lives in `python/NeoQCPBindings`.
- Anti-goal: no Python program crashes the interpreter. Misuse gives a Python exception, a `NeoQCP.MisuseWarning`
  or a `sys.unraisablehook` report, never a segfault and never a `qFatal` abort.
- Errors in a Python override: reported once through `OverrideErrorReporter` (glue.h), and C++ gets the fallback the
  spec names: mapping → NaN pixels; `inverse` → NaN data; `clipRect` → empty; `contains` → false; ticker → no ticks;
  renderer → nothing drawn, `measure` → `QSize()`.
- Ownership: a Python-made object adopted by C++ keeps no owner link to its plot (the step-2 cycle lesson). A Python
  object called by C++ lives as long as C++ may call it: the mapping through its `shared_ptr` deleter, a default
  renderer through a module-level list kept for the process, a ticker through the existing `setTicker` hold.
- At interpreter exit, a deleter that runs after Python is gone does nothing (`pythonIsGone()`, glue-axes.h).
- Builds and tests on the Coder workspace `neoqcp` (`~/NeoQCP-3.0`, trees `build` = C++, `build-py` = bindings,
  venv `.venv-py`), one build or test at a time, in the foreground, timeout 600000. rsync `-rlpc` with an ABSOLUTE
  source path. Every Coder call starts with `. ~/.config/lpp-coder/env` and ends with `< /dev/null` when run from a
  script. Never stop or delete the workspace; never touch `~/proj`. Never `meson setup`/`--reconfigure` yourself. A
  stale generated wrapper: delete that one `*_wrapper.cpp` and build twice.
- Shiboken drops every method whose signature uses a type with no type entry, silently: read the generator's
  "does not have a type entry" warnings as missing API (count before and after each typesystem change).
- Test first, and watch it fail. Explicit pathspecs on commit; never commit `.superpowers`, `qt.ini`, `images/`,
  `plot.png`, `x/`, `subprojects/*`, `opencode.json`, `*.orig`, `dist/`. Never run clang-format. `[[nodiscard]]` on
  queries, no `(void)` casts. Never open `.png` files. Use `command cat`, not `cat`.
- Docs in plain, short sentences.

Test command (Coder), from outside the source tree:
`cd /tmp && PYTHONPATH=$HOME/NeoQCP-3.0/build-py/python QT_QPA_PLATFORM=offscreen $HOME/NeoQCP-3.0/.venv-py/bin/python -m pytest $HOME/NeoQCP-3.0/python/tests -q -rs`
Baseline before this plan: 1058 passed, 11 skipped, 1 xfailed.
Picture check: `NEOQCP_CPP_BUILD=$HOME/NeoQCP-3.0/build` for the test run; the doc picture comes from
`build/docs/snippets/doc-shots <out-dir> systems_shear` (writes `systems-shear.png`, 600×420 at scale 2).

## Review Focus

1. A Python `map` that rebinds `out` (`out = ...`) instead of writing into it, writes fewer rows, or returns
   something: the plot draws what is in `out` (unwritten rows NaN-filled by the glue before the call, so nothing
   stale is drawn), and no crash.
2. A numpy view from `map`, or a `QPainter` from a renderer's `draw`, kept past the call and used later: never reads
   or writes freed memory; it raises, or holds its own copy.
3. A plot deleted while the Python rect, system or mapping is still referenced from Python: the rect and system
   raise `RuntimeError`; a mapping held only by Python stays usable on its own.
4. A Python renderer installed as the default, axes built, then the default replaced and the Python object's last
   user reference dropped: those axes still draw with it (kept alive), no crash.
5. A ticker hook returning the wrong type (strings for ticks, `None`, a ragged list): one unraisable report, the axis
   draws no ticks for that frame, and the next frame calls the hook again.

---

### Task 1: Python mappings and QCPTransform.custom

**Files:** `typesystem.xml`, `python/NeoQCPBindings/glue-mapping.h` (new, included like the other glue headers),
`python/tests/test_python_mappings.py` (new), `python/tests/test_draw_types.py` (the `custom` absence pin at ~258).

**Interfaces — produces:**
- `class M(QCPCustomMapping)` with `super().__init__()`; overridable
  `map(self, keys: ndarray[float64, (n,)], values: ndarray[float64, (n,)], out: ndarray[float64, (n, 2)]) -> None`
  (both inputs read-only, `out` writable, columns x then y, views over the C++ spans, no copy);
  `map(self, data: ndarray[(n, 2)], out: ndarray[(n, 2)])` for the interleaved overload (default: calls the
  batch one, as C++); `mapPoint(self, data: QCP.Data) -> QCP.Pixels`; `inverse(self, pixel: QPointF) -> QCP.Data`;
  `equivalentTo(self, other: QCPCustomMapping) -> (bool, QPointF)` (the tuple form `isTranslationOf` already uses).
- `QCPTransform.custom(mapping: QCPCustomMapping, revision: int) -> QCPTransform` (static, as C++). The
  `shared_ptr<const QCPCustomMapping>` holds a Python reference, released under the GIL, a no-op after
  `pythonIsGone()`. The same Python mapping passed twice gives two transforms sharing it.
- `QCPTransform.map(keys, values)` on a custom transform calls the Python `map` once per call (not per point).
- Overrides report through `OverrideErrorReporter`; fallback NaN (map: `out` NaN-filled before the call, so a raise
  leaves NaN), `inverse` NaN data, `equivalentTo` false.

- [ ] Step 1: tests in `test_python_mappings.py`: a shear mapping in Python, `QCPTransform.custom(m, 1).map(keys,
  values)` equals the expected numpy result for 5 points and calls `map` exactly once (a counter); `inverse` round
  trip; `mapPoint` default goes through the batch `map`; a raising `map` gives one unraisable report and NaN; Review
  Focus 1 and the input/`out` half of 2 (a kept view used after the call); the transform keeps working after `del m`
  and `gc.collect()`; flip the `test_draw_types.py` pin to assert `QCPTransform.custom` exists.
- [ ] Step 2: run: they fail.
- [ ] Step 3: bind (`QCPCustomMapping` object type with overridable virtuals, the span↔numpy views and their
  call-scoped validity in `glue-mapping.h`, `custom` as an `add-function`). Ruling line if a view cannot be made
  safe without a copy: then copy the inputs, never `out`.
- [ ] Step 4: full suite green; commit `feat(python): Python custom mappings and QCPTransform.custom`.

### Task 2: Python coordinate systems and axis rects

**Files:** `typesystem.xml`, glue as needed, `python/tests/test_python_systems.py` (new).

**Interfaces — consumes:** Task 1's `QCPCustomMapping` and `QCPTransform.custom`.
**Produces:**
- `QCPCoordinateSystem` subclassable: protected constructor `(area: QCPArea, keyAxis: QCPAxisBase, valueAxis:
  QCPAxisBase)`; overridable `transform`, `clipRect`, `clipPath`, `clipsToPath`, `contains`, `iconTransform`,
  `keyWindow`, `kind`, `capabilities`; protected `revision()`, `parametersChanged()`; `area()`, `keyAxis()`,
  `valueAxis()` returning the bound part types (as step 2 returns parts).
- `QCPCartesianSystem(area, key, value)` and `QCPPolarSystem` bound (constructors as C++).
- `QCPAxisRect(plot: QCustomPlot, setupDefaultAxes: bool = True)` constructor restored; `createSystem(self, key,
  value) -> QCPCoordinateSystem` overridable and callable as `super().createSystem(key, value)`; `rect()` reachable.
  A system returned from Python becomes C++-owned (child of the area); `None` or a non-system result is a
  `MisuseWarning` and C++ gets the base class's system.
- `plot.plotLayout().clear()` and `addElement(row, col, rect)` take a Python rect with the ownership rules
  `addElement` already has; the rect keeps no owner link to the plot.

- [ ] Step 1: tests: a Python `ShearRect`/`ShearSystem` pair (Task 1's mapping) in the layout; a graph added with
  `rect.addGraph()` or the bound `add` form draws sheared (pixel check: ink at the sheared position of one data point,
  none at its unsheared one); `parametersChanged()` after a parameter change repaints with the new shear; a raising
  `transform`/`clipRect` is reported once with the fallback; `createSystem` returning `None` → `MisuseWarning`;
  Review Focus 3; a weakref to the plot dies after `del plot` with a Python rect inside (no cycle).
- [ ] Step 2: run: they fail.
- [ ] Step 3: bind. Ruling line for every member that cannot be bound as listed.
- [ ] Step 4: full suite green; commit `feat(python): Python coordinate systems and axis rects`.

### Task 3: Python label renderers

**Files:** `typesystem.xml`, glue as needed, `python/tests/test_python_renderers.py` (new).

**Interfaces — produces:**
- `class R(QCPLabelRenderer)` with `super().__init__()`; overridable `measure(self, font, text) -> QSize`,
  `draw(self, painter: QPainter, rect: QRect, font, color, text, flags) -> None`, `elide(self, font, text, width)
  -> str`. `draw`'s painter is a PySide `QPainter` (the step-4 `QCPPainter` ruling and `drawPainterToPython`),
  invalid after the call.
- `QCPLabelRenderer.setDefaultRenderer(renderer)` and `defaultRenderer()` restored; a Python default goes into a
  module-level list kept for the process.
- `axis.setLabelRenderer(r)` keeps its existing reference; unchanged.

- [ ] Step 1: tests: an axis with a Python renderer whose `draw` fills its rect: ink inside the axis-label rect after
  `replot()`, and `measure` decides the space the label takes (a larger size moves the axis rect's inner edge);
  a raising `draw` is reported once and the rest of the plot paints; the kept-painter half of Review Focus 2;
  Review Focus 4.
- [ ] Step 2: run: they fail.
- [ ] Step 3: bind.
- [ ] Step 4: full suite green; commit `feat(python): Python label renderers`.

### Task 4: Python tickers

**Files:** `typesystem.xml` (only if a hook is not overridable today), `python/tests/test_python_tickers.py` (new).

**Interfaces — produces:**
- `class T(QCPAxisTicker)`: overridable `getTickStep(range) -> float`, `getSubTickCount(step) -> int`,
  `getTickLabel(tick, locale, formatChar, precision) -> str`, `createTickVector(step, range) -> list[float]`,
  `createSubTickVector(count, ticks) -> list[float]`, `createLabelVector(ticks, locale, formatChar, precision) ->
  list[str]`. `generate` is not a Python override point (out-parameters): `access="final"` or equivalent, with a
  comment saying why.
- Fallback for a raising or wrong-typed hook: no ticks for that frame (Review Focus 5).

- [ ] Step 1: tests: `axis.setTicker(T())` with `getTickLabel` returning `f"{tick:g} km"` and `createTickVector`
  returning `[0, 5, 10]`: after `replot()` the axis's tick positions and labels (the bound accessors step 2 exposes;
  Ruling line if none, then a pixel check) are those; a Python `QCPAxisTickerFixed` subclass overriding only
  `getTickLabel` keeps the fixed step; Review Focus 5; `generate` cannot be overridden (a subclass defining it is not
  called).
- [ ] Step 2: run: they fail (or pass where step 2 already works: then say so in the report, keep the test).
- [ ] Step 3: bind what fails.
- [ ] Step 4: full suite green; commit `feat(python): Python tickers`.

### Task 5: The shear twin, the picture test and docs

**Files:** `examples/python/systems_shear.py` (new; or next to the other twins if the picture harness wants
`examples/user-code/<name>/`: Ruling line), `python/tests/pictures.py` (a `doc_picture(name, tmp_path)` helper that
runs `doc-shots`), `python/tests/test_pictures.py`, `.github/workflows/python-wheels.yml` (build `doc-shots` for the
Linux picture job), `docs/python.md`.

**Interfaces — consumes:** Tasks 1 and 2.

- [ ] Step 1: add the picture test for `systems_shear` against `doc_picture("systems_shear")` (600×420, scale 2,
  the existing tolerance); run with `NEOQCP_CPP_BUILD` set: it fails (no twin).
- [ ] Step 2: write the twin as `make() -> QCustomPlot` plus the `--png` `__main__` block, line by line from the
  snippet: `ShearMapping`, `ShearSystem`, `ShearRect`, `plotLayout().clear()`, `addElement(0, 0, rect)`, the two
  graphs with the snippet's data, pens, scatter and step style. The mapping's `map` uses the cartesian
  `QCPTransform(keyAxis, valueAxis).map(keys, values)` then shifts x in numpy.
- [ ] Step 3: a timing test: a plot of 100 000 points on the Python shear system; ten `setRange` + `replot()` cycles
  call the Python `map` at most a few times per cycle (a counter, not wall time) and finish under 5 s on Coder.
- [ ] Step 4: picture test passes; full suite green.
- [ ] Step 5: `docs/python.md`: a section "Your own geometry, axis titles and ticks": the five subclasses, `map`
  writes into `out`, views live only during the call, protected methods via `super()`, errors are reported not
  raised, and one line: Python geometry is for prototyping, the C++ class is the path when speed matters. Update
  "Not yet in Python".
- [ ] Step 6: commit `feat(python): shear twin, picture test and docs for own geometry`.
