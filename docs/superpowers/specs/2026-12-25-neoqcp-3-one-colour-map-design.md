# NeoQCP 3.0 — Project 3, step 3: one colour map

Refines "One colour map" of `2026-12-20-neoqcp-3-project-3-data-threading-design.md`, which the maintainer approved.
The choices below are Claude's calls unless marked otherwise; the maintainer may override any of them. A review by another
model (opencode, 2026-12-25) led to the rules on when an edit is seen, on views inside an outer half cell, on the locator, and
on how smoothing and alpha are computed.

## Intent

A user picks a colour map today between two classes that differ in ways nobody would guess: one smooths, the other
does not; one draws the outer cells whole, the other cuts them in half; one places cells wrongly on a log axis; one
appears in `colorScale()->colorMaps()`, the other does not. After this step there is one class, `QCPColorMap`. It is
filled from arrays or cell by cell, and looks the same either way.

## Today (bd634a16)

- `QCPColorMap`: a cell grid (`QCPColorMapData`), edited through `data()`, painted on the GUI thread as one image.
- `QCPColorMap2`: a 2-D source, resampled on worker threads to the size of the plot.
- The resampler already spreads each sample halfway to its neighbours, the outer ones included. The outer cells look
  cut only because the output is limited to the range of the cell *centres*.
- On a log axis the classic map draws cells of equal width on screen, while `cellToCoord()`, the data locator and the
  guide say they are regular in data units. The picture and the coordinates disagree.
- After new data, `rescaleDataRange()` of `QCPColorMap2` may still fit the previous picture.
- `map->data()->setCell()` reaches the raw `QCPColorMapData` through the handle's `->`, so a clone made in the handle's
  own methods would be missed.
- Users: no example uses the classic map; six guide pictures, many C++ tests and a Python test file do. Cell alpha is used by
  tests and a manual program only.

## Goals

1. One class, `QCPColorMap`, with the engine of `QCPColorMap2`. The name `QCPColorMap2` goes, without a forwarder.
2. `data()` cell editing works as today in C++ and Python, safely while a worker reads the cells.
3. Cells and arrays with the same numbers give the same picture.
4. `QCPColorMap::feed()` sends data from any thread.

## Non-goals

- Cell edges as input, curvilinear grids, new norms, contours without a map, filled contours.
- `QCPHistogram2D`, beyond what it shares.
- The sub-pixel offset between the resampled image and its cells (at most half a cell of the output, which is at most half
  a pixel). It exists today and stays.

## Anti-goals

- A worker reading cells while the GUI thread writes them.
- A loop of `setCell()` that starts a job, or copies the grid, per call.
- A feature of the classic map that disappears without a line in `migrating.md`.

## Approaches considered

- **A. Cells shared between copies, one engine (chosen).** The storage of `QCPColorMapData` becomes implicitly shared, as
  `QVector` is. A job gets a copy, which costs nothing; the next edit detaches. The object the user holds never changes.
- **B. Clone the whole object and hand out resolving handles** (the approved text). The `->` of a handle gives the raw
  object, so every call written `data()->` would need another spelling, and Python another return type. A solves the same
  problem without either, so the text is superseded on this point.
- **C. One class with two ways of drawing**, cells painted directly and arrays resampled. No picture would change, but
  every difference listed under Intent would stay, hidden behind one name.

## Decisions

### Cells

- The map holds one `QCPColorMapData` for its whole life. `data()` returns the same handle type as today, and Python the
  same wrapper. A new map has no cells (it had 10 x 10 zeros): it draws nothing and has no range to fit.
- The map shows its cells as soon as there are some. `setData(x, y, z)`, `viewData()`, `setDataSource()` and the feed
  replace them, and `data()` is then an empty grid; giving it a size again shows cells again.
- An edit marks the map as changed and asks for a repaint, as today. The changed cells go to the engine once, however many
  edits there were: in `replot()`, after the `beforeReplot` slots and before anything is painted, and at the start of an
  export. That is a new step of `replot()`: the commit of a graph's staged data waits for a pan to end, and cells should not. So
  `toPixmap()` right after `setCell()` shows it, and a plot without a pipeline scheduler shows it in the next `replot()`.
  With a scheduler the picture follows when its job lands, as for arrays. `dataCommitted()` is sent once per hand-over that
  lands. Setting arrays drops edits not handed over yet.
- What goes to the engine is a copy: sizes, ranges and bounds by value, cells and alpha shared. A copy has no owner and never
  asks a map to repaint. Every method that writes detaches first; the reading ones become `const`.
