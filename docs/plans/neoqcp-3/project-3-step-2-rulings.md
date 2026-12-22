# NeoQCP 3.0 — project 3 step 2 rulings and deferred items

Project 3, step 2: data from worker threads. Branch `feat/project-3-step-2`, `fa8d7951..a46e0e3b` (not pushed). Plan:
`docs/superpowers/plans/2026-12-22-neoqcp-3-project-3-step-2.md`. Design:
`docs/superpowers/specs/2026-12-20-neoqcp-3-project-3-data-threading-design.md`.

Every task was implemented and reviewed separately, then the whole branch was reviewed once. Builds, suites and
the benchmark ran on the Coder workspace `neoqcp`. Reference pictures were checked locally (they depend on fonts).

## What step 2 delivered

- Feeds: `graph->feed()` and `histogram->feed()` return a small object that any thread may keep and call. Its calls
  run later on the plot's thread, once each and in order. After the plottable left the plot they do nothing.
- The queue is drained in turns of at most 10 ms, so a worker that never pauses cannot freeze the window.
- The same feeds in Python. They take numpy arrays, and copy them before the call returns.
- `graph.addData()` in Python takes blocks of numpy columns.
- An append copies the existing rows only while a started job reads them.
- A job dropped with its old plot starts again in the new one (`QCPPipelineScheduler::serial()` is new and public).
- An example, `examples/user-code/streaming`, its Python twin, and the pages on threads and feeds.

## Results

All at a46e0e3b (passed / failed / skipped):

| Suite | Result |
|---|---|
| C++, Coder | 6245 / 0 / 169; 9 of 9 meson tests |
| C++ with ASan, Coder | 6245 / 0 / 169, no report |
| Python, Coder | 1482 / 0 / 12; an earlier run had 1481 / 0 / 13, the extra skip was not identified |
| Local Xvfb with reference pictures | 6409 / 0 / 5 |

- The clang syntax check is clean on the changed files; `tests/cmake/check-sources.py` passes.

- Benchmark at 6705d3ee against fa8d7951, release trees, medians of three runs, 94 rows. Four rows were 5.5 to 8.8 %
  slower at first; five more runs of each put them between -1.6 % and +3.4 %. This is noise.
- 1000 queued appends of one row on a graph of 1M rows take 49 ms (event loop included). Before the branch, an append
  made during a resampling job copied the whole graph.
- Longest pause of the window with a Python worker that never pauses: 5 to 6 s before the 10 ms budget, 44 to 164 ms
  after it.

## Differences from the design

- The design has one queue per feed and a receiver owned by the plottable. The code has one queue per plottable and
  posts to the application. The plan ruled on both: calls from several feeds of one plottable keep one order, and
  nothing is posted to an object that may be dying.

## Rulings (what, why, cost if wrong)

- R-1: every call that waits behind a dialog is run by the dialog's event loop, and an empty call ends a drain. The
  plan's `std::deque` became a `std::list` with an end mark. Cost: none.
- R-2: a queued call reports misuse under its own name, not under the name of the call that was running. Cost: a wrong
  name in a report.
- R-3 (added task): an append copies the rows only while a started job reads that very source. Without it, 1000 queued
  appends on 1M rows froze the window for 18 s. Cost: one commit to revert.
- R-4: a further speed-up of appends (beaa3228) was outside the brief and was kept. It is its own commit.
- R-5: a graph moved to another plot while its job was queued never resampled again. Older than the branch, fixed here.
- R-6: the scheduler is known by a serial number, not by its address. A new scheduler can get the address of the dead
  one, and the graph would then wait for ever. Cost: one small public getter.
- R-7: an append of one row to 1k rows went from 0.59 to 0.94 us. Accepted: it buys drawing the columns first added to
  an empty source. Cost: invisible at any frame rate.
- R-8: the drain has a time budget of 10 ms. This neither limits the queue nor merges calls, which were both ruled out.
  Memory still grows when the worker is faster than the plot; the docs say so. Cost: one small commit.
- R-9: `graph.addData()` in Python takes what the feed takes. It now raises `ValueError` on unequal lengths and
  `TypeError` on booleans. Cost: scripts that relied on the old behaviour change.
- R-10: the small diffs of 2c and the docs fixes were read by the controller in place of a second
  review agent. The final review covered them again.
- R-11: late rows (see the open question) are measured and documented, not fixed. A result for older rows cannot be
  drawn with newer rows without a design. Cost: a known limit stays, with the default settings too.
- R-13: the line that vanished during a fast stream is fixed after the one planned fix round: the code contradicted
  itself, it was not a design choice. Cost: one commit to revert.
- R-14: a data-range selection on a big graph showed nothing, or the wrong rows (since a11631b0). Fixed here, own commit.
- R-15: the controller read the last fix commits (3fda5d32, a46e0e3b) in place of another review agent.
- R-12: the final review ran before the last full suites, because its fixes needed them again anyway. Cost: none.

## Open question for the user

A graph of 100 000 values or more is drawn from a summary that a job computes. Each append makes the running job
useless, so with appends faster than the job, new rows wait. Measured at 0e987523 with 1 000 rows every 20 ms for 5 s,
three runs, longest time without new rows:

| Rows | Default | Deferred swap on |
|---|---|---|
| 100 000 | 0.5 to 1.0 s | 3.1 to 3.8 s |
| 1 000 000 | 0.4 to 2.0 s | 0.5 to 5.0 s |
| 10 000 000 | the whole stream | the whole stream |

Some graphs have no old summary to keep and can still vanish when another plottable shares their layer: on a log key
axis, zoomed in to a few thousand rows, or growing past 100 000 values during the stream (`docs/limits.md`).

Proposed: show the result of every finished job together with the rows it was made from, until a newer one lands. It
would cover both. It needs a design: at 10 000 000 rows the copy of the rows made by an append also has to go.

## Deferred

- An export made before the summary is ready computes it and drops it. The picture is right, but slower to make.
- `setDeferredDataSwap(false)` in the middle of a stream can blank the line for a moment.
- A selected range that falls between two vertices of the summary draws nothing, for example one clicked row.
- `addData()` refuses numpy blocks on `QCPBars`, `QCPCurve`, `QCPErrorBars`, `QCPFinancial`, `QCPStatisticalBox` and
  `QCPPolarGraph`.
- A job that throws leaves its pipeline busy. Its rows are also copied once more than needed at the next append.
- A misuse report of a refused Python append carries the generated name `Sbk_QCPGraphFeedFunc_addData`.
- A direct call made inside a nested event loop carries the outer call's name in a report (existing rule).
- `smallCallsAreNotCopiedUnderTheLock` can hang if a standard library changes; the suite's time limit fails it.
- A 2-D ctypes array is read as a list of columns, like a list of lists.

## Not checked

ThreadSanitizer, MSVC, GCC 14, macOS, Python 3.12, the Sphinx site, and the third-party array tests under ASan. The CI
covers the compilers after a push.
