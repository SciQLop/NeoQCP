# NeoQCP 3.0 Python bindings, step 2: full coverage and numpy data — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The `NeoQCP` Python package covers the public C++ API: numpy goes in without a copy and stays alive while
any thread reads it, misuse reaches Python as a warning or an exception (never a crash), and every target program
that needs no Python-defined `draw()` has a twin that draws the C++ program's picture.

**Architecture:** shiboken6 typesystem (`python/NeoQCPBindings/typesystem.xml`) plus the hand-written glue header
(`glue.h`, grown into a few focused headers) and a thin Python layer (`python/NeoQCP/__init__.py`). Data enters
through one buffer-protocol adapter that builds the C++ data sources with a guard; the guard's release takes the GIL.
Coverage is driven by the target twins, then measured by porting the user test's programs once.

**Tech Stack:** C++23 (GCC 14 floor), Qt 6.12.0, PySide6/shiboken6 6.12.0, meson-python, numpy, pytest.

**Spec:** `docs/superpowers/specs/2026-12-03-neoqcp-3-python-bindings-design.md` (step 2), plus the "Left for step 2"
list in `docs/plans/neoqcp-3/python-step1-findings.md`.

## Global Constraints

- PySide6, shiboken6 and shiboken6_generator pinned to exactly 6.12.0; the Qt version is PySide6's.
- The extension links NeoQCP statically. One `cp312-abi3` wheel per platform (`py_limited_api = '3.12'`); Python
  `>=3.12, <3.15`.
- Class and method names as in C++ (`QCustomPlot`, `setRange`); a C++ options struct becomes keyword arguments
  (step 1, ruling 6). No global "current figure".
- Anti-goal: no Python program crashes the interpreter. A deleted part, a wrong argument, a refused range, a call
  from the wrong thread: a Python exception or warning, never a segfault, never a `qFatal` abort. Calls must come from the GUI thread; the listed entry points refuse other threads.
- Do not bend the C++ API for the generator where a typesystem declaration or a converter would do. A C++ header
  change must be meaning-neutral, or be a real C++ fix with its own C++ test.
- Threads: Python calls from the GUI thread. Anything that drops a Python reference on a worker thread takes the GIL.
- Wheels stay CI artifacts: nothing goes to PyPI or TestPyPI.
- Picture check: a twin's picture equals its C++ program's within `tests/auto/reference-image.h`'s default
  `Tolerance` (at most 20 pixels differ by more than 32 in a channel), Linux only; macOS and Windows run the twins
  without comparing.
- Builds and tests on the Coder workspace `neoqcp` (`~/NeoQCP-3.0`, trees `build` = C++, `build-py` = bindings,
  venv `.venv-py`), one build at a time, rsync with an absolute source path. Never `meson setup`/`--reconfigure`
  locally. Test first; explicit pathspecs; `[[nodiscard]]` on queries; no `(void)` casts; never run clang-format.
- Before any push: clang `-fsyntax-only` over the touched translation units and `python3 tests/cmake/check-sources.py`.

## Review Focus

1. **A numpy array the user mutates or drops right after the call.** Dropping it must not free memory a resampler
   still reads (the guard keeps it); mutating it in place is the user's own data and may show on the next replot,
   but must not crash. Test in Task 5.
2. **A non-contiguous, reversed or strided array, and dtypes other than float64** (`a[::-1]`, `a[:, 1]`, `int32`,
   `float32`, `bool`, `datetime64`). Each either plots the right numbers or raises `TypeError`/`ValueError`, never
   reads garbage. Test in Task 5.
3. **The last Python reference to a data guard dropped while the interpreter is finalizing** (a plot alive at exit).
   No crash at `Py_Finalize`. Test in Task 5.
4. **A misuse warning turned into an error by the user** (`warnings.simplefilter("error")`): the call raises the
   warning goes to `sys.unraisablehook`, the call is refused, and no error stays set for later code. Test in Task 4.
5. **A Qt signal emitted with a part argument after the part was removed** (a slot holding the Python object):
   reading it raises `RuntimeError`, never a crash. Test in Task 3.

---

### Task 1: Build and CI leftovers

