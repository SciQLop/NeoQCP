# Python bindings step 2: close every deferred minor

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Leave step 2 with no deferred item: every open row of the triage is fixed, tested, documented, or settled by a measured answer.

**Architecture:** Each task takes a group of rows from `docs/plans/neoqcp-3/python-step2-minors-triage.md`. A row carries the item, the evidence, the proposed fix, the files and the test. The task brief names the rows; the row text is the requirement. Rows marked ALREADY-FIXED or NOT-A-DEFECT are not touched, except where a task below says otherwise.

**Tech Stack:** C++23 NeoQCP, Shiboken6 6.12.0 typesystem and glue headers in `python/NeoQCPBindings`, pytest in `python/tests`, meson.

**Spec:** `docs/superpowers/specs/2026-12-03-neoqcp-3-python-bindings-design.md` (on neoqcp-3.0, in `~/Documents/prog/NeoQCP-3.0`). Step 2 plan: `docs/superpowers/plans/2026-12-08-neoqcp-3-python-step-2.md`. Rulings so far: `docs/plans/neoqcp-3/python-step2-rulings.md`.

## Global Constraints

- PySide6, shiboken6 and shiboken6_generator pinned to exactly 6.12.0; the Qt version is PySide6's.
- Class and method names as in C++. No Python-only API, except a faithful per-type exposure of `add<T>`.
- Anti-goal: no Python program crashes the interpreter. A deleted part, a wrong argument, a refused range, a call
  from the wrong thread: a Python exception or warning, never a segfault, never a `qFatal` abort. Calls must come from the GUI thread; the listed entry points refuse other threads.
- Do not bend the C++ API for the generator where a typesystem declaration or a converter would do. A C++ header
  change must be meaning-neutral, or be a real C++ fix with its own C++ test and a C++ suite run.
- Threads: Python calls from the GUI thread. Anything that drops a Python reference on a worker thread takes the GIL.
- Builds and tests on the Coder workspace `neoqcp` (`~/NeoQCP-3.0`, trees `build` = C++, `build-py` = bindings,
  venv `.venv-py`), one build or test at a time, in the foreground, rsync `-rlpc` with an ABSOLUTE source path.
  Every Coder call starts with `. ~/.config/lpp-coder/env`. Never stop or delete the workspace; never touch `~/proj`.
  Never `meson setup`/`--reconfigure` yourself (a reconfigure ninja triggers on its own is fine).
- Test first, and watch it fail. Explicit pathspecs on commit; never commit `.superpowers`, `qt.ini`, `images/`,
  `plot.png`, `x/`, `subprojects/*`, `opencode.json`, `*.orig`, `dist/`. `[[nodiscard]]` on queries; no `(void)`
  casts; never run clang-format. Never open `.png` files.
- Docs in plain, short sentences.

## Review Focus

1. A Python list of axes given to `setRangeDragAxes`/`setRangeZoomAxes`/`zoom` (W1): wrong element type, a deleted
   axis, an axis of another rect: refused with a Python error, never a crash.
2. A misuse report while another Python exception is pending (W4): both reach the user, neither is lost.
3. Interval ids beyond 2^53 (W4): refused or kept exact, never silently merged.
4. Re-linking from inside a link callable (W3): no NaN range, no recursion crash.
5. Splitting `glue-buffers.h` (W5) changes no behaviour: the full Python suite stays green with the same counts.

---

### Task 1: Signature residue (W1)

Rows: T13f.1, T13f.2, T13f.3, T13f.5, T13f.6, T13f.7, T13f.8, and the UNRECOGNIZED groups A, C, D, B.
Files: `python/NeoQCPBindings/typesystem.xml`, `python/NeoQCPBindings/glue*.h`, `python/tests/test_import.py`,
`docs/plans/neoqcp-3/python-step2-coverage.md`, and a new test for the axis-list functions.

- [ ] Write tests that call `setRangeDragAxes`, `setRangeZoomAxes` and `zoom` with Python lists of axes (good list,
      wrong element type, a deleted axis). Run them: record what fails.
- [ ] Groups A, C, D: the typesystem fixes the triage names. The `UNRESOLVED_LEFTOVERS` allow-list shrinks to match;
      the canary (count == len(findall)) stays.
- [ ] Group B: try registering the bare names in `shibokensupport.signature.mapping.type_map` at import, with a test
      that fails loudly if that module or name moves. Adopt it only if it works from a fresh interpreter, before any
      signature access, on release and debug builds. Otherwise keep the 30 lines allow-listed and write the root cause
      (PySide resolves only names its own `init_*` functions register) in the test comment and coverage.md.
      Either outcome gets a `Ruling:` line.
- [ ] Settle T13f.7 (47 vs 48 lines) by counting the real output.
- [ ] Full Python suite green on Coder; commit.

### Task 2: Creators and parts (W2)

