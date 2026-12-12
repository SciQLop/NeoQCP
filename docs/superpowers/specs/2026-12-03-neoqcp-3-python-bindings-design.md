# NeoQCP 3.0 — Python bindings: design

Agreed with the maintainer on 2026-12-03, after the docs-only user test (`docs/plans/neoqcp-3/user-test-findings.md`).

## Intent

NeoQCP gets its own Python library: a matplotlib-like package, released as wheels, where a Python user can do
everything the C++ API does. In the long run it could replace SciQLopPlots. It serves three kinds of user:

1. **A scientist in a local Jupyter notebook** with big data, who would use matplotlib's Qt backend today. A real
   plot window opens next to the notebook; millions of points zoom and pan smoothly; the kernel stays usable while
   the window is open.
2. **A Python developer building a plotting app**: real-time views, custom big-data viewers. NeoQCP plots sit in
   their own PySide6 windows, next to their own widgets, and connect to their own slots.
3. **Lab visualisation software**: as 2, with instruments behind it. Data arrives as a stream, so appending and
   replacing data fast matters as much as plotting once.

The C++ API was shaped first ("NeoQCP API first", maintainer rule) and passed a user test; the Python API follows it.

## Goals

- A package built from the NeoQCP repository, with wheels for Linux, macOS and Windows built in CI. While 3.0 is in
  development they stay CI artifacts: nothing is uploaded to PyPI or TestPyPI (maintainer, 2026-12-03).
- Full coverage: every target program in `examples/user-code` gets a working Python twin (today's `*.py` there are
  sketches marked "informative only"), and the twin draws the same picture as the C++ program.
- numpy is the data language: arrays go in without a copy where the layout allows, and the library keeps the Python
  object alive for as long as any thread may read it (`use-cases.md` §5 is the C++ side of this).
- No Qt boilerplate for user 1: the first plot creates the Qt application if none exists, and the plot shows in a
  window.
- Jupyter integration: the library hooks into the kernel's own Qt event-loop integration (the one `%gui qt` uses),
  so windows stay responsive between cells.
- A plot is a real PySide6 widget: users 2 and 3 put it in layouts and connect its signals to Python slots.
- Python-defined items and plot types: a Python subclass overrides `draw()` and the mouse and key handlers, as the
  `brick-breaker`, `asteroids` and `lollipop` targets do in C++.

## Non-goals

- Anything SciQLop-specific, in this milestone or later: panel time sync, product drag-and-drop, the inspector,
  catalogues. Those belong to SciQLop (maintainer, 2026-12-03). The library never depends on SciQLopPlots.
- A pyplot-style API (a global "current figure") and a small matplotlib compatibility layer. Wanted later, on top of
  this API; this milestone must not block them, but does not build them.
- Loading `neoqcp` and SciQLopPlots in the same Python process. No use case needs both at once (maintainer,
  2026-12-03), so no symbol hiding or name-clash work, and the PySide6 pin is free of SciQLop's.
- Publishing wheels during development (see Goals).
- Inline (static picture) output in notebooks as the main mode. A `save_png`-style export exists anyway, since the
  C++ API has it.

## Anti-goals (a failure even if it works)

- **A Python program that crashes the interpreter.** Any misuse from Python (a deleted part, a wrong argument, a
  range the axis refuses, a call from the wrong thread) gives a Python exception or warning, never a segfault and
  never a `qFatal` abort. Calls must come from the GUI thread; the listed entry points refuse other threads.
- A Python API that drifts from the C++ one without a reason: two vocabularies to document and keep in step.
- Bending the C++ API for the generator's convenience where a typesystem declaration or a converter would do.

## Approaches considered

- **A. shiboken6, the PySide generator, plus a thin hand-written Python layer. Chosen** (maintainer, 2026-12-03). The
  classes become real PySide6 classes: widgets, signals and Python overrides of C++ virtuals work as in PySide. The
  Python layer adds the event-loop hook, the no-boilerplate entry and the numpy path. Costs, known from SciQLopPlots:
  typesystem XML to maintain, stale generated wrappers, wheels pinned to one exact PySide6 version, and a declaration
  or a converter for each template instantiation, concept-constrained call and small value type.
- B. nanobind plus a bridge to PySide. Templates and numpy bind more naturally and one wheel covers many Pythons, but
  a plot is not a PySide object without hand-built bridges for layouts, signals and virtual overrides. Users 2 and 3
  live inside PySide apps and would hit those seams daily. Rejected.
