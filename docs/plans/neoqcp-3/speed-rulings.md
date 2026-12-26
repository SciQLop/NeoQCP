# NeoQCP 3.0 — clicks, pans and clouds of big data: rulings and results

Project 5. `ff99b0d3..` the commit that adds this file. It closes the backlog rows a62, a64, a76 and a86 with their
entries in `docs/limits.md`.

## What changed

1. **A click looks at the rows near the pointer.** Graphs, curves, bars, boxes, candles and error bars. It gives the row and
   the distance that looking at every row gave.
2. **A pan of a big graph has its lines at the edges at once.** They came 150 ms after the pan stopped.
3. **A dense cloud has a marker on every pixel it covers.** Markers sat at the vertices of the line, and the line of a big graph
   has only the lowest and the highest row of a pixel column: the inside of the cloud was empty.

## Rulings made on the way

1. **The bins of the screen cover the line cache's window**, one view width on each side, and an export bins its view only.
   The bins are as wide as before, so such a frame has three times as many and costs twice as much on a million points.
   **A zoom does not pay that**: in a frame whose scale differs from the one before, a graph and a band prepare the view and
   an eighth of it on each side. The first pan after it makes the wide window once, so a zoom asks for no frame of its
   own when it stops. The
   other plots keep the wide window: a long key error bar would stay cut until the next pan.
   A zoom is told from what the last frame painted: an export, a click or the fit of an axis between two frames is none, and
   neither is a range whose ends are rounded on their own (a view of seconds in epoch seconds).
2. **A band between two lines sees the rows beside the view too**, as a line does. A band whose lines meet only beside
   the view is recorded, and moves in with the pan.
3. **A dense band is kept over a pan.** It was made again on each frame. Its bins are pixels, so a zoom still makes it again.
4. **Bars, boxes and candles out of the view are not clicked**, also where they would reach the pointer beside the axis rect:
   nobody sees them.
5. **Up to 50 000 markers are drawn as they are.** Above, one for each pixel, the last row on it, which would be on top.
   Translucent markers no longer add up there; `setAdaptiveSampling(false)` draws every one.
6. **The pixels of the markers are counted from the origin of the scale**, not from the edge of the view, so a pan does not
   change which row has the marker.
7. **A drawing can ask for a value window** (`QCPDrawContext::valueWindow()`), as for a key window: it leaves out what the view
   cannot show, and is made again when the view leaves that window.
8. **The window of a very wide log axis stops at the smallest and largest number.** It reached 0 and infinity.

## Reviews

Two reviews by another model (DeepSeek V4 Pro) of the clicks, the pan and the zoom. The last one of `41041d16` led to
"only graphs and bands spare a zoom" (ruling 1).

## Results

Coder workspace (GCC 16, Qt 6.12.0, software OpenGL), `debugoptimized`, median of 5 rounds in turn against `ff99b0d3`, 2026-12-26.

| Benchmark | Before | After |
|---|---|---|
| Click beside 100 000 error bars, all in view | 33 ms | 0.78 ms |
| Click beside 100 000 bars, all in view | 14 ms | 0.58 ms |
| Click beside a curve of 100 000 points, all in view | 6.3 ms | 0.13 ms |
| Click beside a graph of a million points | - | 0.53 ms |
| Frame of a pan, a million points | 0.57 ms | 0.57 ms |
| Frame of a pan, 100 000 coloured points | 0.86 ms | 0.84 ms |
| Frame of a zoom, a million points | 1.7 ms | 1.8 ms |
| Bins of a million points for a new view | 1.4 to 1.8 ms | 1.4 to 1.9 ms |
| Frame of a zoom on a cloud of a million markers | - | 16 ms |

The cloud makes one marker per pixel anew at each scale, from all the rows in view, so every frame of a zoom costs that. A pan
keeps them. Without a display (QPainter alone) the painting of the markers makes it 260 ms.
