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
  `setData()` of the same rows would give. The line may then differ by less than a pixel: that is accepted.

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

And three kinds of summary slots:

| | Result | Cost |
|---|---|---|
| Equal key widths (today) | too coarse for bursts, and for the low decades of a log axis: that view reads most raw rows | a grid to keep, extend and merge; a rebuild when it is too coarse |
| Equal widths in the space the axis shows | right for one axis type; every change of type rebuilds; close views near the end of a long log axis read many raw rows | the same, once per space |
| **Equal numbers of rows (picked)** | one summary for every axis and every spacing of the rows; a view reads a bounded number of raw rows | the code that builds and reads the slots changes |

## Design

### The rows

`QCPGrowableMultiDataSource` keeps its rows in one buffer, shared by pointer. A source is a view of it: a first row and a
count. The rows stay contiguous, and the public interface stays.

- **The buffer is a fixed block of memory** that never moves or resizes. Readers use a pointer and a count of their own.
  They never ask the buffer for its size. A vector moved in by `setData()` becomes a buffer with no room, uncopied.
- **A snapshot is a view that may not write.** `snapshot()` makes one, for free. A job gets one when it can start, on the GUI
  thread. A request that waits holds none. So no edit has to ask whether a job is reading, and the copy an edit makes today when one
  is reading goes away.
- **The buffer knows its last written row.** Only the source the graph edits may append, only when its own end is that row,
  and only when there is room. It then writes where no snapshot looks.
- **A removal at the front moves the first row.** Nothing else is touched.
- **Any other edit,** `removeDataAfter()` included, makes a new buffer when anyone shares this one (a snapshot, or a
  copy being made), and works in place otherwise. Cutting the tail in place under a snapshot would let the next append
  overwrite rows that snapshot sees.
- The gap cache of a source is cleared by every edit, as today. A raw pointer from `rawKeyData()` or `rawColumn()` is good
  until the next edit, or until the event loop runs: a copy that is ready changes the buffer.

**Room is made ahead.** When less than an eighth of a big buffer is free, a worker copies the live rows to a new one. The
graph goes on appending to the old one.

- The new buffer has room for the live rows, a quarter more, and as many rows as the old one could still take. So the rows
  added during the copy always fit. They are copied behind the others when the copy is ready, and the source changes
  buffers. This also gives back the memory of rows that left at the front.
- One copy at a time per source. It knows its source and its buffer. When it is ready, on the GUI thread, it is used only if
  both are still the ones in use. It holds the buffer, never the graph: the graph may be deleted, or get new data, or be
  swapped to a staged source, at any time.
- The old buffer is freed on a worker. At its highest, memory holds both buffers, and a job still reading keeps the old one.
- Below 250 000 values the copy is made on the spot, with doubled room, as a vector grows.

**No room at all** happens on the first append after `setData()`, or if a stream outruns the copy.

- *Through a feed*, the call waits. The append changes nothing and says so, the call goes back to the head of the queue, and
  the queue is held: nothing runs or is posted until the copy is ready. The order stays. Removing or deleting the graph
  drops the queue, the call at its head too. New data, or a direct edit that makes room, ends the wait; the queued calls then
  apply to the data they find, as they do today. The rows show up to 0.2 s late, once.
- *A direct `addData()`* promises the rows are there when it returns, so it copies at once: about 0.13 s for 10 000 000 rows.
  `docs/limits.md` says so and points to the feed.

### The summary

A slot holds a fixed number of consecutive rows, a power of two, and what is needed to draw them:

- its first and last key;
- the lowest and highest value of each column, and the row each came from when colours need it;
- the largest finite gap ratio of its rows, and whether any row has a value. "Only NaN rows" is worked out when the slot
  is read. Today it is stored as an infinite ratio, which a value that arrives later could not undo.

A summary has at most 200 000 slots, a new one and an updated one alike. The size of a slot is the smallest power of two, from 8 up,
that keeps to it: 8 rows up to 1 600 000 rows, 64 at 10 000 000. Rows are counted from the first
row the graph ever had, so a slot's rows, and the row numbers kept for colours, stay the same when rows leave the front.

Colours and selections get the present row index, worked out when the view is made. A slot's keys are its first and last finite ones; rows with a
non-finite key are skipped, as today.

The pairs are not put in the direction of the line here any more: only the bins of the view are drawn, and they are ordered
there.

### The bins of a view

As today, the view is cut into four bins per pixel, equal in the space the axis shows (linear, log of either sign, symlog).

- A slot narrower than a pixel in that space goes whole into the bin that holds its middle.
- A wider slot is read row by row, each row into its own bin. There are at most about as many such slots as pixels, so this
  reads at most (pixels x slot size) rows: 64 000 for 1 000 pixels at 10 000 000 rows, whatever the spacing of the rows.
- Each row is thus counted once. The gap ratio of a row read this way looks at its neighbours in the whole source.
- When the first or the last pixel of the view holds no row, the nearest row outside the view on that side is added, at its own key, so the
  line still reaches the edge. A log axis often has such a pixel at its low end. A view without any row gets the nearest row on each
  side where there is one, on every axis: the line crosses the view when the gap rule allows it. These rows do not change how the line
  is thinned.
- Rows whose key the axis cannot show are outside the view. When few enough rows are in the view they are drawn raw, as today.
- The thinning of the bins into a line uses the same pixels per key as the bins, for a negative log range too, where today's
  code gives zero.

This replaces the choice made today for a whole view between slots and raw rows, and its cost with bursts.

