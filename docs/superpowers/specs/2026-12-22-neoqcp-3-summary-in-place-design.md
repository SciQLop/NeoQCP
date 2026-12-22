# NeoQCP 3.0: update a big graph's summary in place

Follows project 3 step 2 (data from worker threads). Status: draft, waits for approval.

## Why

A graph of 100 000 values or more is drawn from a summary (the L1 bins): the lowest and highest value of each column
in up to 100 000 equal slots of its key range. Any edit throws the summary away, and a job builds it again from all
the rows. An edit that comes before the job lands makes that job's result useless too. So in a fast stream:

- new rows show late: up to 2 s at 1 000 000 rows, only after the stream at 10 000 000;
- a graph with no older bins to keep can vanish: on a log key axis, zoomed in, or growing past the threshold;
- at 10 000 000 rows the GUI thread stops for up to 0.6 s, because each job makes the next edit copy all the rows.

A few new rows change a few slots. The work should follow the number of new rows, not the number of old ones.

## Goals

1. Rows appended in key order show at the next repaint, whatever the size of the graph.
2. The same with old rows removed from the front (a rolling window).
3. A streamed graph never vanishes.
4. The minima, maxima and gaps in an updated slot are the ones a full pass over its rows would give.

## Non-goals

- Rows that land in the middle or before the first row, `removeData(from, to)` and `removeDataAfter()` keep today's
  path: a job, and the old bins on screen until it lands.
- Viewed data (`viewData()`), user data sources, `QCPHistogram2D`, `QCPColorMap2`.
- Rows stored in blocks, and any merging or limit of the feed's queue.
- New public API. Nothing changes for the caller.

## Anti-goals

- A slower append on a small graph, or a slower `setData()`.
- Wrong values or gaps in the picture because of how the rows arrived. The slot edges may differ from the ones a
  `setData()` of the same rows would give, by less than a pixel: that is accepted.

## Approaches

| | Result | Cost |
|---|---|---|
| A. Show every finished job's result with the rows it read | rows one job late; still one full copy per job | small, more memory |
| **B. Update the summary in place (picked)** | rows at the next repaint; at most one copy, while the first job reads | medium, in the graph only |
| C. Store the rows in blocks, never copy | no stall; rows still one job late | large: every reader of raw rows changes |

Picked by the user on 2026-12-22. B removes the cause: neither the rebuild nor the race with it happens in a stream.

## Design

### The update

A pure function next to `buildL1Cache()`: it takes the summary, the source after the edit and what the edit did
(rows removed at the front, rows added at the end), and brings the summary up to date.

- **The grid is part of the summary:** the key of the first edge, the slot width, the number of slots and the key space.
  Slots are found from it, never from the present key range. A key on the last edge, or a repeat of the last key, stays
  in the last slot. A key past it opens slots of the same width.
- **Too many slots** (over twice the target of 100 000): neighbours are merged two by two until it fits. An odd count
  gets one empty slot at the end first. The new centres and edges come from the grid, whose width doubles. The number of
  merges is worked out from the distance in slots, as a double, before any array grows: a very far key neither
  overflows nor allocates much.
- **Gaps are stored as facts:** per slot, the largest finite gap ratio, and whether any row has a value. "Only NaN rows"
  is worked out from the two when the slot is read. Today it is stored as an infinite ratio, and a value that arrives
  later, or a merge, could not undo that.
- **Gaps on an append:** a row's ratio reads the two rows before it and the one after. An append can change only the
  ratio of the old last row, and only upwards. That row and the new ones are measured; the largest stays right.
- **Removed rows:** the slots before the first row left are dropped. The first row left has no ratio any more, and the
  second one's can go down. So the slots that hold these two rows are computed again from their rows. Row numbers kept
  for colours move down by the number of rows removed. A window that empties drops the summary.
- **Direction of each pair:** the pairs are stored in the direction the line travels, which depends on both neighbours.
  The changed slots and one on each side are ordered again; after a merge, all of them.
