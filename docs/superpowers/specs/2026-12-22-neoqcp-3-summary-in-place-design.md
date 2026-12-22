# NeoQCP 3.0: update a big graph's summary in place

Follows project 3 step 2 (data from worker threads). Status: approved on 2026-12-22, then
extended the same day after a trial ("always pick the full fix"): no pause at 10 000 000 rows, and the log key axis.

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
4. No edit of a stream stops the GUI thread for the time it takes to move all the rows.
5. A big graph on a log key axis is drawn from its summary too, streaming or not.
6. The minima, maxima and gaps in an updated slot are the ones a full pass over its rows would give.

## Non-goals

- Rows that land in the middle or before the first row, `removeData(from, to)` and `removeDataAfter()` keep today's
  path: a job, and the old bins on screen until it lands.
- Viewed data (`viewData()`), user data sources, `QCPHistogram2D`, `QCPColorMap2`.
- Rows stored in several blocks, and any merging or limit of the feed's queue.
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

The trial (throwaway, 2026-12-22) confirmed B: 0.05 ms per batch of 1 000 rows at every size, new rows on screen after
about 0.04 s. What was left at 10 000 000 rows was the moving of rows: 116 ms when the vectors grow, 18 ms for each
removal at the front, 134 to 148 ms for the copy made while a job reads. Two ways to remove it were compared:

| | Result | Cost |
|---|---|---|
| Edits wait while a worker copies the rows | no pause; `dataSource()` lacks rows for up to 0.2 s, for direct calls too | a list of waiting edits |
| **Rows in a shared buffer, readers hold a snapshot (picked)** | no copy because of a reader; room is made before it runs out | the owned source is rewritten inside |

## Design

### The rows

`QCPGrowableMultiDataSource` keeps its rows in one buffer per column, with room at the end. The source is a view of the
buffer: a first row and a count. Its public interface stays, and the rows stay contiguous.

- **A snapshot shares the buffer.** `clone()` costs nothing: it copies the view. A job always gets a snapshot, never the
  source the graph edits. So no edit has to ask whether a job is reading.
- **An append writes behind the last row,** where no snapshot looks, when the source is the one that wrote the buffer's
  last row and there is room. **A removal at the front moves the first row.** Neither touches a row a snapshot can see.
- **Any other edit** makes a new buffer when a snapshot shares it, and works in place otherwise.
- **Room is made ahead.** When less than an eighth of a big buffer is free, a worker copies the live rows into a new one
  with a quarter more room. The graph goes on appending to the old one. When the copy is ready, the rows added meanwhile
  are copied behind it, the source changes buffers, and the old one is freed on a worker. The same step gives back the
  memory of rows that left the front. Below 1 000 000 values the copy is made on the spot.
- **No room at all** happens on the first append after `setData()`, which takes the caller's vectors as they are, or when a
  stream outruns the copy. A feed's calls then wait for the copy: the queue is held, the order stays, and the rows show
  up to 0.2 s late, once. A direct `addData()` promises the rows are there when it returns, so it copies at once: about
  0.13 s for 10 000 000 rows. `docs/limits.md` says so and points to the feed.
- The copy belongs to the buffer it was made from. It is dropped when the graph is deleted, when its data is replaced,
  and when another edit has made a new buffer.

### The update

A pure function next to `buildL1Cache()`: it takes the summary, the source after the edit and what the edit did
(rows removed at the front, rows added at the end), and brings the summary up to date.

- **The grid is part of the summary** and never moves: the key of its first edge, the slot width, the key space, and the
  number of the first slot kept. Slots are found from it, never from the present key range. The first summary's last key
  sits on the last edge: that key and its slot are stored, and repeats of it stay there. A key past it opens new slots.
- **Too many slots** (over twice the target of 100 000): neighbours are merged two by two, paired by their number in the
  grid, whose width doubles. The number of merges is worked out from the distance in slots, as a double, before any
  array grows: a very far key neither overflows nor allocates much.
- **Several columns:** each column has room for more slots, so that adding one moves nothing.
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
  cheap to bin (4 to 10 ms). So a growing graph needs no job and never has a frame without a summary.