### The update

A pure function: it takes the summary, the source after the edit, and what the edit did.

- **Rows added at the end** fill the last slot and open new ones. An append can change the gap ratio of one older row, the old
  last one, and only upwards. That row and the new ones are measured.
- **Too many slots** (over the same 200 000): they are merged two by two until it fits. Pairs follow the row numbers, not
  the place in the array, so after a removal the first slot may stay alone. Everything in a merged slot is
  exact.
- **Rows removed at the front:** whole slots go. The first row left has no gap ratio any more, and the second one's can go
  down, so the slots that hold these two are computed again from their rows. A window that empties drops the summary.
- Room is kept for twice the slots a new summary has, in every column, so adding one moves nothing. Past that, the arrays grow and
  are copied, a few times in a long stream.

The gap ratio on a symlog axis also depends on the shown space, as today. So only a change to or from symlog, or a change of its
settings, builds the summary again. Changing between linear and log does not.

### When it runs

The source reports what an edit did: rows removed at the front, rows added at the end, or something else. An empty append is no
edit.

- **A summary exists and the edit is one of the first two kinds:** the summary is updated on the GUI thread and no job starts.
  The repaint is queued, so many appends in a row repaint once.
- **The graph has just passed the threshold:** its summary is built at once (4 ms for 100 000 values). So a growing graph never
  has a frame without one.
- **More than 250 000 values to read in one edit** (rows times columns, about 10 ms): a job builds a new summary. The present
  one stays in use, and what it shows is late by that one batch.
- **A job is running:** nothing is counted. When the job lands, the row numbers of its summary say which rows left and which came
  since its snapshot. It is updated with those, then used. If that is itself too much, one more job runs. An edit of another kind makes the result useless,
  as today.
- **A staged source (deferred swap on)** follows the same rules: edits no longer restart its job, so it becomes ready. With
  nothing staged, an append updates the displayed source and stages nothing.
- **After a long removal** the slots can be at least eight times larger than a new summary would have. A job then builds a new one,
  while the present one stays in use and up to date.

The result of a running job is useless when the data is replaced, an edit of another kind comes, a new summary is asked for
because of symlog, or the graph enters or leaves a user coordinate system. A swap moves the summary
together with the rows it describes. A summary that keeps row numbers goes on keeping them, so new colour values need no job.

### What stays

`dataCommitted()` once per edit. A graph is busy only while a job runs for it. A graph outside a plot is updated the same way and
repaints nothing. Colour values still go when the row count changes. An export uses the summary that is there when it knows every row. Else it
makes one of its own, on the GUI thread. Only GUI-thread code
touches a summary in use; a job only builds a new one.

## Tests

- **Rows:** a snapshot stays the same, value for value, through every kind of edit made after it, also under ThreadSanitizer with
  a reader on another thread. A tail cut and an append under a snapshot. Two snapshots of one source. Growing while a copy is made,
  also with a small window at the end of a big buffer. A graph deleted, emptied, given new data or swapped during a copy. One
  copy at a time. Memory given back after a long rolling window.
- **Feed:** a held queue keeps its order and loses nothing, with a nested event loop, a direct edit, new data, a removal and a
  deletion during the wait.
- **Summary:** random streams of appends and front removals against a plain loop written in the test: several columns, NaN values and
  runs, repeated keys, gaps, symlog, with and without row numbers. Merging. A window that empties and fills again. One row at a
  time. A slot of NaN rows that then gets a value.
- **View:** the bins against a plain loop over the raw rows, on linear, log (both signs) and symlog axes, with even, log-spaced and
  bursty rows, and the number of raw rows read.
- **Graph:** an edit of every kind while a job reads, swap on and off; each event that drops the count; a job that lands late; no job
  during a stream. The graph in every frame of a stream: log axis, zoomed in, growing from empty past the threshold.
- The full suites, ASan and the reference pictures. Pictures of big graphs may move by less than a pixel; each change is looked at.

## Success, measured

The stream of step 2 (1 000 rows every 20 ms for 5 s, fixed view) through a feed, at 100 000, 1 000 000 and 10 000 000 rows, swap on
and off, with and without a rolling window, on a linear and a log key axis, and long enough at one size for the room to run out
twice. Next to each, a graph of 2 000 rows in the same window as a control. It holds when:

- the line is in every look once the first summary exists;
- every batch is on screen within 100 ms, and within 250 ms for the one a held feed delays and those queued behind it
  (changed after the measurements: rows stay in order, so the batches that arrive during the wait are late too);
- no pause of the GUI thread is more than 25 ms longer than the control's longest.

The benchmarks of `setData()`, small appends, pans and zooms stay within 5 % of the present ones. `docs/limits.md` then loses its
entries on late rows and vanishing lines.

## Order of work

Each step leaves the library correct, with its suites green.

1. The rows: shared buffer, snapshots when a job starts, first row, room made ahead. A direct call and a feed both copy at once when
   there is no room.
2. The summary with equal numbers of rows, built by the job, and the bins of a view for every axis.
3. The update function, with its tests against a plain loop.
4. The append and removal paths, the catch-up after a job, the threshold, the deferred swap, the slots that got too large.
5. The held feed.
6. Measurements and docs. The trial's branch and trees are deleted.

## Left to the builder

Names, the class of the buffer, how a job's snapshot is asked for, how the source reports what an edit did, where the count of a job
lives. The trial's code (branch `trial/summary-in-place`) may be read, not copied: its slots are of equal width, and it leaves out
most corner cases.
