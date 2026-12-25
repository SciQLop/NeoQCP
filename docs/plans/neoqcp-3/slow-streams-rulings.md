# NeoQCP 3.0 — two slow streams: rulings and results

Branch `feat/slow-streams`, from `aa624dd7`. Plan: `docs/superpowers/plans/2026-12-25-neoqcp-3-slow-streams.md`. Design:
`docs/superpowers/specs/2026-12-25-neoqcp-3-slow-streams-design.md`. It takes up R-18 and R-30 of
`summary-in-place-rulings.md`.

## What was slow

1. A rolling window of many columns. Each removal at the front moved the whole summary, 5 to 7 ms. The feed fell behind, and
   rows showed seconds late, later and later. All rows also waited for the first copy of 1.4 GB, made by one thread.
2. Python, the first append after `setData()` of sorted numpy arrays. The GUI thread copied the arrays row by row. The graph
   then took the copy as new data, so the line went, and a worker copied the rows once more.

## What was done

- The arrays of the summary know where they start. A removal at the front moves nothing.
- The copy that makes room is shared out over several threads, one per column.
- A graph takes over the rows it views. A feed waits for a worker's copy. A direct edit copies once. The line stays, and a new
  summary is made after it.

## Results

Release builds, Coder workspace (Xeon E5-2697 v2, 16 cores, GCC 16.2.1, Qt 6.12.0, Xvfb, no GPU), 2026-12-25.
"Before" is `aa624dd7`. "After" was measured on `a1722cba`. The commits after it are not on
the paths timed here. Streams: 1000 rows every 20 ms for 5 s, 3 runs each, before and after in turn.

| Target of the design | Before | After | Met |
|---|---|---|---|
| 16 columns, window: median at most 1.25 times the one without a window, 1 000 000 rows | 1.18 to 1.53 s, against 0.16 to 0.18 | 0.14 to 0.16 s, against 0.16 to 0.18 | Yes |
| The same at 10 000 000 rows | 2.1 to 2.3 s, against 0.17 to 0.19 | 0.14 s, against 0.15 to 0.16 | Yes |
| No growth: the last 50 batches not later than the 50 after the first copy, 10 000 000 rows | never seen on screen | medians 128 to 142 ms, against 140 to 148 | Yes |
| The same at 1 000 000 rows | never seen on screen | medians 145 to 166 ms, against 122 to 152 | **No** |
| The first wait, 16 columns, 10 000 000 rows, at most 60 % | 1.36 to 1.50 s | 0.30 to 0.34 s | Yes |
| `removeDataBefore()` of 1000 rows, 16 columns, 10 000 000: median at most 0.7 ms, worst at most 11.5 | 4.9 / 6.6 ms | 0.025 / 0.045 ms at most | Yes |
| Python feed, first append: pause at most 25 ms over the control's, 1 000 000 rows | 41 to 45 ms in all | 6 to 15 ms over | Yes |
| The same at 10 000 000 rows | 416 to 463 ms in all | 14 to 31 ms over | **No**, in 1 of 3 runs |
| Python feed: no look without a line | 3 looks per run | 0 | Yes |
| Python, direct first `addData()`, 10 000 000 rows, at most 0.2 s | 0.56 to 0.59 s | 0.09 to 0.12 s | Yes |
| One column, all cases of the last round: no worse | | see below | Yes, on the whole |
| Benchmarks: no row more than 5 % slower | | two rows 6 to 12 % slower at first, then repaired | Yes |

- **Growth at 1 000 000 rows.** The last 50 batches were later than the first 50 after the copy in all 3 runs, by 10 to 44 ms in
  the median. Runs of 10 s did not run away: their medians stayed under 0.19 s in every group of 50 batches.
- **The Python pause at 10 000 000 rows.** Seven more runs gave 11 to 25 ms over the control, and one 44 ms. So 2 runs of 10
  were over. The longest pause was 62 ms. The looks ask `canProduceContent()`; they do not read pixels.
- **One column.** 72 runs of the spec's streams and 48 longer or extra ones, before and after. No look without a line. Over all
  cases, the median delay over the control went from 6.4 to 4.5 ms, and the longest pause over the control from -1.8 to 1.6 ms.
  The longer ones: 4.7 to 7.1 ms, and -0.9 to 0.8. In the cases at 10 000 000 rows the first rows came sooner. 32 figures
  were better in all three runs, 16 worse in all three. Among the worse ones: a stream that starts right after a staged
  `setData()` at 1 000 000 rows had its first rows at 224 to 238 ms, against 218 to 221.
