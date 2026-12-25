# NeoQCP 3.0 — summary in place: rulings, results and deferred items

A big graph takes appended rows without a job and without a pause. Branch `feat/summary-in-place`, from `92e625f9` (not
pushed). Plan: `docs/superpowers/plans/2026-12-22-neoqcp-3-summary-in-place.md`. Design:
`docs/superpowers/specs/2026-12-22-neoqcp-3-summary-in-place-design.md`. It answers the open question of
`project-3-step-2-rulings.md`: rows that show late, and lines that vanish.

Every task was implemented and reviewed separately. Builds, suites and benchmarks ran on the Coder workspace `neoqcp`.
Reference pictures were checked locally (they depend on fonts).

## What it delivered

- The rows of a graph are in blocks that never move. A job reads a snapshot, which is free. An append writes behind it,
  and a removal at the front moves the first row only.
- A worker makes room for more rows before it runs out. A feed that finds none waits for it. A direct `addData()` copies
  the rows at once.
- The summary has slots of equal numbers of rows. One summary serves linear, log and symlog key axes.
- Rows appended, or removed at the front, update the summary on the GUI thread. No job runs in a stream.
- Work that fails on a worker no longer leaves a plottable busy for ever.
- `tests/perf/graph-stream.cpp` measures a stream from the outside: it reads the window from the X server.

## Results

Release builds, Coder workspace (Xeon E5-2697 v2, 16 cores, no GPU: every frame is drawn in software), 2026-12-24.
A control, a graph of 2000 rows fed the same way in the same window, ran before each case.

The streams of the design: 100 000, 1 000 000 and 10 000 000 rows, 1000 rows every 20 ms for 5 s, with and without a
window, linear and log, with and without the deferred swap, 3 runs each, 72 runs.

| Target | Result |
|---|---|
| The line is never missing | Met: 0 of about 62 000 looks |
| Every batch on screen within 100 ms | Met in these 72 runs: worst 98.8 ms, median 40 to 56. **Missed in longer ones**, see below |
| 250 ms for the batch a held feed delays, and those queued behind it | Met: worst 220 ms. 3 to 6 batches queue behind it at 10 000 000 rows. The design said "the one"; the user accepted the new wording with these figures |
| No pause over 25 ms longer than the control's | Met: worst +13.5 ms |

- **The 100 ms were missed by 3 of 6000 batches in streams of 10 s** at 1 000 000 rows: 103.3, 104.8 and 105.6 ms, in 3 of 12
  runs. Two software frames in a row took that time; NeoQCP's own part was 6 to 9 ms a frame. Not checked with a GPU. The user accepted it.
- The line was never narrower than its full width, in all these runs. On a linear axis that is a check of every look. On a log axis
  the full width changes during a stream and only the smallest one per run was kept, so a small loss could have been missed there.
- The room ran out again, after the first copy, at 100 000 rows with a window (twice) and at 1 000 000 (twice in 10 s).
  In the final round it did so at 10 000 000 rows too, at batches 950 and 3345 or so. Eight streams of 28 or 70 s: the
  batches around those moments showed within 59 to 75 ms, the worst of all those measured took 93 ms, no look was without a line, and
  no pause was over 13 ms longer than the control's. The delays were read for 500 batches around the first moment, and 400 around the second.
- A staged `setData()` with rows right behind it: the first rows took up to 254 ms. That includes the 200 ms of the swap.
- 16 columns, not a case of the design: 0.16 to 0.19 s median for appends, pauses up to 175 ms. A frame with 16 lines took about 90 ms to draw. See R-18.
- The version before (`4c601e26`), one column: 1.3 to 2.6 s median at 1 000 000 rows, 2.7 to 3.0 s at 10 000 000, pauses up to 622 ms.
- Benchmarks against `4c601e26`: no row is more than 5 % slower. Rows over 5 % at first were run again, 14 to 23 rounds; the largest left is
  `QCPItems_DragOne10k`, +3.9 %. Two rows first showed +120 %: the benchmark did not wait for the summary, and timed frames
  without a line. It waits now. The final round, against `f3c76c5e`: no row over 5 % slower.
- Suites, after the final round: C++ 6996 passed, ASan 6984, Python 1491, local with a GPU surface 7148, none failed. No reference picture changed.
- ThreadSanitizer, after the final round: no race in the library. Qt's own code is not
  instrumented, so its hand-offs between threads were declared to the tool by a small preloaded library. The reports left are inside Qt.
  A build with a race put in on purpose was caught.
- Four guide pictures were made again (big graphs, ink moved by at most one plot pixel). The other 90 are equal to the byte. The final
  round changed none of the 94.

## Rulings (what, why, cost if wrong)

The numbers are those of the work's ledger. A ruling that a later one replaced is told there.

- R-1: `installSource()` lost its choice of keeping the old bins: nothing called it any more. Cost: none.
- R-2: the tasks on threads and on the data path went to the stronger model, the pure update function to the lighter one.
  Cost: tokens.
- R-3: a job is made, with its snapshot, when it can start. A change that waits is a flag. A waiting snapshot would make
  every middle edit copy all the rows. Cost: a pipeline change that later tasks had to know.
- R-4: a benchmark row at +5.4 % was measured again with more digits. Over 5 % is a finding. Cost: time.
- R-5, with R-7: a summary has at most 200 000 slots, built or updated. With 100 000, a zoom at 1 000 000 rows was 25 % slower.
  Slots are "too large" from 8 times the size a new summary would have. Cost: up to twice the slots to read in a full view.
