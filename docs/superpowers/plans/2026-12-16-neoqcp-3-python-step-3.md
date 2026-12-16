# Python bindings step 3: Jupyter

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `plot = QCustomPlot(); plot.show()` works in a fresh notebook. A window opens, stays live between cells, and nothing aborts.

**Architecture:** The typesystem injects code at the start of the `QCustomPlot` constructor wrapper. That code calls a
private helper in the package, `NeoQCP._ensure_application()`. The helper turns on IPython's Qt loop when running
under IPython, then creates a `QApplication` if none exists. No C++ change and no new public name.

**Tech Stack:** Shiboken6 6.12.0 typesystem (`python/NeoQCPBindings/typesystem.xml`), the package
`python/NeoQCP/__init__.py`, pytest, nbclient + ipykernel for the notebook test, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-16-neoqcp-3-python-step-3-design.md` (this step), which is step 3 of
`docs/superpowers/specs/2026-12-03-neoqcp-3-python-bindings-design.md`.

## Global Constraints

- PySide6, shiboken6 and shiboken6_generator pinned to exactly 6.12.0.
- No Python-only API: the entry point is `QCustomPlot()`. The helper is private (leading underscore) and not
  documented as API.
- Never create the application at import time.
- Anti-goal: no Python program crashes the interpreter. Misuse gives a Python exception or warning, never a segfault
  and never a `qFatal` abort.
- No C++ header change.
- Builds and tests on the Coder workspace `neoqcp` (`~/NeoQCP-3.0`, trees `build` = C++, `build-py` = bindings,
  venv `.venv-py`), one build or test at a time, in the foreground, timeout 600000. rsync `-rlpc` with an ABSOLUTE
  source path. Every Coder call starts with `. ~/.config/lpp-coder/env`. Never stop or delete the workspace; never
  touch `~/proj`. Never `meson setup`/`--reconfigure` yourself (a reconfigure ninja triggers on its own is fine).
  Installing Python packages into `.venv-py` with `uv pip install` is allowed.
- Test first, and watch it fail. Explicit pathspecs on commit; never commit `.superpowers`, `qt.ini`, `images/`,
  `plot.png`, `x/`, `subprojects/*`, `opencode.json`, `*.orig`, `dist/`. Never run clang-format. Never open `.png`
  files. Use `command cat`, not `cat`.
- Docs in plain, short sentences.

Test command (Coder), run from outside the source tree:
`cd /tmp && PYTHONPATH=$HOME/NeoQCP-3.0/build-py/python QT_QPA_PLATFORM=offscreen $HOME/NeoQCP-3.0/.venv-py/bin/python -m pytest $HOME/NeoQCP-3.0/python/tests -q -rs`

## Review Focus

1. A `QCoreApplication` (not a `QApplication`) already exists: `QCustomPlot()` raises `RuntimeError`, never the Qt
   abort "Must construct a QApplication before a QWidget".
2. The first plot is made on a worker thread with no application: `RuntimeError`, no application created.
3. IPython is running another GUI loop (`%gui tk`): the plot is still made, and a `RuntimeWarning` says the window
   will not respond until `%gui qt`.
4. `enable_gui("qt")` itself raises (no usable Qt binding seen by IPython): the plot is still made, the error is a
   `RuntimeWarning`, and the application is created by the helper.
5. A Python subclass of `QCustomPlot` made first, with no application: same behaviour as `QCustomPlot()`.

---

### Task 1: The first plot creates the application

**Files:**
- Modify: `python/NeoQCP/__init__.py` (add `_ensure_application`, `_application`)
- Modify: `python/NeoQCPBindings/typesystem.xml` (the `QCustomPlot` object-type, near line 1444)
- Create: `python/tests/test_application.py`

**Interfaces:**
- Produces: `NeoQCP._ensure_application() -> None`. Called by the `QCustomPlot(QWidget*)` constructor wrapper before
  the C++ constructor. Does nothing when a `QApplication` exists. Otherwise:
  1. If `sys.modules` holds `IPython` and `IPython.get_ipython()` returns a shell: when `shell.active_eventloop` is
     `None`, call `shell.enable_gui("qt")`; if that raises, warn `RuntimeWarning` with the error and go on. When it is
     another loop than `"qt"`, warn `RuntimeWarning` naming `%gui qt`. Never import IPython yourself.
  2. If `QCoreApplication.instance()` is now a `QApplication`, return.
  3. If it is a plain `QCoreApplication`: raise `RuntimeError("QCustomPlot needs a QApplication, but a QCoreApplication exists")`.
  4. If the caller is not the main thread (`threading.current_thread() is not threading.main_thread()`): raise
     `RuntimeError("the first QCustomPlot must be made on the main thread: no QApplication exists yet")`.
  5. Create `QApplication(sys.argv[:1] or ["python"])` and keep it in the module global `_application`.
- Produces: the constructor wrapper raises whatever the helper raised, and the C++ constructor does not run.

Every test runs a short script in a fresh `subprocess` (`sys.executable`, env with `QT_QPA_PLATFORM=offscreen`,
the test's own `PYTHONPATH`), because the pytest process already has pytest-qt's application. A test asserts the
exit code and a marker line the script prints. A Qt abort shows as a non-zero exit with the Qt message on stderr:
include stderr in the assertion message.

- [ ] **Step 1: Write the failing tests** in `python/tests/test_application.py`:
  - `test_a_plot_with_no_application_creates_one`: script makes `QCustomPlot()`, prints
    `type(QApplication.instance()).__name__` → `"QApplication"`; exit 0.
  - `test_importing_creates_no_application`: `import NeoQCP`, then `QCoreApplication.instance() is None` → `True`.
  - `test_an_application_made_by_the_user_is_kept`: script defines `class MyApp(QApplication)`, makes one after
    `import NeoQCP`, then `QCustomPlot()`; `QApplication.instance() is app` → `True`.
  - `test_a_python_subclass_made_first_creates_the_application`: `class P(QCustomPlot): pass; P()` → exit 0, instance
    is a `QApplication`.
  - `test_a_core_application_is_refused_with_an_exception`: `QCoreApplication([])` then `QCustomPlot()` in
    `try/except RuntimeError` → prints `refused`; exit 0.
  - `test_a_first_plot_off_the_main_thread_is_refused`: `QCustomPlot()` in a `threading.Thread`, the exception
    caught there and printed → `refused`; then `QCoreApplication.instance() is None` → `True`; exit 0.
  - `test_ipython_loop_is_started_before_the_application`: a temporary directory holds a fake `IPython/__init__.py`
    whose `get_ipython()` returns a shell with `active_eventloop = None` and an `enable_gui(gui)` that records
    `(gui, QApplication.instance() is None)`, creates `QApplication(["fake"])` (as ipykernel does), keeps it, and
    sets `active_eventloop = gui`. The script imports the fake `IPython` first, then `QCustomPlot()`. Expected:
    records `[("qt", True)]`, and `QApplication.instance()` is the fake's application.
  - `test_an_ipython_loop_already_running_qt_is_left_alone`: fake shell with `active_eventloop = "qt"` that already
    made the application: `enable_gui` never called.
  - `test_another_ipython_loop_gives_a_warning`: `active_eventloop = "tk"`, no application: one `RuntimeWarning`
    containing `%gui qt`, `enable_gui` never called, plot made, exit 0.
  - `test_a_failing_enable_gui_gives_a_warning`: `enable_gui` raises `ImportError("no qt")`: one `RuntimeWarning`
    containing `no qt`, the plot made, the instance is a `QApplication`, exit 0.

- [ ] **Step 2: Run them.** Expected: `test_importing_creates_no_application` and
  `test_an_application_made_by_the_user_is_kept` pass already; every other test FAILS, the no-application ones with
  a non-zero exit and "Must construct a QApplication before a QWidget" on stderr.

- [ ] **Step 3: Implement** `_ensure_application` in `python/NeoQCP/__init__.py` per the Interfaces block. In the
  typesystem, add to the `QCustomPlot` object-type a `<modify-function signature="QCustomPlot(QWidget*)">` with an
  `<inject-code class="target" position="beginning">` that imports `NeoQCP`, calls `_ensure_application`, and on a
  Python error returns the constructor's error value so the exception reaches the caller (the generated `tp_init`
  returns `int`: check the generated wrapper for the exact error return).

- [ ] **Step 4: Build and run.** `meson compile -C build-py -j 16` on Coder, then the test command. Expected: all
  tests in `test_application.py` pass, and the rest of the suite keeps its counts (942 passed on Linux before this
  step, plus the new tests).

- [ ] **Step 5: Commit** `feat(python): the first QCustomPlot creates the QApplication, starting IPython's Qt loop first`
  with pathspecs `python/NeoQCP/__init__.py python/NeoQCPBindings/typesystem.xml python/tests/test_application.py`.

### Task 2: The notebook test, CI and docs

**Files:**
- Create: `python/tests/test_jupyter.py`
- Modify: `pyproject.toml` (`[tool.cibuildwheel] test-requires`)
- Modify: `.github/workflows/python-wheels.yml` (the twins job's pip install line)
- Modify: `docs/python.md` (a "In a notebook" section)

**Interfaces:**
- Consumes: Task 1's behaviour of `QCustomPlot()`; nothing by name.

- [ ] **Step 1: Write the test** `test_a_notebook_plot_stays_live_between_cells` in `python/tests/test_jupyter.py`.
  Module level: `pytest.importorskip` for `nbclient`, `nbformat` and `ipykernel` (collection time, so pytest-qt never
  sees a setup skip). Build the notebook with `nbformat.v4`, run it with `nbclient.NotebookClient(nb,
  kernel_name="python3", timeout=120)` inside `client.setup_kernel()`, executing cells one by one with
  `client.execute_cell`. The kernel inherits the test's environment (`PYTHONPATH`, `QT_QPA_PLATFORM`).
  - Cell 1: `from NeoQCP import QCustomPlot`, `from PySide6.QtCore import QTimer`, `plot = QCustomPlot()`,
    `plot.show()`, `fired = []`, `QTimer.singleShot(0, lambda: fired.append(1))`. No QApplication line.
  - In the test, between the cells: `time.sleep(1)`.
  - Cell 2: `assert fired == [1]`, `assert plot.isVisible()`,
    `assert get_ipython().active_eventloop == "qt"`.
  A failed assert raises `CellExecutionError`, a dead kernel `DeadKernelError`: both fail the test.

- [ ] **Step 2: Run it** on Coder after `uv pip install --python $HOME/NeoQCP-3.0/.venv-py/bin/python ipykernel
  nbclient nbformat`. Expected: PASS, since Task 1 is in place. Task 1 already proved the RED for the behaviour, so
  here prove the test is not vacuous: change cell 2's assert to `fired == [2]` once, watch it fail with
  `CellExecutionError`, then restore it.

- [ ] **Step 3: CI.** Add `"ipykernel", "nbclient", "nbformat"` to `test-requires` in `pyproject.toml`, and
  `ipykernel nbclient nbformat` to the twins job's pip install. The wheel jobs (Linux, macOS, Windows) and the twins
  job then run the notebook test; elsewhere it skips with a reason `-rs` prints.

- [ ] **Step 4: Docs.** In `docs/python.md`, a short "In a notebook" section: `QCustomPlot()` then `plot.show()`;
  the first plot starts IPython's Qt loop (the one `%gui qt` starts) and creates the application; a plain script
  still calls `app.exec()`; an application you create before the first plot is kept; another GUI loop (`%gui tk`)
  gives a warning.

- [ ] **Step 5: Full suite on Coder** with the test command. Expected: the counts of Task 1 plus one passed.

- [ ] **Step 6: Commit** `test(python): a notebook keeps a plot live between cells; docs for notebooks` with
  pathspecs `python/tests/test_jupyter.py pyproject.toml .github/workflows/python-wheels.yml docs/python.md`.
