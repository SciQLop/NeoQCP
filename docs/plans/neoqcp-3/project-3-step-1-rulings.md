# NeoQCP 3.0 — project 3 step 1 rulings and deferred items

Project 3, step 1: the data core. Branch `feat/project-3-step-1`, `305720dd..80465844` (not pushed). Plan:
`docs/superpowers/plans/2026-12-20-neoqcp-3-project-3-step-1.md`. Design:
`docs/superpowers/specs/2026-12-20-neoqcp-3-project-3-data-threading-design.md`.

Every task was implemented and reviewed separately; the controller wrote this file at Task 6. Builds, suites and
the benchmark ran on the Coder workspace `neoqcp`. Reference pictures were checked locally (they depend on fonts).

## What step 1 delivered

- Keepers: `qcp::Keeper`, `qcp::keep`, `qcp::unowned` and `qcp::owns_storage` (`src/datasource/keeper.h`). Every
  non-owning data path takes a keeper, so no buffer is freed under a plot.
- Sizes: `qsizetype` through the data source interfaces, with one checked conversion at each `int` boundary. A
  size above `INT_MAX` is refused with a misuse report, never truncated (`docs/limits.md`).
- New data signal: `dataCommitted()` on `QCPPlottable`; `dataChanged()` is internal.
- Threads: one shared, leaked outer thread pool whose idle threads exit (`src/datasource/pipeline-scheduler.cpp`).

## Results

- Coder C++ suite at 80465844: meson 8/8 OK; auto-tests 6082 passed, 0 failed, 169 skipped (86 classes).
- Coder Python suite: 1324 passed, 12 skipped. Baseline at c763f138 was 1322 passed, 12 skipped.
- Local Xvfb (`build-qt612`): meson 8/8 OK; auto-tests 6246 passed, 0 failed, 5 skipped (86 classes). Reference
  pictures and doc snippets are green.
- Examples and auxiliaries: `ninja -C build -j 16` at HEAD builds every example and test target.
- clang `-fsyntax-only` is clean on all 36 `.cpp` files changed in `305720dd..80465844` (flags from
  `build-qt612/compile_commands.json`). `tests/cmake/check-sources.py` passes ("the file lists match").
- Benchmark A/B on Coder, target `tests/benchmark/qcp_benchmark`, median of two runs, 94 rows measured and 20 GPU
  rows skipped offscreen:

| Benchmark | 305720dd (ms) | HEAD (ms) | Change |
|---|---:|---:|---:|
| QCPBars_Zoom10k | 13.500 | 14.350 | +6.3% |
| QCPColorMap2_ResampleFloat | 297.000 | 282.000 | -5.1% |
| QCPColorMap2_ResamplePanSequence | 305.500 | 278.000 | -9.0% |
| QCPGraph_AddDataAtBeginUnsorted | 35.000 | 32.000 | -8.6% |
| QCPItems_Click100 | 0.044 | 0.041 | -7.9% |
| QCPItems_Click10k | 0.185 | 0.195 | +5.4% |
| QCPItems_Zoom10k | 1.705 | 1.600 | -6.2% |
| QCPPlots_Stack8_Aligned_Replot | 0.485 | 0.450 | -7.2% |
| QCPSpans_Pan100 | 8.650 | 9.250 | +6.9% |

Three rows are slower than 5% at HEAD: `QCPBars_Zoom10k` (+6.3%), `QCPItems_Click10k` (+5.4%) and
`QCPSpans_Pan100` (+6.9%). Their two raw runs overlap at base and at HEAD (bars 13.0/14.0 vs 16.0/12.7; click10k
0.18/0.19 vs 0.20/0.19; spans 8.8/8.5 vs 9.6/8.9), so they look like run noise, not a regression. The benchmark has
no CPU binning row; the histogram rows it has are GPU-only and skipped offscreen. Nothing was fixed here: the brief
asks the controller to report slowdowns, not to hide them.

## Rulings (what, why, cost if wrong)

- P-1 (pre-flight, Task 2): Task 2 introduces `qsizetype` only where its new signatures need it; Task 3 owns every
  other size change. Why: avoids a half-widened Task 2. Cost if wrong: small rework in Task 3.
- R-1 (Coder trees): the Coder C++ tree is `build` (configured for `/home/coder`), not `build-qt612` (a stale local
  copy). `meson test` runs through `.venv-py/bin/meson` (1.10.2). The plan named the wrong tree. Cost if wrong: none;
  the build matches the memory note.