**Files:**
- Modify: `python/NeoQCPBindings/meson.build`, `python/NeoQCPBindings/helper_scripts/shiboken-gen.py`,
  `python/NeoQCPBindings/helper_scripts/shiboken-helper.py`, `.github/workflows/python-wheels.yml`, `pyproject.toml`
- Test: `python/tests/test_import.py`, `python/tests/test_shiboken_gen.py`

**Interfaces:**
- Produces: the generator reruns when any NeoQCP public header changes; the wheel workflow triggers on
  `examples/user-code/**` (later tasks add twins there).

- [ ] **Step 1: Write the failing tests**

```python
# test_import.py
@pytest.mark.parametrize("name", ["QCustomPlot", "QCPAxisRect", "QCPAxis", "QCPGraph", "QCP"])
def test_public_names_are_exported(name):
    assert hasattr(NeoQCP, name)

def test_saved_png_is_not_blank(qapp, tmp_path):
    plot = NeoQCP.QCustomPlot(); plot.resize(200, 150)
    plot.axisRect().line([0, 1, 2], [0, 1, 0])
    path = tmp_path / "p.png"
    assert plot.savePng(str(path), 200, 150)
    image = QImage(str(path))
    assert len({image.pixel(x, y) for x in range(0, 200, 7) for y in range(0, 150, 7)}) > 2

# test_shiboken_gen.py
def test_flags_found_by_exact_target_name(): ...   # intro-targets.json with "NeoQCP" and "NeoQCPBindings":
                                                    # the lookup returns the exact match, not the first prefix
```

- [ ] **Step 2: Run them.** `pytest python/tests/test_import.py python/tests/test_shiboken_gen.py -v` on Coder.
  Expected: the exact-name test FAILs (prefix match); the others may already pass (they were untested, not broken).
- [ ] **Step 3: Implement.**
  - `shiboken-gen.py`: match the target by exact name.
  - `NeoQCPBindings/meson.build`: `depend_files` lists every header `bindings.h` pulls in (the `src/` public header
    list the library build already has, not a hand-made copy).
  - `shiboken-helper.py`: drop unused imports.
  - `pyproject.toml`: macOS deployment target 13.3.
  - Wheel workflow: Linux tests run against PySide6's Qt (no aqt Qt on `LD_LIBRARY_PATH`); paths trigger on
    `examples/user-code/**`.
- [ ] **Step 4: Verify.** Touch `src/axis/axis.h` on Coder, run `ninja -C build-py`: the generator reruns. Full
  `pytest python/tests` green.
- [ ] **Step 5: Commit** `build(python): generator follows the headers; exact target lookup; macOS 13.3`.

### Task 2: The bound surface is the public API

**Files:**
- Modify: `python/NeoQCPBindings/typesystem.xml`, `src/layer.h` (only if a `Q_PROPERTY` WRITE names a private
  setter: point it at the public one, a meaning-neutral change)
- Test: `python/tests/test_surface.py` (create)

**Interfaces:**
- Produces: no protected member, `*Raw` getter or public part constructor is reachable from Python. Parts are made
  by the plot's factories only (later tasks bind those factories).

- [ ] **Step 1: Write the failing test** `test_surface.py`:

```python
RAW = re.compile(r"Raw$")
def bound_names(cls): return {n for n in dir(cls) if not n.startswith("__")}

@pytest.mark.parametrize("cls", [NeoQCP.QCustomPlot, NeoQCP.QCPAxisRect, NeoQCP.QCPAxis,
                                 NeoQCP.QCPGraph, NeoQCP.QCPLayer])
def test_no_raw_getters_or_protected_fields(cls):
    names = bound_names(cls)
    assert not {n for n in names if RAW.search(n)}
    assert not {n for n in names if re.match(r"m[A-Z]", n)}

@pytest.mark.parametrize("make", [lambda p: NeoQCP.QCPAxisRect(p), lambda p: NeoQCP.QCPLayer(p, "x"),
                                  lambda p: NeoQCP.QCPAxis(p.axisRect(), NeoQCP.QCPAxis.atLeft),
                                  lambda p: NeoQCP.QCPGraph()])
def test_parts_have_no_python_constructor(qapp, make):
    with pytest.raises(TypeError):
        make(NeoQCP.QCustomPlot())

def test_graph_signature_names_no_unknown_type():
    inspect.signature(NeoQCP.QCPGraph.__init__)   # NameError today (QCPDataSelection)

def test_true_property_setters_are_public(): ...  # under `from __feature__ import true_property`,
                                                  # setting layer.visible works and no private setter is named
```

