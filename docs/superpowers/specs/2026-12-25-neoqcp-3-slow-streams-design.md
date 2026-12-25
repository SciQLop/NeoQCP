# NeoQCP 3.0 — two slow streams

The user agreed on 2026-12-24 to look at two cases that the summary in place left slow (R-18 and R-30 in
`docs/plans/neoqcp-3/summary-in-place-rulings.md`), and asked on the same day to go on without a stop. The choices here are therefore the
builder's, open to change.

## What goes wrong

**1. Many columns in a rolling window.** 16 columns, 10 000 000 rows, 1000 rows every 20 ms, the oldest leave: rows show 2 to 3 s late, and later
and later. At 1 000 000 rows it happens in one run of three.

1. A removal at the front moves every array of the summary: 40 MB, 5 to 7 ms.
2. A feed runs its queue in turns of 10 ms, so about two batches between two frames.
3. A frame with 16 lines takes 90 ms in software. Four or five batches arrive in that time.
4. The queue grows.

Before that, all rows wait 1.4 to 2.1 s for the first copy to a block with room: 1.4 GB, copied by one thread.

**2. Python, the first append after `setData()` of sorted numpy arrays.** The graph views such arrays. The first append or removal

1. copies them on the GUI thread, row by row, through virtual calls: the window stops, 45 ms at 1 000 000 rows and 0.47 s at 10 000 000;
2. installs the copy as new data: the summary goes, and the line with it until a job lands, though no row changed;
3. waits for a worker to copy the same rows again, for the room.

## Goals

- 16 columns in a rolling window are as quick as without the window, at 1 000 000 and at 10 000 000 rows. The delay does not grow.
- An edit through a Python feed after a viewed `setData()` stops the window no longer than any append of a feed: 25 ms over the control's pause.
- The line never disappears for a copy of the same rows.
- A direct edit in Python (`graph.addData()`, `removeData…()`) after a viewed `setData()` still copies at once, because the rows must be there when it
  returns. It copies once, by column, and not twice.

Not goals: drawing 16 lines faster; no wait at all before the first append; C++ `addData()` on viewed data, which stays refused; any new public API.

## Approaches

**Rolling window.** Three ways:

- *Longer turns for the feed.* The queue drains, but the window stops longer. It hides the cost.
- *An offset in `RowSummary`.* Cheap, but every reader of the arrays has to add it, and one that forgets draws wrong bins.
- **Arrays that know their own offset (taken).** A small container with the part of `std::vector`'s interface that the summary uses. Readers do not
  change. A trial on this machine: worst delay after the start 100 to 121 ms, from 232 to 333 ms, at 10 000 000 rows.

**First append.** Three ways:

- *Only copy faster on the GUI thread.* Still a pause of 0.13 s at 10 000 000 rows, and the line still goes.
- *Copy at `setData()`.* No pause later, but it doubles the memory of every graph that never grows.
- **The copy for the room reads the viewed rows (taken).** The worker's copy that a feed waits for anyway takes its rows from the view. One copy, off
  the GUI thread.

## Design

### Arrays with a free front

`qcp::algo::SlotArray<T>`, in a header of its own. `eraseFront(n)` moves the start only. Growing uses the space behind; when there is none, and at least a
quarter as many entries are free in front as there are entries, these move to the front. Otherwise the array takes a larger block.
So each new entry pays for about four moves at most, however long the stream. Every array of `RowSummary` is one. Equality, iteration, `data()`, `size()`, `operator[]`,
`front()`, `back()`, `resize()`, `reserve()` see the live entries only. Entries that `resize()` adds are zero, also where erased ones were.

A new summary keeps room for twice its slots, at most 250 000 (it was 200 000): a summary with the most slots then has a quarter of them free, and a
window does not allocate on the GUI thread. The figures for the memory in `docs/limits.md` follow: 5 MB per graph, 4 MB per column, 8 with row numbers.

### A copy with room, from any rows, by several threads

