# NeoQCP 3.0 Python bindings, step 1: skeleton, first slice, wheels — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `import NeoQCP` works from a wheel built in CI on Linux, macOS and Windows, and the `shared-x` target program
runs from Python; the C++23 parsing risk and the deleted-part behaviour are settled.

**Architecture:** A shiboken6 extension module `NeoQCP.NeoQCPBindings` links NeoQCP statically; a package `NeoQCP/`
re-exports it and holds the thin Python layer. The build is the NeoQCP meson project with a new `with_python` option,
driven by meson-python from a root `pyproject.toml`. The shiboken build helpers come from SciQLopPlots, which already
ships this toolchain.

**Tech Stack:** C++23, Qt 6.12.1, PySide6 / shiboken6 / shiboken6-generator 6.12.1, meson + meson-python,
cibuildwheel, pytest + pytest-qt, numpy.

**Spec:** `docs/superpowers/specs/2026-12-03-neoqcp-3-python-bindings-design.md` (step 1 of its five).

## Global Constraints

- PySide6, shiboken6 and shiboken6-generator pinned to exactly `6.12.1`; the wheel requires `pyside6==6.12.1` and
  `shiboken6==6.12.1`. Build against Qt `6.12.1` (NeoQCP uses Qt private headers, whose ABI is not kept across patch
  releases, so the Qt the library is built with must be the one PySide6 ships).
- Distribution name `neoqcp`; import module `NeoQCP`. Class and method names exactly as in C++ (`QCustomPlot`,
  `setAxisRectGrid`, `axisRect`, `setLabel`).
- NeoQCP is linked **statically** into the extension module.
- Python floor 3.11, abi3 (`limited-api = true`), `requires-python = ">=3.11, <3.15"`, unless the generator forbids it
  (then record why in the findings file and use the lowest floor that works).
- Wheels stay CI artifacts: no upload to PyPI or TestPyPI, no publishing job, no secrets.
- The C++ API keeps its meaning. Where shiboken cannot read a construct, declare around it in the typesystem or the
  binding layer; a C++ header change is allowed only if it is meaning-neutral (e.g. hiding a construct from the
  generator), and each one is listed in the findings file.
- A Python program must never abort the interpreter: the wheel is a release build (`QT_NO_DEBUG`), so a misuse
  report is a warning, not `qFatal`.
- Build and test on the Coder workspace `neoqcp` only, inside `~/NeoQCP-3.0`; one build or test run at a time, in
  the foreground. Never `meson setup` / `configure` / `--reconfigure` on the maintainer's machine. Never touch
  `~/proj` on Coder. Never run clang-format. `[[nodiscard]]` on new C++ getters, no `(void)` casts.
- Test first; commit each task with explicit pathspecs; never commit `.superpowers`, `qt.ini`, `images/`,
  `plot.png`, `x/`, `subprojects/*`, `opencode.json`, `*.orig`. Run `python3 tests/cmake/check-sources.py` before
  the last commit of each task that adds C++ files.

## Review Focus

1. **A part the library frees later, held from Python** (rect removed by a new grid, then used): a Python
   `RuntimeError`, never a crash. Pinned by Task 3.
2. **A range the axis refuses, from Python** (`setRange(1e300, 1e301)`): a printed warning, the range unchanged, the
   interpreter alive. Pinned by Task 3.
3. **Wrong data shapes to `line()`** (lengths differ, a 2-D array, a list of strings): a Python `TypeError` or
   `ValueError` naming the problem, never a crash or a silent empty graph. Pinned by Task 2.
4. **Importing `NeoQCP` before or without `PySide6`** (`import NeoQCP` first in a fresh interpreter): works, because
   the package imports PySide6 itself. Pinned by Task 1.
5. **The plot outliving or dying before its Python wrapper** (`del plot` then `gc.collect()` while a rect wrapper is
   held): the held wrapper raises `RuntimeError` on use. Pinned by Task 3.

---

## File Structure