- **Benchmarks.** All rows, 3 rounds. Seven rows were over 5 %. Five of them were at -3 to +1 % after 15 rounds. Two stayed:

  | Row | 3 rounds | 15 rounds | 25 rounds |
  |---|---|---|---|
  | `QCPColorMap2_ResamplePanSequence` | +15.4 % | +7.6 % | +11.8 % |
  | `QCPColorMap2_ResampleWideParallel` | +15.8 % | +6.7 % | +6.2 % |

  The cause was one include. `resample.cpp` had `inner-pool.h` in place of `graph-resampler.h`, and GCC 16 then made other machine
  code from the same loops. With the old library and only that one object file swapped, the times followed the object file. The
  include is back, with a comment. 16 rounds after that: -1 % and +3 %, within the noise. The two loops in functions of their
  own did not help enough: their speed still hung on the rest of the file.
  The GraphZoom row, `QCPGpu_GraphZoom1M`, is at -0.5 %.
- **For the colour map step.** `QCPColorMap2_ResampleWideParallel` takes about 450 ms, and 235 when malloc keeps its memory between
  runs. The rest is the cost of fresh pages for the buffers of each resampling.
- **ThreadSanitizer** (`TestMultiDataSource`, `TestDataFeed`, `TestMultiGraph`, `TestPipeline`, Qt's hand-offs declared): no
  race in the library. Every report left is inside Qt. A build with a race put in on purpose was caught.
- **The catch-up when the new summary lands.** Python, 10 000 000 rows of one column, rows appended while the job runs, no
  window shown. The pause on the GUI thread was 28 to 29 ms with 200 000 rows, 40 to 43 with 1 000 000, 52 to 54 with
  2 400 000 and 76 to 78 with 5 000 000. A turn of the same program with nothing to catch up took up to 32 ms. So it is about
  2 ms per 250 000 values, not the 10 ms that was estimated.

## Rulings (what, why, cost if wrong)

- Ruling 1: the design was not shown to the user before the build. The user said to go on. The choices are in the design, open
  to change. Cost: rework on a branch that is not pushed.
- Ruling 2: the targets are the builder's, from the limits of the last round and a trial. Cost: another target, no other code.
- Ruling 3: a copy of a source that was staged at its start is taken over where that source is now; it may have been shown.
  Dropping it would copy twice. Cost: nothing, the rows are the same.
- Ruling 4: a copy of the displayed rows is dropped when another source is staged meanwhile. Edits go to the staged one, so
  the copy would serve nobody. The design's sentence was changed, not the code. Cost: one more copy.
- Ruling 5: running out of memory on the GUI thread, in the old path that follows a failed copy, stays as before. There is no
  memory for a second copy of the rows at all, and every direct `setData()` ends the same way. Cost: a `try`/`catch` in the
  bindings.
- Ruling 6: after a take-over the graph asks for a new summary and shows the present one until it lands. The caller may have
  changed values in place, and the first edit showed them before. Cost: one job on a worker that nobody needed, per
  `setData()` and first edit.
- Ruling 7: a column of a room copy that finds no free inner thread is copied by the calling thread. A direct edit must not wait
  behind other graphs. Cost: a slower copy while the pool is busy.
- Ruling 8: one room copy per graph at a time, also when its rows are replaced meanwhile. A stream of `setData()` and
  `addData()` would else pile up copies of all rows. Cost: rows right after such a `setData()` show later by the rest of one
  copy, 0.2 to 0.5 s at 10 000 000 rows.

- Ruling 9: the end of Python waits at most 5 s for workers that still use it. Without a limit, a program that forks at the
  wrong moment would hang. Cost: such a program can still crash while it ends.
- Ruling 10: the colour map's speed is repaired by the include, not by new loops. The next step works on the colour map anyway.
  Cost: another change to `resample.cpp` can bring the slowdown back; the benchmark shows it.

## Decisions of the take-over

- D1: a copy of the displayed rows is dropped when another source was staged meanwhile (Ruling 4). Cost: one more copy.
- D2: for few rows the feed's request copies nothing; the direct copy that follows does it at once. Cost: a few rows are copied
  on the GUI thread.
- D3: a staged source signals `dataCommitted` at its commit, not at the take-over. Nothing on screen changes before. Cost: a
  listener that expects a signal at the take-over hears it later.
- D4: the graph empties the copy when it takes it. Rows that two can see would be copied again by a removal, on the GUI thread.
  Cost: none known.
- D5: a small copy, or one with a single inner thread, is made on the calling thread. It then does not wait for a busy pool.
  Cost: one thread for a copy that several could make.
- D6: "a direct `addData()` moves the rows once" is tested in C++, because Python cannot see where the rows are. Cost: the
  Python path has no test of its own for it.

## Not checked

A machine with a GPU, MSVC, GCC 14, Clang 17, macOS, WebAssembly. The catch-up with several columns.
