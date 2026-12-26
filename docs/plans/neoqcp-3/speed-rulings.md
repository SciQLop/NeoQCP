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
