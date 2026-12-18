# Python bindings: the last "Not yet in Python" gaps

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Python gets `QCustomPlot.take`, `selectTest` details, `QCustomPlot.plottableAt`,
`QCPDrawable.drawnDataRange` and the `system()` getters of `QCPItemPosition` and `QCPPlottable`, with C++ names and
arguments.

**Architecture:** Typesystem entries in `python/NeoQCPBindings/typesystem.xml` plus small glue helpers. Out-arguments
come back as tuples (PySide's rule). No C++ library change.

**Tech Stack:** Shiboken6 6.12.0, glue headers `python/NeoQCPBindings/glue*.h`, pytest in `python/tests`.

**Spec:** `docs/superpowers/specs/2026-12-18-neoqcp-3-python-last-gaps-design.md`.

## Global Constraints

- PySide6, shiboken6 and shiboken6_generator pinned to exactly 6.12.0.
- Class and method names as in C++. No Python-only API.
- No C++ library change (`src/` untouched). Binding-side code lives in `python/NeoQCPBindings`.
- Anti-goal: no Python program crashes the interpreter. Misuse gives a Python exception, a `NeoQCP.MisuseWarning`
  or a `sys.unraisablehook` report, never a segfault and never a `qFatal` abort.
- Errors in a Python override go through `OverrideErrorReporter` (glue.h); C++ gets -1 from a failing `selectTest`.
- Ownership: an object C++ owns keeps no owner link to its plot from Python (the step-2 cycle lesson); an object
  handed back to Python keeps no link to its old plot.
- Shiboken silently drops a method whose signature has a type with no type entry: count the generator's "does not
  have a type entry" warnings before and after each typesystem change.
- Builds and tests on the Coder workspace `neoqcp` (`~/NeoQCP-3.0`, trees `build` = C++, `build-py` = bindings,
  venv `.venv-py`), one build or test at a time, in the foreground, timeout 600000. rsync `-rlpc` with an ABSOLUTE
  source path. Every Coder call starts with `. ~/.config/lpp-coder/env` and ends with `< /dev/null` when run from a
  script. Never stop or delete the workspace; never touch `~/proj`. Never `meson setup`/`--reconfigure` yourself. A
  stale generated wrapper: delete that one `*_wrapper.cpp` and build twice.
- Test first, and watch it fail. Explicit pathspecs on commit; never commit `.superpowers`, `qt.ini`, `images/`,
  `plot.png`, `x/`, `subprojects/*`, `opencode.json`, `*.orig`, `dist/`. Never run clang-format. No `(void)` casts.
  Never open `.png` files. Use `command cat`, not `cat`.
- Docs in plain, short sentences.

Test command (Coder), from outside the source tree:
`cd /tmp && PYTHONPATH=$HOME/NeoQCP-3.0/build-py/python QT_QPA_PLATFORM=offscreen $HOME/NeoQCP-3.0/.venv-py/bin/python -m pytest $HOME/NeoQCP-3.0/python/tests -q -rs`
Baseline before this plan (063e0559): 1269 passed, 12 skipped, 1 xfailed.

New tests go in `python/tests/test_last_gaps.py`, with the `qapp` fixture as the other part tests use it.

## Review Focus

1. A taken object outliving its old plot, and the old plot dying while Python holds the taken object: both stay
   usable or raise, and `weakref` shows the old plot freed.
2. A Python `selectTest` override returning a wrong shape (a string, a 3-tuple, a pair whose details is an
   unconvertible object): one unraisable report, C++ gets -1, no crash.
3. `system()` read after the area freed the system (axes removed): the wrapper raises "already deleted", no crash.
4. `take()` given an object that is neither a plottable nor an item (an axis rect, `None`): `TypeError`, plot
   unchanged.
5. `take()` then `add()` back on the same plot: the object is drawn and listed once.

---

### Task 1: `QCPDataBox`, `drawnDataRange()` and the `system()` getters

**Files:**
- Modify: `python/NeoQCPBindings/typesystem.xml` (the `QCPItemPosition` entry near line 952, `QCPDrawable`'s
  `drawnDataRange` removal near line 2119, the `QCPPlottable` entry near line 1917; add a `QCPDataBox` value type
  next to `QCPDataRange` near line 1202), and `python/NeoQCPBindings/bindings.h` if `src/spatial-index.h` is not
  included yet.
- Modify: `docs/python.md` (the "Not yet in Python" section, line 300 on).
- Test: `python/tests/test_last_gaps.py`

**Interfaces:**
- Produces: `NeoQCP.QCPDataBox` (fields `keyLower`, `keyUpper`, `valueLower`, `valueUpper`, read and write);
  `drawable.drawnDataRange() -> QCPDataBox | None`; `position.system()` and `plottable.system()` ->
  `QCPCoordinateSystem | None`, the same wrapper object `axisRect.system(key, value)` returns for that pair.

- [ ] **Step 1: Write the failing tests**

```python
def test_a_line_reports_the_data_box_it_draws(qapp):
    plot = NeoQCP.QCustomPlot()
    line = plot.axisRect().line([0.0, 2.0], [1.0, 5.0])
    box = line.drawnDataRange()
    assert (box.keyLower, box.keyUpper, box.valueLower, box.valueUpper) == (0.0, 2.0, 1.0, 5.0)

def test_an_empty_plottable_has_no_data_box(qapp):
    plot = NeoQCP.QCustomPlot()
    assert plot.axisRect().line([], []).drawnDataRange() is None

def test_an_item_reports_its_data_box(qapp):  # a rect item from (1, 2) to (3, 4) gives (1, 3, 2, 4)

def test_a_plottable_and_a_position_give_their_system(qapp):
    # system() is axisRect.system(xAxis, yAxis) for both, the same wrapper (`is`)

def test_a_system_read_after_its_axes_are_removed_raises(qapp):
    # keep plottable.system(), remove the axis rect's axis: any call on the kept system raises RuntimeError
```

- [ ] **Step 2: Run them on Coder; expect `AttributeError` (no `drawnDataRange`, no `system`).**

- [ ] **Step 3: Bind.** `QCPDataBox` as a `value-type` (an aggregate: the default constructor plus the fields).
  Replace the `drawnDataRange()const` removal with an `add-function` on `QCPDrawable` returning `PyObject*`:
  `None` when the optional is empty, else the converted box. It stays a call, not a Python override point (the
  virtual is implemented in C++ by every item and plottable). `system()` on both classes: an `add-function`
  returning `partPointerToPython<QCPCoordinateSystem>(%CPPSELF->system().get())`, as `QCPAxisRect.system(key,
  value)` does (line 1592).

- [ ] **Step 4: Rebuild on Coder, run `test_last_gaps.py`, then the full suite.** Expected: the new tests pass;
  full suite 1269 + new passed, 12 skipped, 1 xfailed. Warning count not higher than before.

- [ ] **Step 5: Docs.** Remove the `drawnDataRange` and `system()` sentences from "Not yet in Python"; add one example
  line each where `docs/python.md` describes plottables and items.

- [ ] **Step 6: Commit** `typesystem.xml`, `bindings.h` if changed, `test_last_gaps.py`, `docs/python.md`:
  `feat(python): drawnDataRange, QCPDataBox and the system() getters`.

### Task 2: `QCustomPlot.take(obj)`

**Files:**
- Modify: `python/NeoQCPBindings/typesystem.xml` (next to `add(PyObject)` near line 2492),
  `python/NeoQCPBindings/glue.h` (next to `addPythonObject`, line 539).
- Modify: `docs/python.md`.
- Test: `python/tests/test_last_gaps.py`

**Interfaces:**
- Consumes: `addPythonObject(QCustomPlot*, PyObject*)` (glue.h) as the inverse to mirror.
- Produces: `plot.take(obj) -> obj | None`, where `obj` is a `QCPPlottable` or `QCPItem` wrapper.

- [ ] **Step 1: Write the failing tests**

```python
def test_a_taken_line_moves_to_another_plot(qapp):
    a, b = NeoQCP.QCustomPlot(), NeoQCP.QCustomPlot()
    line = a.axisRect().line([0.0, 1.0], [0.0, 1.0])
    assert a.take(line) is line
    assert shiboken6.ownedByPython(line)
    assert a.plottableCount() == 0
    b.add(line)
    assert b.plottableCount() == 1

def test_a_taken_item_outlives_its_old_plot(qapp):
    # take an item, `del` the plot + gc.collect(): a weakref to the plot is dead, the item is valid

def test_a_taken_object_dies_with_its_last_python_reference(qapp):
    # take, connect `destroyed` to a list, `del` + gc.collect(): destroyed fired once

def test_taking_an_object_of_another_plot_is_misuse(qapp):
    # pytest.warns(NeoQCP.MisuseWarning); result None; the other plot still lists it

def test_taking_what_is_not_a_plottable_or_item_raises(qapp):
    # plot.take(plot.axisRect()) and plot.take(None): TypeError, plot unchanged

def test_take_then_add_back_lists_the_object_once(qapp):
```

- [ ] **Step 2: Run them on Coder; expect `AttributeError: ... has no attribute 'take'`.**

- [ ] **Step 3: Implement `PyObject *takePythonObject(QCustomPlot *plot, PyObject *object)` in glue.h and an
  `add-function signature="take(PyObject@object@)" return-type="PyObject*"` calling it.** Convert to
  `QCPPlottable*` or `QCPItem*` (else `TypeError`), call `plot->take(QCPHandle<T>(ptr))`; on an empty result return
  `None` (C++ already reported the misuse). Otherwise release the `unique_ptr` and give the wrapper back to Python
  (`Shiboken::Object::getOwnership`), dropping any keep-alive reference the wrapper holds on the plot.

- [ ] **Step 4: Rebuild, run `test_last_gaps.py`, then the full suite.** Expected: all pass, counts as Task 1 plus
  the new tests.

- [ ] **Step 5: Docs.** Replace the `take()` sentence of "Not yet in Python" with one example of moving a plottable
  between plots.

- [ ] **Step 6: Commit** `glue.h`, `typesystem.xml`, `test_last_gaps.py`, `docs/python.md`:
  `feat(python): QCustomPlot.take gives a plottable or item back to Python`.

### Task 3: `selectTest` details and `plottableAt`

**Files:**
- Modify: `python/NeoQCPBindings/typesystem.xml` (every `selectTest(const QPointF&amp;,bool,QVariant*)const`
  entry: lines 1457, 3268, 3331, 3348, and any class where the generated method exists without an entry),
  `python/NeoQCPBindings/glue.h` (two converters), the `QCustomPlot` entry for `plottableAt`.
- Modify: `python/tests/test_part_returns.py:363-373`, `python/tests/test_python_systems.py:255,491`, `docs/python.md`.
- Test: `python/tests/test_last_gaps.py`

**Interfaces:**
- Produces: `obj.selectTest(pos, onlySelectable) -> (float, details)` with details a `QCPDataSelection`, `int`,
  `dict` or `None`; `plot.plottableAt(pos, onlySelectable=False) -> (QCPPlottable | None, int)`;
  glue `PyObject *detailsToPython(const QVariant&)` and `bool detailsFromPython(PyObject*, QVariant*)`.

- [ ] **Step 1: Write the failing tests**

```python
def test_select_test_on_a_line_gives_the_point_hit(qapp):
    # pixel of point 1 of a 3-point line: distance < 5, details == QCPDataSelection(QCPDataRange(1, 2))

def test_select_test_far_away_gives_minus_one_and_none(qapp):
    # (-1.0, None)

def test_select_test_on_a_span_gives_the_part_number(qapp):
    # click an edge of a vertical span: details is an int (the hit part)

def test_a_python_override_may_return_a_number_or_a_pair(qapp):
    # two QCPItem subclasses: one returns 2.0, one returns (2.0, 7). C++ sees 2.0 for both: plot.itemAt(pos)
    # finds each one when it is alone on a plot. From Python, obj.selectTest(...) gives (2.0, None) and (2.0, 7)

def test_a_wrong_select_test_return_is_reported_once(qapp):
    # returns "x", then (1.0, 2.0, 3.0): one unraisable report each, C++ gets -1, no crash

def test_plottable_at_gives_the_plottable_and_its_data_index(qapp):
    # pixel of point 2: (line, 2); same object (`is`)

def test_plottable_at_on_empty_space_gives_none_and_minus_one(qapp):
```

- [ ] **Step 2: Run them on Coder; expect failures (`selectTest` returns a float, `plottableAt` missing).**

- [ ] **Step 3: Implement.** `detailsToPython`: invalid → `None`; `QCPDataSelection` → a bound copy; an int → `int`;
  a `QVariantMap` → `dict`, converting each value the same way. `detailsFromPython` is the inverse for these types
  and returns false for anything else. On each `selectTest` entry: keep argument 3 removed from Python, make the
  Python call return the tuple (the target code passes a local `QVariant`), and in the override path accept a number
  or a `(number, details)` pair; any other shape, or details `detailsFromPython` refuses, goes to the
  `OverrideErrorReporter` and C++ gets -1. `plottableAt`: remove whatever the generator produced for the C++
  overloads and add `plottableAt(QPointF@pos@, bool@onlySelectable@=false)` returning `PyObject*`: call the
  non-template overload with a local `int dataIndex = -1`, return `(part or None, dataIndex)`.

- [ ] **Step 4: Update the six old calls** (`test_part_returns.py`, `test_python_systems.py`) to unpack the pair;
  keep their assertions on the distance. Drop the assertion that the third argument is refused only if the call
  still refuses it.

- [ ] **Step 5: Rebuild, run `test_last_gaps.py`, then the full suite.** Expected: all pass.

- [ ] **Step 6: Docs.** "Not yet in Python" keeps only the `layerableAt` out-argument and the painter/raw-buffer
  sentence. Add one `selectTest` and one `plottableAt` example where hit testing is described.

- [ ] **Step 7: Commit** `glue.h`, `typesystem.xml`, `test_last_gaps.py`, `test_part_returns.py`,
  `test_python_systems.py`, `docs/python.md`: `feat(python): selectTest details and plottableAt as tuples`.

### Before the push (controller)

The clang `-fsyntax-only` check on the generated wrappers touched, and `tests/cmake/check-sources.py`.