- [ ] **Step 2: Run.** Expected FAIL on each.
- [ ] **Step 3: Implement** in the typesystem: remove protected members class by class (`<modify-function ...
  remove="all"/>` / `<modify-field ... remove="all"/>`, or the generator option that skips protected members if it
  covers all of them), `<modify-function signature="QCPAxisRect(...)" remove="all"/>` on part constructors, drop the
  `QCPHandle` instantiations no function returns, bind `QList<int>` for `legendComponents` (or keep it removed with a
  comment saying why it is safe to leave). List every removal in the findings file.
- [ ] **Step 4: Verify.** `pytest python/tests` green.
- [ ] **Step 5: Commit** `feat(python): the bound surface is the public API`.

### Task 3: Part returns are objects, everywhere

**Files:**
- Modify: `python/NeoQCPBindings/glue.h` (split into `glue-ownership.h` if it passes ~150 lines),
  `typesystem.xml`
- Test: `python/tests/test_handles.py`, `python/tests/test_lifetime.py`

**Interfaces:**
- Consumes: `neoqcpOwnedToPython(type, part, owner)` from step 1.
- Produces: every bound function that returns a part handle (`QCPHandle<T>`, `qcp::HandleFor<T>`) or a part pointer
  returns the Python object with the step-1 ownership (keeps its plot alive, invalid after C++ frees it). Later tasks
  rely on it and add no per-function `add-function` for returns.

- [ ] **Step 1: Write the failing tests.**

```python
def test_generic_handle_return_keeps_plot_alive(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    graph = rect.line([0, 1], [0, 1])
    assert graph.keyAxis() is not None        # a handle return not covered by an add-function today
    gc.collect(); assert graph.keyAxis().range().upper >= 1

def test_signal_part_argument_after_removal_raises(qapp):   # Review Focus 5
    ...  # connect plot.plottableClick to a slot that stores the graph; remove the graph; run deferred deletes;
         # stored.name() raises RuntimeError

def test_destroyed_hook_finds_every_wrapper_at_an_address(qapp): ...   # leftover: two wrappers, one address
def test_watch_mark_is_not_a_dynamic_property(qapp):
    plot = NeoQCP.QCustomPlot(); plot.axisRect()
    assert b"neoqcpWatched" not in plot.axisRect().dynamicPropertyNames()
```

- [ ] **Step 2: Run.** Expected FAIL.
- [ ] **Step 3: Implement** one native→target conversion per bound part type for its handle (a `<conversion-rule>`
  on the instantiated handle types, or a template helper the typesystem names), going through
  `neoqcpOwnedToPython` with the part's plot as the owner. If shiboken cannot express it generically, the fallback
  is a generated `add-function` per returning method, written by a small script that reads the typesystem, never
  by hand. Record which one in the findings file. Replace the `neoqcpWatched` property with a set keyed by object
  in the glue; walk all wrappers at an address in the destroyed hook. Fix the reason in `__init__.py`'s
  `sys.modules` comment, or remove the alias if shiboken's signature lookup does not need it (test both).
- [ ] **Step 4: Verify.** `pytest python/tests` green, including step 1's lifetime tests.
- [ ] **Step 5: Commit** `feat(python): every part return is the owned Python object`.

### Task 4: Misuse reaches Python

**Files:**
- Create: `python/NeoQCPBindings/glue-misuse.h`, `python/tests/test_misuse.py`
- Modify: `typesystem.xml` (module init installs the handler), `python/NeoQCP/__init__.py` (exports
  `MisuseWarning`), `src/core.cpp` and the data setters (thread checks, below)