| Path | Responsibility |
|---|---|
| `pyproject.toml` | meson-python build, pins, abi3, cibuildwheel settings |
| `meson.options` | adds `with_python` (bool, default `false`) |
| `meson.build` | `subdir('python')` when `with_python` |
| `python/meson.build` | runs shiboken, builds `NeoQCPBindings`, installs the package |
| `python/bindings/typesystem.xml` | which classes, functions and conversions are bound |
| `python/bindings/bindings.h` | the headers shiboken reads |
| `python/bindings/helper_scripts/*.py` | copied from SciQLopPlots (`shiboken-gen.py`, `shiboken-helper.py`, `src_list.py`, `rpath-helper.py`), adapted |
| `python/NeoQCP/__init__.py` | imports PySide6, re-exports the bindings |
| `python/tests/conftest.py`, `test_*.py` | pytest suite |
| `examples/user-code/shared-x/shared_x.py` | the real Python twin (replaces the sketch) |
| `.github/workflows/python-wheels.yml` | wheels on 3 platforms, test them, keep as artifacts |
| `docs/plans/neoqcp-3/python-step1-findings.md` | what shiboken could not read, and how it was declared around |

## Coder setup (once, before Task 1)

Python environment at `~/NeoQCP-3.0/.venv-py` (uv, Python 3.13 and 3.11) with `pyside6==6.12.1 shiboken6==6.12.1
shiboken6-generator==6.12.1 meson==1.10.2 ninja meson-python numpy pytest pytest-qt`. Qt 6.12.1 under `~/Qt` with
`aqtinstall` (gcc_64, plus `qtshadertools`). Build directory `~/NeoQCP-3.0/build-py`, set up with that venv's meson
and `-Dwith_python=true -Dwith_tests=false -Dbuildtype=release`. Tests run from `/tmp` with the build directory on
`PYTHONPATH` and `QT_QPA_PLATFORM=offscreen`, never from the repo root.

---

### Task 1: The package skeleton imports, and a plot exists

**Files:** create `pyproject.toml`, `python/meson.build`, `python/bindings/typesystem.xml`,
`python/bindings/bindings.h`, `python/bindings/helper_scripts/*.py`, `python/NeoQCP/__init__.py`,
`python/tests/conftest.py`, `python/tests/test_import.py`, `docs/plans/neoqcp-3/python-step1-findings.md`;
modify `meson.options`, `meson.build`.