- C. A fully hand-designed Pythonic API over a hidden thin binding. Two APIs to design, document and keep in step,
  while the C++ API was already shaped to read well. Rejected.

## Constraints

- PySide6 and shiboken6 pinned to one exact version, 6.12.0 (maintainer, 2026-12-03); the wheels require that version. The Qt version is PySide6's.
- The extension module links NeoQCP **statically**. That keeps the Windows DLL-export gap (backlog `d1`) out of the
  wheels.
- C++23 and the GCC 14 floor stay. Shiboken parses the headers with libclang: whether it reads NeoQCP 3.0's
  concepts, `auto` parameters, designated initialisers and `QCPHandle<T>` templates is the first risk to retire
  (step 1), before any coverage work.
- Python: the same floor and the abi3 approach SciQLopPlots ships (one `cp311-abi3` wheel per platform), unless the
  generator forbids it. Python 3.15 is held back for the reasons in the SciQLopPlots notes (PySide import under a
  feature segfaults, lazy imports).
- Threads: NeoQCP is called from the GUI thread; Python must be too. Anything the library runs on a worker thread
  that touches Python (dropping the last reference to a numpy buffer, a Python transform) takes the GIL. Dropping a
  numpy guard on a worker thread without the GIL is the known trap here.
- Build and test on the Coder workspace `neoqcp`, one build at a time; the project's usual rules (test first, explicit
  pathspecs, clang check and `tests/cmake/check-sources.py` before a push) apply.

## The steps

Each step ends with something that runs and is tested. Each gets its own plan, in this order.

1. **Package skeleton and wheels.** The build (meson-python), the typesystem for a first slice of classes, one
   target program (`lollipop` or `shared-x`) working end to end from Python, wheels built in CI on the three
   platforms (kept as artifacts). Retires the libclang/C++23 risk; if shiboken cannot read a construct, the step reports which and how it
   was declared around (without changing the C++ API's meaning).
2. **Full coverage and numpy data.** The rest of the public API; numpy in through the C++ data adapters, zero-copy
   where possible, with the lifetime guard; misuse mapped to Python exceptions or warnings. Done when every target
   program's Python twin runs and draws the C++ program's picture.
3. **Jupyter.** The kernel event-loop hook, the no-boilerplate entry point, a notebook test that runs in CI.
4. **Python-defined items and plot types.** `draw()`, mouse and key overrides from Python; `brick-breaker`,
   `asteroids` and `lollipop` as pure-Python programs. Which thread calls `draw()` decides how the GIL is handled;
   the step checks it first.
5. *(Later, not this milestone.)* pyplot-style API and a small matplotlib compatibility layer.

## Decided by Claude (the maintainer may override)

- **Names.** Distribution `neoqcp` on PyPI (free on 2026-12-03); import module `NeoQCP`, as the sketches and
  PySide's own modules spell it. Class and method names as in C++ (`QCustomPlot`, `setRange`); PySide's opt-in
  `snake_case` and `true_property` features then come for free.
- **No global "current figure"**: explicit objects only, matching C++ and safe in apps.
- **The yardstick** for "full coverage" is the target programs plus the user test's 41 programs ported to Python.
- **The picture check**: a Python twin's picture is compared pixel by pixel with its C++ program's, with the
  tolerance the doc pictures already use, in Linux CI only (fixed fonts). macOS and Windows run the twins without
  comparing.
- **A Python reference to a removed part**: every NeoQCP part is a QObject, and PySide raises "Internal C++ object
  already deleted" when C++ has deleted one. That is the Qt behaviour, so it is kept. Step 1 proves it holds for
  parts the library frees later through `deleteLater()`, and fixes the binding if it does not. It shapes every
  class's typesystem, so it is settled in step 1, not step 2.
- **The user-test programs**: the 11 misuse scenarios become committed Python tests, the acceptance test for "no
  crash from Python" (each one says whether it expects an exception or a warning). The other 30 are ported once to
  measure coverage in step 2, not kept in CI.
- **Docs**: a Python page in the guide and Python versions of the snippets; the API reference stays the C++ one with
  a note on the naming rules.

## Left to the builder

- The exact shape of the no-boilerplate entry point (a function, a class, or both), kept consistent with C++.
- How misuse reaches Python (exception after the call, or a warning), within the anti-goal above.
- The typesystem layout, the order classes are covered in, and the converter-versus-value-type call per small type
  (`strong-types-v2.md` item 14 names the question).