- **More than 250 000 values to bin in one edit** (rows times columns, a first slot computed again included): the job
  path, as today. 250 000 values take about
  10 ms; 1 000 000 took 41 ms in the trial.
- **A job is reading** (the first summary after `setData()`, or after an edit of another kind): the edit is made at once, the
  job keeps its snapshot, and no new job starts. The graph counts what was removed at the front and added at the end
  since the snapshot was taken. When the job lands, its summary is updated with that, then used. An edit of another kind
  in the meantime makes the result useless, as today.
- **A staged source (deferred swap on)** follows the same rules: edits no longer restart its job, so it becomes ready.
  With no source staged, an append updates the displayed source and stages nothing.

The source reports what an edit did: rows removed at the front, rows added at the end, or something else. An empty
append is no edit.

The count of what a job has missed belongs to that job. It is dropped with it, when: the data is replaced, an edit of
another kind comes, the key space or the coordinate system changes, or the swap is turned off with a source staged. A
swap moves the summary and its grid together with the rows they describe.

### Keeping the slots fine enough

A rolling window or a stretch of dense rows can leave far fewer slots than a rebuild would make. When there are fewer
than half of min(100 000, rows / 10), a job rebuilds the summary while the present one stays in use and goes on being updated. The new
one takes its place through the same catch-up. At most one such job runs at a time. It copies no rows.

### The log key axis

Today a log key axis draws every raw row on every frame: 19 ms at 1 000 000 rows, 188 ms at 10 000 000. The summary's
slots are equal in key units, so they are too coarse for the low decades and more than fine enough for the high ones.
The bins of the view are therefore made from both, on the GUI thread as for a linear axis:

- The view and its margins are cut into the usual number of bins, equal in the space the axis shows.
- A bin that covers at least four slots takes its values from the slots; one that covers fewer reads its raw rows. A slot
  goes to the bin that holds its centre, as on a linear axis.
- Where slots are coarser than bins the rows are few, unless they are very unevenly spread. That case costs what it costs
  on a linear axis today, where such a view bins its raw rows too.
- Rows whose key the axis cannot show are outside the view. Few enough rows are still drawn raw.

The summary itself does not depend on this, so turning an axis from linear to log starts no job.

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
- No job starts during a stream.
- The rows: a snapshot stays the same, value for value, through every kind of edit made after it, under ThreadSanitizer
  with a reader on another thread; growing while a copy is made; a graph deleted, or its data replaced, during a copy; a
  feed held by a copy keeps its order and loses nothing; memory given back after a long rolling window.
- The log view against a plain loop over the raw rows, uneven rows included; its pixels against today's for a big graph.
- The full suites, ASan and the reference pictures. A plain `setData()` gives the same pixels as before.

## Success, measured

The stream of step 2 (1 000 rows every 20 ms for 5 s, fixed view) through a feed, at 100 000, 1 000 000 and 10 000 000
rows, swap on and off, with and without a rolling window, on a linear and a log key axis, and long enough at one size for
the room to run out twice. Next to each, a graph of 2 000 rows in the same window as a control. It holds when:

- the line is in every look once the first summary exists;
- every batch is on screen within 100 ms, and within 250 ms for the one a held feed delays;
- no pause of the GUI thread is more than 25 ms longer than the control's longest.

The benchmarks of `setData()`, small appends and pans stay within 5 % of the present ones.
`docs/limits.md` then loses its entries on late rows and vanishing lines.

## Order of work

1. The rows: shared buffer, snapshots, first row, room made ahead. Useful alone: it ends the copies made for a reader.
2. The grid and the gap facts in the summary, with the same pixels as before.
3. The update function, with its tests against a plain loop.
4. The append and removal paths, the catch-up after a job, the threshold.
5. The feed held by a copy, the deferred swap, and the rebuild when the slots are too coarse.
6. The bins of a log view.
7. Measurements and docs. The trial's branch and trees are deleted.

## Left to the builder

Names, the class of the buffer, how the source reports what an edit did, where the state of the catch-up lives. The
trial's code (branch `trial/summary-in-place`) may be read, not copied: it leaves out most corner cases.