**Interfaces:**
- Produces: module `NeoQCP` exporting at least `QCustomPlot`, `QCPAxisRect`, `QCPAxis`, `QCPGraph`, `QCP` (the
  namespace's enums). `QCustomPlot` is a `PySide6.QtWidgets.QWidget` subclass. Pytest fixture `qapp` from pytest-qt.

- [ ] **Step 1: Write the failing tests** in `python/tests/test_import.py`:

```python
def test_import_without_pyside_first():
    # a fresh interpreter: NeoQCP must import PySide6 itself
    r = subprocess.run([sys.executable, "-c", "import NeoQCP; print(NeoQCP.QCustomPlot)"],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr

def test_a_plot_is_a_widget(qapp):
    plot = NeoQCP.QCustomPlot()
    assert isinstance(plot, QWidget)

def test_a_plot_saves_a_picture(qapp, tmp_path):
    plot = NeoQCP.QCustomPlot()
    plot.resize(320, 240)
    path = tmp_path / "plot.png"
    plot.savePng(str(path))          # the C++ return value, if any, is not asserted here
    assert path.stat().st_size > 0
```

- [ ] **Step 2: Run them, see them fail** (`ModuleNotFoundError: NeoQCP`).
- [ ] **Step 3: Bind the slice.** `with_python` option; `python/meson.build` modelled on
  `SciQLopPlots/SciQLopPlots/meson.build` (shiboken run, static `NeoQCP_dep`, `python3.extension_module`
  `NeoQCPBindings`, install `NeoQCP/__init__.py`). Typesystem package `NeoQCPBindings`, loading PySide6's
  `QtWidgets` typesystem; object types for the four classes above, the `QCP` namespace's enums. `__init__.py`:
  `import PySide6.QtWidgets` then `from .NeoQCPBindings import *`.
- [ ] **Step 4: The libclang probe.** Run shiboken over `bindings.h` with the slice's classes listed. For every
  parse error or rejected function, write a row in `python-step1-findings.md`: construct, file:line, what shiboken
  said, how it was declared around (`<rejection>`, `<modify-function remove="all">`, a meaning-neutral header
  guard). Every rejected function that `shared-x` needs is a blocker for Task 2: list it as such.
- [ ] **Step 5: Run the tests, see them pass.** Expected: `3 passed`.
- [ ] **Step 6: Commit** (explicit pathspecs).

### Task 2: `shared-x` runs from Python

**Files:** modify `python/bindings/typesystem.xml` (and a binding-side header if needed),
`examples/user-code/shared-x/shared_x.py`; create `python/tests/test_shared_x.py`.

**Interfaces:**
- Consumes: Task 1's module.
- Produces, as Python sees them:
  - `QCustomPlot.setAxisRectGrid(rows: int, columns: int, *, shareX: bool = False, shareY: bool = False)` — every
    field of `QCPAxisRectGridOptions` as a keyword argument with the C++ default;
  - `QCustomPlot.axisRect(row: int, column: int) -> QCPAxisRect` and `axisRect(index: int = 0) -> QCPAxisRect` —
    the object itself, not a handle type; C++ keeps ownership;
  - `QCPAxisRect.line(keys, values, *, pen: QPen | None = None, width: float | None = None, name: str = "",
    scatterStyle = None) -> QCPGraph` — every field of `QCPLineOptions` as a keyword; `keys` and `values` are any
    1-D sequence or buffer of numbers of equal length;
  - `QCPAxisRect.xAxis() -> QCPAxis`, `yAxis() -> QCPAxis`; `QCPAxis.setLabel(str)`, `label() -> str`,
    `range() -> QCPRange`.
- Ruling for step 1: `line()` copies its inputs into `std::vector<double>`. Zero-copy numpy is step 2's (spec).
- Ruling for step 1: `qcp::HandleFor<T>` and `QCPGraphOps<...>` returns are converted to the plain `T*` wrapper;
  the fluent chain (`.line(...).name(...)`) is step 2's.

- [ ] **Step 1: Write the failing tests** in `python/tests/test_shared_x.py`. `shared_x.make()` (Step 3) returns the
  plot without showing it:

```python
def test_shared_x_builds_two_panels(qapp):
    plot = shared_x.make()
    ax1, ax2 = plot.axisRect(0, 0), plot.axisRect(1, 0)
    assert isinstance(ax1, NeoQCP.QCPAxisRect) and isinstance(ax2, NeoQCP.QCPAxisRect)
    assert ax1.yAxis().label() == "Signal 1"
    assert ax2.yAxis().label() == "Signal 2"
    assert ax2.xAxis().label() == "Time (s)"

def test_shared_x_shares_the_x_range(qapp):
    plot = shared_x.make()
    plot.replot()
    r1, r2 = plot.axisRect(0, 0).xAxis().range(), plot.axisRect(1, 0).xAxis().range()
    assert (r1.lower, r1.upper) == (r2.lower, r2.upper)
    assert r1.lower <= 0 and r1.upper >= 10      # the union of 0..8 and 2..10

def test_line_takes_numpy_lists_and_buffers(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    for keys, values in [(np.arange(5.0), np.ones(5)), ([0, 1, 2], [3.0, 4.0, 5.0]),
                         (array.array("d", [0, 1]), array.array("d", [2, 3]))]:
        assert isinstance(rect.line(keys, values, pen=QPen(QColor(31, 119, 180), 1.5)), NeoQCP.QCPGraph)

@pytest.mark.parametrize("keys, values, error", [
    (np.arange(5.0), np.ones(4), ValueError),            # lengths differ
    (np.arange(4.0), np.ones((2, 2)), ValueError),       # not 1-D
    (["a", "b"], [1.0, 2.0], TypeError),                 # not numbers
])
def test_line_refuses_bad_data(qapp, keys, values, error):
    rect = NeoQCP.QCustomPlot().axisRect()
    with pytest.raises(error):
        rect.line(keys, values)
```

- [ ] **Step 2: Run them, see them fail.**
- [ ] **Step 3: Write the twin.** `examples/user-code/shared-x/shared_x.py` becomes a real program: the sketch's
  code moves into `make() -> NeoQCP.QCustomPlot` (no `rescaleAxes()`: the C++ program does not call it), and
  `if __name__ == "__main__":` creates the `QApplication`, calls `make()`, shows the plot and runs `app.exec()`.
  The "Informative only" header line goes.
- [ ] **Step 4: Bind the calls** listed under Interfaces: added functions (`<add-function>` with named, defaulted
  arguments) whose injected code builds the C++ options struct and calls the C++ function; a conversion of the
  handle returns to the wrapped object. Bad data raises before anything reaches C++.
- [ ] **Step 5: Run the tests, see them pass**, then run the twin under `QT_QPA_PLATFORM=offscreen` with a 2 s
  `QTimer.singleShot(..., app.quit)` injected from the command line (`python -c`), exit code 0, and save a picture of
  it for the maintainer to look at (path in the report; never open it in a text-only model).
- [ ] **Step 6: Commit.**

### Task 3: Removed parts and refused ranges are safe from Python

**Files:** create `python/tests/test_lifetime.py`; modify the typesystem or `__init__.py` only if a test fails.

**Interfaces:** consumes Task 2's calls.

- [ ] **Step 1: Write the failing-or-passing tests** (whether PySide already gives this is what the task finds out):

```python
def test_a_rect_removed_by_a_new_grid_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.setAxisRectGrid(2, 1)
    lower = plot.axisRect(1, 0)
    plot.setAxisRectGrid(1, 1)              # the lower rect leaves the plot, freed by deleteLater
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    with pytest.raises(RuntimeError):
        lower.xAxis()

def test_a_rect_of_a_deleted_plot_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    del plot
    gc.collect()
    with pytest.raises(RuntimeError):
        rect.xAxis()

def test_a_refused_range_warns_and_keeps_the_range(qapp, capfd):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    axis.setRange(0, 5)
    axis.setRange(1e300, 1e301)
    r = axis.range()
    assert (r.lower, r.upper) == (0, 5)
    assert "outside the bounds the axis can show" in capfd.readouterr().err
```

  If `setAxisRectGrid(1, 1)` does not free the lower rect, use the call that does (read `src/core.h`), and say which
  in the commit message.
- [ ] **Step 2: Run them.** Record in `python-step1-findings.md` which passed before any change: this is the
  spec's "prove it holds" question.
- [ ] **Step 3: If one fails, fix it in the binding** (ownership declarations in the typesystem, or invalidating the
  wrapper from the part's `destroyed()` / the container's removed signal). Never by changing the C++ removal model.
- [ ] **Step 4: Run them, see them pass.** Expected: `3 passed`.
- [ ] **Step 5: Commit.**

### Task 4: Wheels on three platforms, as CI artifacts

**Files:** create `.github/workflows/python-wheels.yml`; modify `pyproject.toml` (`[tool.cibuildwheel]`).

**Interfaces:** consumes the package and `python/tests/`.

- [ ] **Step 1: Write the workflow**, modelled on SciQLopPlots's `.github/workflows/build_wheels.yml`:
  cibuildwheel on `ubuntu-latest`, `macos-latest` (arm64) and `windows-latest`; Qt 6.12.1 from `aqtinstall`
  (run aqt on Python 3.14: older Pythons misdetect the Qt `.7z` archives as zip, see the SciQLopPlots notes);
  one abi3 wheel per platform; `test-command` runs `pytest {project}/python/tests` against the installed wheel with
  `QT_QPA_PLATFORM=offscreen`; `actions/upload-artifact` keeps the wheels. Triggers: push and pull request on
  `neoqcp-3.0` touching `python/**`, `src/**`, `pyproject.toml`, `meson*`, the workflow; plus `workflow_dispatch`.
  No publishing step.
- [ ] **Step 2: Build one wheel on Coder** with the same pyproject (`python -m build --wheel` from the venv), install
  it in a fresh venv, run `pytest python/tests` from `/tmp`. Expected: all pass. Also with Python 3.11.
- [ ] **Step 3: Commit.** The workflow's first real run happens on the next push, which the maintainer authorises;
  the report states that it has not run yet.

## Report

The implementer writes `.superpowers/python-step1/report.md`: per task, the failing output, what was bound or
declared around, the passing output, the commit; the findings file's summary; the picture path from Task 2.