- R-6, with R-10: when an edge pixel of the view is empty, or the whole view, the nearest row outside is added, on every
  kind of axis. A line that crosses the view is drawn. Cost: one test changed, for a linear view that was empty before.
- R-8: views of 10 to 105 rows per pixel cost 12 to 56 % more for the bins alone, at most 0.15 ms a frame. Accepted: wide
  views are about twice as fast. Cost: invisible at any frame rate.
- R-9: suites run one at a time. The workspace restarted when two ran together. Cost: time.
- R-11: minor findings are fixed in the round that found them, and older bugs in their own commits. Cost: longer rounds.
- R-12: raw rows had the same thinning fault as the bins, with one row outside the view. Older, fixed here. Cost: one commit.
- R-13: the virtual `linesInData()` is always asked. A source of the user may thin its lines its own way. Cost: the graph
  joins the points outside the view itself.
- R-14: the fourth fix round on bands went to a fresh implementer. Cost: one more round.
- R-15: a gap at the edge of the view is marked, also when the edge is inside the gap. Cost: one commit.
- R-16: four older faults that an outside review found were fixed before the update function was built (task 2c). Cost: one
  more task.
- R-17: after a job that threw, the graph is not busy and draws its raw rows. The same request is not tried again, a waiting
  one starts, and one warning is logged. Cost: slow frames, where it was busy for ever.
- R-18: a rolling window moves every array of the summary at each edit. No offset into the arrays was added: every reader
  would pay for it. Cost: a graph with many columns loses a few milliseconds per edit.
  Measured with 16 columns at 10 000 000 rows: 7 ms per removal, 11.5 at worst; 5 and 9 at 1 000 000. In a window fed every 20 ms, with
  frames of 90 ms, the feed then falls behind: rows showed 2 s late and later. At 1 000 000 rows the median was 0.21, 0.32 and 1.7 s. Without the window, 0.18 s. The version
  before was slower still, with pauses of 2.7 s. **The user decided: looked at again in the next step.**
  Done: see `slow-streams-rulings.md`.
- R-19: a new summary keeps room for twice its slots, at most 200 000. The job pays, and memory that is not touched is free.
  Cost: real memory in WebAssembly, up to about 4 MB per graph and 3.2 MB per column, 6.4 MB with row numbers.
  Since then the reserve is at most 250 000: see `slow-streams-rulings.md`.
- R-20: an export made while a big block waits for its job makes a complete summary of its own. A printed picture without
  the last block would be wrong. Cost: tens to hundreds of milliseconds more for that export.
- R-21: rows appended after a big block wait for its job too: a summary describes consecutive rows. Cost: they are late by
  one job.
- R-22: 1000 one-row appends of a feed on 1 000 000 rows went from 24 to 26 ms, for the update of the summary. Accepted:
  that is 2 µs per append. Cost: invisible.
- R-24, with R-23, R-25, R-26 and R-27: a graph whose raw rows are on screen, or whose last job gave no summary, draws them
  until the next job lands. This also holds for an insert, and for a key axis that turns to or from symlog. A graph with
  nothing on screen that is still valid waits, blank, as after `setData()`. So 10 000 000 raw rows are not drawn by accident.
  Cost: slow raw frames in the first case, a blank for the length of one job in the second.
- R-28: two rare cases of the same state waited for the final round: they do not touch the feed. Cost: two
  known bugs lived some hours longer on an unpushed branch.
- R-29: all six minor findings on the held feed were fixed at once. One of them could stop a feed for ever. Cost: one round.
- R-30: in Python, `feed.setData()` with sorted arrays views them, and the first append after it copies them on the GUI
  thread. Left alone: viewed data is a non-goal of the design.
  Measured: 43 to 47 ms at 1 000 000 rows, 454 to 484 ms at 10 000 000. **The user decided: fixed in the next step.**
  Done: see `slow-streams-rulings.md`.
- R-31, with R-32: the wrong figures in the docs, every finding of the last review and the missing tests went into one final round.
  Cost: a longer round.
- R-33: four rare cases on screen stay as they are: the bins that a turn to or from symlog drops, `setDeferredDataSwap(false)`
  in the middle of a stream, and the two tasks of their own below. Cost: four known cases, none of them new.
- R-34: `QCPDrawnCore::drawnForAnotherRange()` and `dropRecording()` stay public. The class is internal, and no handle gives them.
  Cost: two names to hide before 3.0.
- R-35: when every row that the summary knows leaves at the front, right after a block of more than 250 000 values, the old line stays until
  the job lands, as after an edit in the middle. Cost: rows that are gone show for the length of one job.

## Deferred

The final round fixed the three known bugs that waited for it, and the faults that the last review found.
Two of the three tests called missing here existed already. The third, a source of the user that never makes its copy, was added.

A task of its own, older than this branch (one clicked row between the bins of a big graph, listed here before, is done):

- An export of a `QCPColorMap2` replaces the image on screen until the next job lands.

Later, or never:

- A graph drawn from its bins loses them when its key axis turns to or from symlog, until the job lands. Deliberate: the
  old bins do not hold in the new space (`docs/limits.md`).
- An append that the graph refuses waits for room first, and is reported once, after the wait.

## Not checked

A machine with a GPU for the streams, MSVC, GCC 14, macOS, WebAssembly beyond a syntax check, and leaks under ASan
(the workspace cannot). ThreadSanitizer does not check atomic fences, and does not see inside Qt. The CI has not seen the branch.
