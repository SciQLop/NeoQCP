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
11. **Hexagons take their shape at the first drawing.** Data often come before the plot is shown, when its rect has another size. The
    colour range asked for with the data is fitted again with the final bins. A range set by hand meanwhile stays.
12. **An export computes before it paints.** `QCPPlottable::prepareExport()` runs after the layout. What it changes, such as the
    numbers beside a colour scale, is laid out once more. Before, the hexagons changed the colour range in the middle of the painting.
    Where that layout changes the size of the rect, the plottables prepare again, three times at most.
13. **Stacked areas without data have one legend row**, as every plottable without data has. The rows follow the columns from there.
14. **Bubbles join the colour scale when a row has a colour value**, as a line does. Plain bubbles show no colour bar. Bubbles that lose their
    colours stay on the scale, which hides, so they still follow its range.
15. **The key arrow in the legend is as long as an arrow of the plot.** With an automatic scale the legend is painted again when a
    zoom changes that scale.
16. **A row of `violin()` without its list of samples is a `ValueError`** in Python, in every call that takes samples.
17. **Data of one value come to the middle of the colour range**, which keeps its width. The colour scale did this; the fit of a map, a
    hexbin or a coloured vector field left the range as it was, and the value could be beside it.
18. **Empty arrays clear a stream field**, as they do every other plottable.
19. **The value range of a row of stacked areas is that of its whole stack**, as it is drawn.
20. **Only an area that places a colour scale owns one**: axis rects and polar areas name the layer it goes on. A map on an area class of
    your own has no bar, as before.
21. **Streamlines are evenly spaced** (Jobard and Lefer 1997): a line starts one spacing beside another and ends half a spacing
    from any. The first version ended a line at the first grid square another line had touched, which left short stubs where
    lines run diagonally. A closed orbit joins up. The density goes up to 40: 1200 lines side by side.
22. **The axes of a polar area are on the "axes" layer and its grid on "grid"**, as those of an axis rect. They were on the
    layer current when the area was made, so bars and colour maps covered the radial axis and its labels. Five polar
    reference pictures and three guide pictures change: the axis now crosses above the curves.
23. **A contour label takes the first free place** among the straight parts of its line, not only the straightest one.
24. **Bubbles and arrows take a `gradient`** in their options, like hexbins and colour maps.

## Reviews

- The design had one critique by another model before the code.
- The first code had two reviews by other models (11 findings, all fixed). Several types were rewritten after them.
- The rewritten code had a full review by a third reader: 19 findings, all right, all fixed with a test each. The most serious: names on a
  fresh axis read past an object, `stack()` had no legend rows, and the line of a contour ran through its label.
- The fixes had a review of their own: 5 more findings, 4 of them in the reworked hexagons, all fixed with a test each. The most
  serious: hexagons moved to a rect without a size stayed blank.
- The first run of the tests, on 2026-12-26: 36 of them failed, 30 on wrong expectations. The others were real: a polar area lost the
  room of its colour bar again on every layout, and rulings 12, 17, 18 and 19.
- The first full run and two more reviews found the last faults: ruling 20, a map that never had a range before (it now gets one around
  its only value), and in Python the contours of `colorMap()`, which were read and not drawn.