Rows: T3.3, T3.4b, T3.5, T3.10, T10.3, T10.4, T10.5, T11.1, T11.2, T11.3, T11.5.
Files per the rows. `zoomIndicator()` returns the C++ item handle in Python. `selectedAxes` and `QCPAxis.linkSource`
are bound if the triage's evidence holds (it says the "not bound" reasons are stale); if binding one is unsafe, the
test shows why and the reason in the typesystem comment is corrected.

- [ ] Tests first for each row, red where they test behaviour.
- [ ] Fixes; full Python suite green on Coder; commit.

### Task 3: Linked axes and tickers (W3)

Rows: T13d.1, T13d.2, T13d.3, T13d.5, T13d.6, F6, F7, D5.
Files: `python/NeoQCPBindings/glue-axes.h`, typesystem axis sections, `python/tests/test_axes_tickers_bars.py`.
Final review Minors 9 and 10 are F6 and F7: `unlink()` and follower death drop the link callables; the release-order
comment says it relies on CPython's `tuple_dealloc` order, an implementation detail.

- [ ] Tests first: axis-dies-first, non-callable, None, forward without inverse, non-number return, re-entrant
      re-link (D5), `setTicker(None)`, ticker replacement, two axes sharing a ticker, `setKeyAxis(None)`.
      A test that exposes a bug turns its row into a code fix in `linkTo`.
- [ ] Fixes; full Python suite green on Coder; commit.

### Task 4: Data columns (W5)

Rows: T5.5, T5.9, T9.1b, T9.2, T13a.1, T13e2.4, F1, F11.
Split `glue-buffers.h` (942 lines) by responsibility first, in its own commit, with no behaviour change: the full
Python suite must pass with the same counts before and after. Then the rows, tests first.

- [ ] Split commit; suite counts equal.
- [ ] Row tests and fixes; full Python suite green on Coder; commit.

### Task 5: Input events, misuse reports, finalisation (W4)

Rows: T4.4, T5.6, T5.7, T12.6, F2, F9, F10, D3.
F9 is a C++ fix in `src/core.cpp`: `InputEventScope` restores the previous `currentInputEvent` instead of nullptr; it
gets a C++ test in `tests/auto` (nested scope) and a C++ suite run. F10: measure on Coder first (a mouse-move storm
with no Python slot). Change C++ only if the cost is measurable, and record the numbers in a `Ruling:` line either
way. F2: interval ids are read as int64 when the buffer is integer, or refused above 2^53 — pick the edge-case-correct
one. Final review Minor 8 (check-then-GIL window at finalisation): say in the `pythonIsGone` comment that it is
inherent to the limited-API approach. `glue-buffers.h` was split in Task 4: find code by grep, not by old line numbers.

- [ ] Tests first (C++ and Python).
- [ ] Fixes; C++ suite and full Python suite green on Coder; commit.

### Task 6: C++ misuse message for an empty span (W6)

Row: T4.1. `setRange(0,0)` is refused with "outside the bounds the axis can show", which is wrong for an empty span.
Give the empty span its own message at the three sites. C++ test first in `tests/auto`, then the Python test in
`python/tests/test_misuse.py`. C++ suite and Python suite green on Coder; commit.

### Task 7: Lifetime and ownership tests (W7)

Rows: T13a.5, T13e2.1, T13e2.2, T13e2.5, T13e2.7, T14.1. Run first to learn the real outcome; a test pins the
intended outcome, and a wrong outcome is a bug fixed in this task. Full Python suite green on Coder; commit.

### Task 8: Remaining Python tests (W8)

Rows: T2.1, T2.2, T7.1, T8.2, T12.3, T13c.3, T13c.4, T13f.4. Same rule as Task 7. Full Python suite green on Coder;
commit.

### Task 9: Example and picture helpers (W9)

Rows: T6.1, T6.2, T6.4, T6.5, T6.6, T7.2. T6.4 is fixed too even though the triage graded it NOT-A-DEFECT: a twin run
with `--png` and no file prints a usage line and exits 2, like `run.h` after T6.1. Full Python suite green on Coder;
commit.

### Task 10: Docs and comments (W10)

Rows: T1.2b, T13e1.1, T13e1.2, T13e1.3, T13e2.3, T14.2, the doc parts of T13f.1 and T13f.2, and the docs of
every behaviour changed in Tasks 1-9 (read `git log` since the plan's base). Sphinx build clean. Commit.

### Task 11: Verification runs (W11)

Rows: D1, T5.1, T7.3 on Coder: `ninja -n -C build-py` after a build prints no work; the wheel-size cost of the
key x value template instantiations measured (size of the extension, and with the instantiations counted); the
shiboken log read for the release "no type entry" warnings, each either fixed in the typesystem or explained.
Write the answers into the triage file's rows (status becomes SETTLED with the evidence) and commit.
D2, T1.3, T6.3, T14.4 can only be settled by the first CI run of the merge pull request; mark them
"settled on the merge PR" with what to read there.