- `setData(const QCPColorMapData&)` stays, and costs nothing now. The `unique_ptr` overload goes: it only avoided a copy.
- The mutable `rawData()` goes, and the one of the handle. The `const` one stays on `QCPColorMapData`, valid until the next
  change: the renderer, the contours and users' own reading need it. Code that fills a grid passes its numbers to a constructor.
- The resampler reads the cells in the order they are stored; nothing is transposed.

### What the map draws, for cells and arrays

- **Outer cells are whole.** The output covers half a cell beyond the outer centres, in the space of the axis scale.
  `setTightBoundary(true)` limits it to the centres. Fits still use the centres, as both classes do now, so a map
  fitted to its axes looks as before. This changes `QCPColorMap2` pictures whose axes go beyond the data. A view that lies
  inside an outer half cell shows that cell. On a log axis the outer half is a ratio, and never crosses zero; a centre at or
  below zero is not drawn there, as today. One function gives the drawn extent, for the image and for clicks.
- **One row or one column of cells** is drawn, over the range set for it. Arrays with one column or one row still draw
  nothing: their width is unknown. `limits.md` says so.
- **Smoothing is off by default** (`interpolate`, on by default in the classic map). A map of measurements shows what was
  measured. When on, an output cell takes a value interpolated linearly between the four centres around it, in the spaces of
  the axes and of the data scale. Where it holds two or more centres along an axis, it takes their mean along that axis.
  Beyond the outer centres the outer value holds. If one of the four is NaN, or a gap lies between them, the output cell is
  what it would be without smoothing.
- **Log and symlog axes** place cells at their coordinates. The data locator reports the cell drawn at the pixel, so its
  nearest cell is the nearest in the space of the axis.
- **Alpha** stays, for cells only. In an output cell that averages several, the value is their mean weighted by alpha and
  the alpha is their plain mean, so an invisible cell does not colour its neighbours. A separate instance of the loop does
  this, so maps without alpha do not pay for it.
- **NaN** cells are transparent unless the gradient says otherwise. An output cell that also holds finite cells averages
  those, as the engine does now.
- **Legend icon**: the gradient. `updateLegendIcon()` goes; no example or guide mentions it.

### Ranges and clicks

- `rescaleDataRange()` fits the values shown, or all the data when the picture on screen is of older data or cells were
  edited since; `true` always
  reads all the data. The fix for older data gets its own reproducer.
- `getValueRange()` with a key range outside the data finds nothing, as the classic map does.
- A click selects anywhere on the drawn map, the outer half cells included.
- `colorScale()->colorMaps()` lists every colour map.

### Feed and Python

- `QCPColorMapFeed`: `setData(x, y, z)`, `setData(QCPColorMapData)`, `viewData()`, `setDataSource()`. No cell edits: a worker
  fills its own `QCPColorMapData` and sends it.
- Python: `colorMap(x, y, z)` and `addColorMap()` both return a `QCPColorMap`, now with `setData(x, y, z)` and `feed()`.

## Order of work

Both classes exist until task 5, so each task is tested against them.

1. Shared cells in `QCPColorMapData`, moved to its own files; the mutable `rawData()` goes. The handle gains the calls it
   lacks (`fillAlpha`, `clearAlpha`, `cellToCoord`, `coordToCell`).
2. A grid source over those cells; one row and one column.
3. Whole outer cells and `tightBoundary`; hits; the older-data fit; the key range of `getValueRange()`.
4. `interpolate` and alpha in the resampler.
5. The switch: cells into the engine, the classic drawing code deleted, the class renamed; tests, snippets, locator,
   benchmarks and documentation programs follow.
6. The feed, then Python.
7. Guide, `migrating.md`, `limits.md`, changelog; pictures compared one by one.

## Checks

- Same numbers as cells and as arrays: equal images, on linear, log and symlog axes, reversed and vertical ones.
- `setCell()` followed at once by `replot()`, `toPixmap()`, `rescaleDataRange()`, `setData()`, or removal of the map; the same
  without a scheduler.
- A view inside an outer half cell, on each side and each axis scale.
- A `setCell()` loop during a running job under the thread sanitizer, or the address sanitizer where it is not available.
- Bench gate: the `QCPColorMap2_*` resampling rows at most 5 % slower, `QCPColorMap_*` rows reported.
- **Pictures.** Some guide and reference pictures of classic maps will change: sharp cells instead of smoothed ones. None
  is replaced without the maintainer; the list goes to them with old and new side by side.