- The bins of a symlog key axis are equal in scale space; the same steps apply there.

### When it runs

- **A summary exists and the edit is one of the two kinds:** the rows are edited, the summary is updated on the GUI
  thread, and no job starts. The graph is not busy. The repaint is queued, so many appends in a row repaint once.
- **The graph has just passed the threshold:** its summary is built the same way, from nothing. 100 000 values are
  cheap to bin. So a growing graph needs no job and never has a frame without a summary.
- **More than 1 000 000 values to bin in one edit** (rows times columns, a first slot computed again included): the job
  path, as today. The limit is a constant, checked by the trial.
- **A job is reading the rows** (the first summary after `setData()`, or after an edit of another kind): the edit goes
  to a copy, once. No new job starts. The graph counts what was removed at the front and added at the end since the job
  began. When the job lands, its summary is updated with that, then used. An edit of another kind in the meantime
  makes the result useless, as today.
- **A staged source (deferred swap on)** follows the same rules: edits no longer restart its job, so it becomes ready.
  With no source staged, an append updates the displayed source and stages nothing. When a job reads the staged rows, the
  copy becomes both the staged and the owned source, and the job keeps the old one.

The source reports what an edit did: rows removed at the front, rows added at the end, or something else. An empty
append is no edit.

The count of what a job has missed belongs to that job. It is dropped with it, when: the data is replaced, an edit of
another kind comes, the key space or the coordinate system changes, or the swap is turned off with a source staged. A
swap moves the summary and its grid together with the rows they describe.

### Keeping the slots fine enough

A rolling window or a stretch of dense rows can leave far fewer slots than a rebuild would make. When there are fewer
than half as many, a job rebuilds the summary while the present one stays in use and goes on being updated. The new
one takes its place through the same catch-up. At most one such job runs at a time, and it costs one copy of the rows.

### What stays

`dataCommitted()` once per edit. A graph is busy only while a job runs for it. A graph outside a plot is updated the same way and repaints nothing. Colour values still go when the row count changes; a summary that
keeps row numbers goes on keeping them, and a job started for them catches up with them too. Exports use the summary that is
there. Only GUI-thread code touches a summary in use; a job only builds a new one.

## Tests

- Update against rebuild: random streams of appends and front removals (several columns, NaN values and runs, repeated
  keys, gaps, symlog, with and without row numbers for colours). The expected slots come from a plain loop in the
  test, with its own grid: count, centres, edges, minima, maxima, row numbers, gaps and direction.
- Merging (odd counts too), a far key, a repeat of the last key, a window that empties and fills again, a removal inside
  the first slot, one row at a time, a slot of NaN rows that then gets a value or is merged with one that has some.
- An edit of every kind while a job reads, swap on and off; each event that drops the count; a job that lands late.
- The graph on screen in every frame of a stream: log axis, zoomed in, and growing from empty past the threshold.
- No job starts during a stream. The rows are copied at most once.
- The full suites, ASan and the reference pictures. A plain `setData()` gives the same pixels as before.

## Success, measured

The stream of step 2 (1 000 rows every 20 ms for 5 s, fixed view) at 100 000, 1 000 000 and 10 000 000 rows, swap on and
off, with and without a rolling window: the line in every look, new rows in the look after each batch, and no pause of
the GUI thread above 50 ms once the first summary exists. `docs/limits.md` then loses its entries on late rows.

Known costs to measure in the trial: `std::vector` moves all the rows when it grows and when rows leave the front.
At 10 000 000 rows either may pass 50 ms. If so, the plan says what is done about it.

## Order of work

1. A trial, thrown away: the update function without the corner cases, wired into the append path, and the stream above.
   Go on only if the numbers hold.
2. The update function, with its tests against a full pass.
3. The append and removal paths, the catch-up after a job, the threshold.
4. The deferred swap, and the rebuild when the slots are too coarse.
5. Measurements and docs.

## Left to the builder

Names, how the source reports what an edit did, where the state of the catch-up lives, the exact value limit (after
the trial).