- Test: `python/tests/test_misuse.py`; a C++ test in `tests/auto/test-misuse` for the thread checks

**Interfaces:**
- Produces: `NeoQCP.MisuseWarning(UserWarning)`. Every `qcp::reportMisuse` while the module is loaded becomes
  `warnings.warn(text, MisuseWarning)` naming the call; under a filter set to "error" the bound call raises it.
  Wheels and dev builds behave the same (the handler replaces the debug-build abort).

- [ ] **Step 1: Write the failing tests.** Port the user test's 11 misuse programs to pytest, one test each, from
  `~/Documents/prog/NeoQCP-usertest/work/r3_*.cpp` and their verdicts in `docs/plans/neoqcp-3/user-test-findings.md`
  (delete from a slot, empty data, huge and tiny values, log axis with negatives, NaN/Inf, one point, remove twice,
  resize to 0×0, the same object in two plots, a thousand plots, use after the plot is gone). Each states which it
  expects: `pytest.warns(NeoQCP.MisuseWarning)`, `pytest.raises(RuntimeError)`, or neither. Add:

```python
def test_misuse_as_error_raises_and_refuses(qapp):          # Review Focus 4
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    before = axis.range()
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        with pytest.raises(NeoQCP.MisuseWarning):
            axis.setRange(NeoQCP.QCPRange(5, float("nan")))
    assert (axis.range().lower, axis.range().upper) == (before.lower, before.upper)

def test_call_from_another_thread_warns_not_crashes(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    errors = []
    t = threading.Thread(target=lambda: errors.append(_catch(lambda: rect.line([0, 1], [0, 1]))))
    t.start(); t.join()
    assert isinstance(errors[0], NeoQCP.MisuseWarning)   # recorded as a warning in that thread
```

- [ ] **Step 2: Run** against a `debugoptimized` build. Expected: FAIL (dev builds abort; no warning class).
- [ ] **Step 3: Implement.** The handler takes the GIL (`PyGILState_Ensure`), calls `PyErr_WarnEx` with the class,
  and leaves the error set if the filter turned it into one (shiboken checks `PyErr_Occurred()` after the call).
  C++ side: `QCP_CHECK` that the caller is on the plot's thread in `QCustomPlot::replot`, the data setters and the
  `QCPAxisRect` shortcuts, refusing the call; one C++ test row per entry point in `test-misuse`.
- [ ] **Step 4: Verify.** `pytest python/tests` and the C++ auto-tests green.
- [ ] **Step 5: Commit** `feat(python): misuse is a MisuseWarning; wrong-thread calls are refused`.

### Task 5: numpy in without a copy

**Files:**
- Create: `python/NeoQCPBindings/glue-buffers.h`, `python/tests/test_numpy_data.py`
- Modify: `typesystem.xml` (`line()`, `QCPGraph.setData`, `QCPGraph.addData` if bound, `QCPLine.setColorValues`)

