# New plot types: rulings

Design: `docs/superpowers/specs/2026-12-26-neoqcp-3-new-plot-types-design.md`. Backlog n1 to n9.
What follows was decided while the code was written and reviewed.

1. **An offset in pixels follows both axes.** Arrows and stream heads are recorded with offsets in pixels. They declare the key and
   the value window, and the direction of both axes, so a zoom, a resize or a reversed axis records them again. A pan does not.
2. **The box of the default arrow length is measured on screen**, from the rows the axes can place. A log axis places one sign only.
3. **A mark beside the view is found in scale space.** `QCPKeyWindow::widened(pixels)` gives the keys whose marks reach into the
   window, on every scale. Vector fields and bubbles use it.
4. **A violin reaches from its smallest to its largest sample.** The numbers of a box plot end at its whiskers, so an outlier used
   to be counted at the end of the violin.
5. **One body per violin**: its row, its samples and its density. The rows are the truth. After a data call each row takes the body
   with the same key and numbers; a row that came without samples draws nothing.
6. **Pixel columns are counted from the origin of the scale**, for dense stacked areas and for events. Two recordings put the same rows
   together, so nothing flickers when a pan leaves the window.
7. **A vector field needs a cartesian area.** `u` and `v` go along the axes on screen. A polar area refuses it.
8. **See-through hexagons have no outline.** The outline hides the antialiased seam of opaque cells. See-through outlines add up and
   draw the lattice instead.
9. **Thinned category names are tested as they are drawn.** The step counts from the category's own number, so a pan keeps the names
   it shows.
10. **The polar area owns its colour scale through the class the axis rect uses** (`QCPColorScaleHost`).