`RoomCopy` can read any `QCPMultiDataSource`, not only a growable one. It copies raw columns directly when the source gives them, and through `valueAt()`
otherwise. The columns are shared out over the inner pool (`innerPool()`, `QCPPoolJoin`; both move to a header of their own so that the row
code can use them). A column that finds no free thread there is copied by the calling thread: the copy of one graph never waits for the work of
another. One thread in WebAssembly, as for the resampler. A failed column fails the copy, as today: a copy has a buffer only once every column is in it.
A copy of viewed rows also checks that the keys are finite and sorted. If they are not, it fails.

### The graph takes over the rows it views

Internal functions of `QCPGraph`, reached from the bindings through `qcp::detail`, like `waitForRoom()`:

- `waitForOwnRows(rows)` for a feed: when the source an edit applies to (the staged one, else the displayed one) is not the graph's own, a worker makes the copy with
  room for `rows`, and the feed is held. When the copy is there, the graph takes it over and releases the feed. Few values (the limit of
  `movesOnTheSpot()`) are copied at once instead. Then `waitForRoom(rows)` as today.
- `ownRowsNow(rows)` for a direct edit: the same copy on the calling thread, with room for `rows`, then the same take-over. False when the copy failed.

Only the Python bindings call them: every append and removal of a Python feed asks the first, every append and removal of a Python graph the second. In C++, an
edit of viewed data stays refused, through a feed too.

Taking over replaces the source. The rows are the same ones, so these stay: the bins, the colour values, the selection, and a job that runs on the
viewed rows: what a job says it has read is the number of rows for every source, not only for a growable one. The new source gets the gap threshold
that the graph has at that moment.

The summary may be old: the caller may have changed the viewed values in place since a job read them, and nobody told the graph. So the graph asks for
a new summary of the rows it now owns. It keeps the present one, and with it the line, until that job lands, and rows that come meanwhile are followed
as during any job. The new summary then replaces the old one, whichever knows more rows: it first reads the ones it has missed. When the job
gives none, the old one goes all the same and the raw rows are drawn. A job from before may land in between, but it does not have the last word. An
export does not wait: it makes its own summary. The graph asks at the end of the edit that needed the rows, not before: a job shares the rows, and a
removal would have to copy them. When no edit follows, it asks in the next turn of the event loop. It does not ask when it draws its raw rows, nor
when it has too few for a summary, before the edit or after it: there is no job then, and rows that come later must not wait for one. Another source,
or a summary read at once from all the rows, ends the wait for the new one. It does not ask after the copy of a growable source, whose snapshot nobody
can change.

`dataCommitted` is emitted, once, as for every source that is installed, before the edit that waited for it.

The graph takes the copy over where the copied source is at that moment, staged or displayed: a staged one may have been shown meanwhile. When it is
neither any more, the copy is dropped. A copy of the displayed rows is dropped too when another source is staged meanwhile, because edits go to the
staged one then. The feed is released in every case. If the copy failed, that source is not copied by a worker again, and the edit goes the old way: `setData()` with the rows, on the GUI
thread, which sorts them or refuses them.

The viewed arrays are let go as soon as no job reads them. The graph's last hold on them ends on a worker, in the direct case too: letting go of a numpy
array takes the Python lock. After a failed copy it is otherwise: the old way's `setData()` lets go of the viewed arrays on the plot's thread, as
`setData()` over a view always does.

A graph that refuses appends (`QCPWaterfallGraph`) copies nothing, as today.

## Measured success

On the Coder workspace, release, the streams of `tests/perf/graph-stream.cpp`, 3 runs each, against `aa624dd7`:

| Case | Target |
|---|---|
| 16 columns, window, 1 000 000 and 10 000 000 rows | median delay at most 1.25 times the one without a window in the same session; no growth: the last 50 batches are not later than the 50 after the first copy |
| The first wait, 16 columns at 10 000 000 rows | at most 60 % of today's |
| `removeDataBefore()` of 1000 rows, 16 columns, 10 000 000 rows | median at most 0.7 ms (7.0 today), worst at most today's 11.5 |
| Python feed, first append after a viewed `setData()`, 1 000 000 and 10 000 000 rows | longest pause at most 25 ms over the control's; no look without a line |
| Python, direct first `addData()` | at 10 000 000 rows at most 0.2 s (about 0.47 today) |
| One column, all cases of the last round | no worse than before, within the noise of three runs |
| Benchmarks | no row more than 5 % slower |

Reference pictures and guide pictures do not change.