**Interfaces:**
- Produces, for later tasks:
  - `neoqcpColumn(PyObject*, const char* name) -> std::optional<NeoqcpColumn>`: reads one 1-D array-like. A
    C-contiguous buffer of float64, float32, int64, int32, int16, int8, uint* is viewed where it lies; anything else
    that iterates as numbers is copied once into a `std::vector<double>`; `bytes`, `str`, `bool` dtype and
    `datetime64` raise `TypeError`; ndim ≠ 1 raises `ValueError`.
  - `NeoqcpColumn` holds a `std::shared_ptr<const void>` guard whose deleter takes the GIL (`PyGILState_Ensure`)
    and releases the `Py_buffer`, and skips the release if `!Py_IsInitialized()` (Review Focus 3).
  - `neoqcpMultiSource(keys, columns) -> std::shared_ptr<QCPMultiDataSource>`: dispatches on the two dtypes and
    builds `QCPSoAMultiDataSource<std::span<const K>, std::span<const V>>(keys, columns, guard)`.
  - Python: `rect.line(keys, values, **options)` and `graph.setData(keys, values)` where `values` may be 2-D
    (`(n, k)`: one component per column, as C++'s columns form).

- [ ] **Step 1: Write the failing tests** (`test_numpy_data.py`):

```python
def test_float64_is_not_copied(qapp):
    keys = np.arange(1000.0); values = np.sin(keys)
    rc = sys.getrefcount(values)
    rect = NeoQCP.QCustomPlot().axisRect(); rect.line(keys, values)
    assert sys.getrefcount(values) == rc + 1               # the guard holds it

@pytest.mark.parametrize("dtype", ["float32", "int64", "int32", "uint8"])
def test_other_numeric_dtypes_plot_their_values(qapp, dtype): ...   # graph's value range equals values' min/max

@pytest.mark.parametrize("values", [np.arange(10.0)[::-1], np.arange(20.0).reshape(10, 2)[:, 1]])
def test_strided_arrays_plot_the_right_numbers(qapp, values): ...    # Review Focus 2

@pytest.mark.parametrize("bad, error", [(b"abc", TypeError), (np.array([True, False]), TypeError),
                                        (np.array(["2020-01-01"], dtype="datetime64[s]"), TypeError),
                                        (np.ones((2, 2, 2)), ValueError)])
def test_refused_inputs(qapp, bad, error): ...

def test_dropping_the_array_while_a_worker_reads_it(qapp):   # Review Focus 1
    ...  # 2e6 points, setData, del arrays, gc.collect, replot repeatedly and resize to force resampling;
         # values match a kept copy; no crash (run under the ASan build of the bindings once, see Step 4)

def test_plot_alive_at_interpreter_exit(tmp_path):            # Review Focus 3
    script = "import NeoQCP, numpy as np\nfrom PySide6.QtWidgets import QApplication\napp=QApplication([])\n" \
             "p=NeoQCP.QCustomPlot(); p.axisRect().line(np.arange(5.), np.ones(5))\n"
    assert subprocess.run([sys.executable, "-c", script], env=offscreen_env()).returncode == 0

def test_two_dimensional_values_make_one_component_per_column(qapp): ...
```

- [ ] **Step 2: Run.** Expected: the refcount, bytes and 2-D tests FAIL (today `line()` copies and takes bytes).
- [ ] **Step 3: Implement** `glue-buffers.h` per the Interfaces block; replace step 1's `neoqcpNumbersFrom` copy
  path in `line()`; bind `setData` through the same helper. `simplify:` comment on the copy fallback: non-contiguous
  input is copied once; upgrade path is a strided span type in the data source.
- [ ] **Step 4: Verify.** Full `pytest python/tests` green; the worker-drop test also run once against an ASan build
  of the bindings (`build-py-asan` on Coder, `LD_PRELOAD` of libasan, `detect_leaks=0`), clean.
- [ ] **Step 5: Commit** `feat(python): numpy columns are read in place, kept alive by a GIL-safe guard`.

### Task 6: Picture harness

**Files:**
- Create: `examples/user-code/run.h`, `python/tests/pictures.py`, `python/tests/test_pictures.py`
- Modify: every `examples/user-code/*/main.cpp` (its last two lines become `return run(app, plot);`),
  `examples/user-code/meson.build`, `python/meson.build` (test env knows the C++ targets' build dir)

**Interfaces:**
- Produces:
  - C++: `int run(QApplication& app, QCustomPlot& plot)` in `run.h`: with `--png <file>` on the command line it
    replots, saves `plot.savePng(file)` at the widget's size and returns 0 without showing; otherwise `show()` and
    `exec()`.
  - Python: `pictures.cpp_picture(target: str, tmp_path) -> QImage` runs the built C++ target with `--png`;
    `pictures.assert_same_picture(a: QImage, b: QImage)` applies the Global Constraints tolerance and on failure
    writes both images and a diff next to the test's tmp dir.
  - Each twin module has `make() -> QCustomPlot` (shared-x already does), and its `__main__` block accepts `--png`.

- [ ] **Step 1: Write the failing test** `test_pictures.py`:

```python
TWINS = ["shared-x"]          # later tasks append their target
@pytest.mark.skipif(sys.platform != "linux", reason="fonts differ; the twins still run elsewhere")
@pytest.mark.parametrize("target", TWINS)
def test_twin_draws_the_cpp_picture(qapp, tmp_path, target):
    twin = importlib.import_module(target.replace("-", "_"))
    plot = twin.make(); plot.replot()
    py = tmp_path / "py.png"; assert plot.savePng(str(py), plot.width(), plot.height())
    pictures.assert_same_picture(QImage(str(py)), pictures.cpp_picture(target, tmp_path))
```

- [ ] **Step 2: Run.** Expected FAIL (`--png` unknown to the C++ program).
- [ ] **Step 3: Implement** per Interfaces. `conftest.py` puts every `examples/user-code/*/` folder on `sys.path`.
  The README's C++ line counts stay as they are (the frame line is still one line).
- [ ] **Step 4: Verify.** Run `test_pictures.py` on Coder: shared-x passes. Then break the twin's pen width on
  purpose, see it fail, restore.
- [ ] **Step 5: Commit** `test(python): a twin's picture is compared with its C++ program's`.

### Tasks 7–11: one target twin each, and the API it needs

Each of these tasks has the same shape. The twin already exists as a sketch (`examples/user-code/<target>/*.py`,
"informative only"); the task makes it run and draw the C++ picture, binding what it needs, and appends `<target>`
to `TWINS` in `test_pictures.py`.

- [ ] **Step 1:** Make the sketch importable with `make()` (keep it close to `main.cpp`, line for line where the
  languages allow; numpy for data). Add `<target>` to `TWINS`, plus one behaviour test per interaction the C++
  program has (keys, drags, signals), driven with `QTest`.
- [ ] **Step 2:** Run. Expected FAIL: the first missing binding. Record each missing piece as it appears.
- [ ] **Step 3:** Bind what is missing, by typesystem declaration first, a converter second, an `add-function` last.
  Options structs become keyword arguments. Part returns need nothing (Task 3); data goes through Task 5's helpers.
- [ ] **Step 4:** `pytest python/tests` green on Coder, picture included.
- [ ] **Step 5:** Commit `feat(python): the <target> twin draws the C++ picture`; list the classes and functions it
  bound in the findings file under "Step 2 coverage".

| Task | Target | What it pulls in |
|---|---|---|
| 7 | `symlog` | `QCPScale` (`symlog`, `log`, `linear`), axis ticker and grid setters, `setAxisRectGrid` rows |
| 8 | `fill-between` | `line()`'s `scatterStyle` and the full `QCPLineOptions`, `QCPScatterStyle` constructors, `fillBetween` and its options, `QCustomPlot.keyPress` signal with `QKeyEvent`, `QCPGraph.setData` after creation, `setTitle` |
| 9 | `spectrogram` | `QCPColorMap2` with numpy `(x, y, z)` through a 2-D variant of Task 5's helper (`QCPSoADataSource2D` over spans, same guard; an empty input clears the map instead of reaching the source), colour scale, gradients, log data scale, shared x |
| 10 | `inset-zoom` | image/colour-map from a 2-D array, `zoomIndicator(inset)`, inset placement, rect ranges |
| 11 | `annotations` | items and their part handles (positions, anchors, `AnchorOffset`), text, arrows and the fourteen connector styles, `annotation()` |

Task 9's 2-D helper is `neoqcpSource2D(x, y, z) -> std::shared_ptr<QCPDataSource2D>` in `glue-buffers.h`, with
tests in `test_numpy_data.py` mirroring Task 5's (no copy for float64, strided, refused inputs, drop while
resampling).

### Task 12: Shortcuts, legend, theme and export

**Files:**
- Modify: `typesystem.xml`
- Test: `python/tests/test_shortcuts.py`, `python/tests/test_styling_export.py` (create)

**Interfaces:**
- Produces: the matplotlib-named `QCPAxisRect` shortcuts (`bar`, `scatter`, `errorbar`, `hist`, `boxplot`,
  `candlestick`, `tracer`, `arrow`, `rect`, `axvline`, `axhline`, `axvspan`, `axhspan`, and the others in
  `src/layoutelements/axisrect-shortcuts.h`), each with its options as keywords and numpy data through Task 5;
  legend (`addToLegend`, `hasItemWithPlottable`, visibility), `QCPTheme` (`light()`, `dark()`, apply), export
  (`savePng`, `saveJpg`, `savePdf`, `toPixmap`).

- [ ] **Step 1: Write the failing tests:** one test per shortcut asserting the returned type and one observable
  effect (bar count, histogram bin count, errorbar draws the line by default and `line=False` turns it off, a span's
  range); legend toggle; a theme switch changes the background; each export writes a non-blank file.
- [ ] **Step 2: Run.** Expected FAIL (not bound).
- [ ] **Step 3: Bind.** Same order of preference as Tasks 7–11.
- [ ] **Step 4: Verify.** `pytest python/tests` green.
- [ ] **Step 5: Commit** `feat(python): matplotlib shortcuts, legend, theme and export`.

### Task 13: Coverage sweep with the user test's programs

**Files:**
- Create: `docs/plans/neoqcp-3/python-step2-coverage.md`
- Modify: `typesystem.xml`, `python/tests/test_coverage_gaps.py` (create: one test per gap closed)

**Interfaces:**
- Consumes: everything above.
- Produces: the coverage table and every remaining public class bound (polar, financial, intervals, histogram 2D,
  waterfall, plottable groups, lane layout, busy indicator, items not met yet).

- [ ] **Step 1:** Port the 30 non-misuse user-test programs (`~/Documents/prog/NeoQCP-usertest/work/*.cpp`, minus
  `r3_*`) to Python once, in the Coder workspace outside the repo (`~/usertest-py/`, never committed, deleted at
  the end). Run each and record in `python-step2-coverage.md`: runs / fails, and the first missing binding.
- [ ] **Step 2:** For each missing binding: a test in `test_coverage_gaps.py` that fails, then the binding.
- [ ] **Step 3:** Rerun the 30 programs; the table shows each one running, or a reason it cannot yet (a Python
  `draw()` override is step 4's: name those).
- [ ] **Step 4: Verify.** `pytest python/tests` green; C++ auto-tests green if a header changed.
- [ ] **Step 5: Commit** `feat(python): bind the rest of the public API; coverage table`.

### Task 14: Docs and wheel CI run the twins

**Files:**
- Create: `docs/python.md` (guide page), linked from the guide index
- Modify: `.github/workflows/python-wheels.yml` (wheel tests run `python/tests`, twins and pictures included),
  `examples/user-code/README.md` (which twins run; callout, peak-fit, lollipop, brick-breaker and asteroids wait for
  step 4), `docs/plans/neoqcp-3/python-step1-findings.md` (mark each "Left for step 2" line done or moved)

- [ ] **Step 1:** Write `docs/python.md`: install from a CI wheel, the naming rules (C++ names, options as keywords,
  `snake_case`/`true_property` opt-in), numpy data and the guard, `MisuseWarning`, removed parts raise
  `RuntimeError`. Its code blocks are the `shared-x` and `fill-between` twins, included from the files, not copied.
- [ ] **Step 2:** Push nothing. Verify the workflow locally by reading it, then by the CI run when the maintainer
  approves a push.
- [ ] **Step 3: Commit** `docs(python): the Python page; wheel CI runs the twins`.

## Decided by the plan author (rulings, the maintainer may override)

- The spec's step 2 says "every target program's Python twin". Five targets (`callout`, `peak-fit`, `lollipop`,
  `brick-breaker`, `asteroids`) subclass `QCPItem` or a plottable and override `draw()` in C++; their twins need
  step 4's Python overrides, so they move to step 4. Step 2 covers the other six.
- Misuse is a `MisuseWarning`, not an exception: C++ refuses and continues, so a warning says the same thing;
  users who want an exception set a filter (Review Focus 4 pins that it works).
- The C++ thread checks are new library behaviour (a C++ misuse too), limited to the entry points Python reaches
  most: replot, data setters, shortcuts. A full per-method thread guard is left out; `simplify:` note in
  `glue-misuse.h`.
- The C++ targets gain one shared frame line (`run(app, plot)`) so the picture check can render them; a test hook in
  the library was the alternative and is against the project rule (no library changes for tests).