- R-2 (benchmark): the benchmark A/B runs once at Task 6 for the whole step. It compares
  `build/tests/benchmark/qcp_benchmark` at HEAD against 305720dd in the same tree, rebuilt from an exported source.
  Why: `build-rel` is unconfigured and nobody may run `meson setup`. Cost if wrong: a regression is found later and
  attributed to the step, not to a task.
- R-3 (indices): indices reaching `QCPDataRange`/`QCPDataSelection` (`int`, public 2.x type) go through a checked
  conversion and are refused (no selection, no hit) beyond `INT_MAX` rows. Graph-internal index fields
  (`findBegin`/`findEnd`, colour row table, fill `sourceRow`, error-bar/tracer row) widen to `qsizetype`.
  `QCPDataRange` widening is deferred (public API, project 4), and `docs/limits.md` says selection stops at `INT_MAX`
  rows. Why: the spec forbids silent truncation; a ceiling with a report is allowed. Cost if wrong: `QCPDataRange`
  is widened later anyway.
- R-4 (wasm): the `Q_OS_WASM` branch of the shared pool (Task 5, `src/datasource/pipeline-scheduler.cpp`) is not
  compiled anywhere. There is no wasm tree on Coder, `meson setup` is forbidden, and `pages.yml` runs on main only.
  It was reviewed by reading only. The maintainer is offered two options: run `workflow_dispatch` on `pages.yml` on
  the branch after a push, or make a one-off wasm tree with their OK. Cost if wrong: a wasm compile error is found
  when 3.0 reaches main.

## Deferred minors

- `src/datasource/keeper.h:30` and `:47`: the misuse text is duplicated (Task 1).
- `src/datasource/row-major-multi-datasource.h`: the row-major constructors repeat the "reset to empty" block three
  times; `qcp::checkedInt` gives a wrong message for values below `INT_MIN` (Task 3).
- `src/plottables/plottable-colormap2.cpp`: a refused colour-map frame reports misuse on every resample (Task 3).
- `src/datasource/graph-resampler.h`: the bin vectors doubled from 4 to 8 bytes per element (`std::vector<qsizetype>`
  in place of `int`); the benchmark has no CPU binning row to measure it (Task 3).
- `tests/auto/test-pipeline/test-pipeline.cpp`: the histogram half of `dataCommittedNotForAPan` may pass vacuously.
  There is no test that `addData` while pending keeps the pending source, nor that data changing during a running
  job is safe; `src/plottables/plottable-waterfall.cpp:250-262` has a comment describing the deleted re-stage branch
  (Task 4).
- `src/plottables/plottable-colormap2.cpp` and `src/plottables/plottable-histogram2d.cpp`: `setDataSource(nullptr)`
  sends no `dataCommitted`; the waterfall style setters in `src/plottables/plottable-waterfall.cpp` do send
  `dataCommitted` (undocumented) (Task 4).
- `src/datasource/pipeline-scheduler.cpp`: `setMaxPipelineThreads` lives here, not in `src/core.cpp`; raising the
  count does not kick queued jobs (they start at the next completion); on wasm `maxPipelineThreads()` reports 3
  until pre-start finishes; the new test relies on `<future>` including `<thread>` (Task 5).

## Final review (Opus) and its fix wave

The final review found two real bugs and two weak tests. One fix wave (d680b30f..e1fb3843, six commits) fixed them.
A scoped re-review found all nine items addressed. C++ 6083 passed, 0 failed, 169 skipped; Python 1324 passed.

- A 2-D histogram exported while binning lost its `dataCommitted()`. The export now announces the data once.
- Clicks and wheel steps on a graph over `INT_MAX` rows sent a misuse report each time (a debug build aborts).
  Ruling R6: hit tests refuse such a graph silently. Explicit selection calls still report. `limits.md` says so.
- The colour map clamps its image size in `qsizetype`, so a pan never reports misuse on a worker thread.
- The histogram half of the "no signal for a pan" test could not fail. It now toggles a log scale and changes bins.
- Cleanups: the unused `dataChanged()` of the colour map and 2-D histogram are gone; a finished job releases its
  source and keeper at once; each source declares its keeper before the views it guards; two wasm warnings fixed.

The test of a colour map wider than `INT_MAX` took about 84 s and 268 MB. That is the cost of a view that
really shows that many columns. The size clamp is now `qcp::algo2d::resampleExtent`, tested directly.

## Not verified

Verified later: the library, `Q_OS_WASM` branch of the shared pool included, compiles for
WebAssembly (Qt 6.12.0 wasm_multithread, Emscripten, a one-off tree on Coder). Clang flagged one
unused overload, `shiftIndices` for `QVector`; it is gone. It was not run in a browser.
