# NeoQCP 3.0 — Python step 3 (Jupyter): design

Approved by the maintainer on 2026-12-16. Step 3 of `2026-12-03-neoqcp-3-python-bindings-design.md`.

## Intent

A scientist in a notebook writes `plot = QCustomPlot()` and `plot.show()`, nothing else. A window opens, stays
responsive between cells, and the kernel stays free. Today the same two lines kill the kernel: Qt aborts because no
QApplication exists.

## Goals

- `QCustomPlot()` with no application creates one, instead of aborting the interpreter.
- Inside IPython (a Jupyter kernel or the terminal), the first plot switches on IPython's own Qt loop, the one
  `%gui qt` starts, so windows stay live between cells.
- A notebook test runs in CI.

## Non-goals

- A plain `python` script still calls `app.exec()`, as in C++.
- Inline picture output in the notebook.
- A pyplot-style API (step 5).

## Anti-goals

- A new Python-only name (`figure()`, `show()` helpers). The entry point is `QCustomPlot()` itself.
- An application created at import time: a user who imports first and then builds their own QApplication (or a
  subclass) must keep theirs.

## Approaches

- **A. Constructor code injected in the typesystem. Chosen.** Before the C++ constructor runs, the wrapper calls a
  private Python helper in the package that turns on IPython's loop if needed and creates the application if none
  exists. No C++ change; Python subclasses get it too.
- B. A helper such as `NeoQCP.figure()`. Rejected: Python-only API.
- C. Wrapping `QCustomPlot.__init__` in Python. Rejected: Python wrappers over bound methods broke in SciQLopPlots.

## Decided

- Order: IPython's loop first, then the application. IPython creates and owns the application when it starts its
  Qt loop; we only create one if none exists after that.
- The package keeps the application it creates in a module global, so Python does not destroy it.
- Misuse stays an exception, never an abort: an existing `QCoreApplication` that is not a `QApplication`, or a first
  plot made off the main thread, raises `RuntimeError` with a message saying why.
- The notebook test runs wherever `ipykernel` and `nbclient` are installed: the twins job and the wheel jobs.
