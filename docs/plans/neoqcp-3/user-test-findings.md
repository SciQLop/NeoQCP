# NeoQCP 3.0 — user-test findings and verdicts

The run that `mistral-user-testing.md` planned, done on 2026-12-02/03 with the lab's local Qwen
(Qwen3.8-27B through opencode) instead of Mistral. It worked from a copy holding only the guide,
the public headers, the examples and a built library: 41 programs (25 matplotlib gallery plots,
5 small tools driven from code, 11 misuse scenarios), 24 leads. Its verdicts: 17 easy, 21 some
friction, 3 hard, 0 not possible. The model reads text only, so the maintainer looked at the
pictures.

Every lead was checked against the code before any change. Each real bug got a failing test first.

## Bugs, fixed

| Lead | What the user saw | Root cause and fix | Commit |
|---|---|---|---|
| F1 | `-Wextra` warns in every program: `QCPItemPosition` is friends with itself | a self-friend line; removed | `4fec6826` |
| F19 | one `+inf` value and the y fit falls back to 0..5, the data out of view | the shared range collectors skipped NaN only; they skip every non-finite value, 1D and 2D | `bb7cddae` |
| F20 | `setRange` past ~1e240 or below a ~1e-260 span is refused without a word | the one place every range setter ends reports a refused range the program asked for; a range the library derived (mouse, wheel, gesture, fit) is refused silently, so a debug program never aborts on a zoom or a fit; the colour data range follows the same rule | `7627e8a7`, `de82a54d`, `fbeda01e`, `e1649620` |
| F24 | resize to 0×0: 16 Qt warnings per replot, `savePng()` warns | a replot at an empty size skips its paint pass; an export at an empty size is refused as a misuse | `84dbfa9b` |

## Docs, written

One to three sentences each, where a user looks (commit `c5826e81`).

| Lead | Page | Fact |
|---|---|---|
| F3 | layout.md | laid-out sizes are 0×0 until the first `replot()` |
| F5 | layout.md | a stretch factor must be positive; use a fixed size or a tiny factor |
| F6 | colormaps.md | hide a rect's colour bar with `setColorScale(nullptr)` on each map |
| F14 | colormaps.md | an asynchronous fill reports through the event loop; without one, set the range or run the transform in step (`setPipelineScheduler(nullptr)`) |
| F16 | styling.md | every plottable joins the default legend; `setWantsLegend(false)` keeps a helper out |
| F21 | axes.md | a point at or below zero on a log axis is kept but drawn at one pixel outside the rect |
| F22 | concepts.md, interactions.md | `deleteLater()` from a slot is for a plot made with `new` or owned by a parent |
| F23 | axes.md, `removeAxis` | removing an axis leaves its plottables without a system: not drawn, reported once |

## Not a library problem

| Lead | Verdict |
|---|---|
| F2 | "QRhi is not supported on this platform" under `offscreen` comes from Qt's `QRhiWidget` itself |
| F22 | the crash came from `deleteLater()` on a plot that lived on the stack; docs line added |
| F23 | the empty grid cell is normal layout behaviour; the orphaned plottable is by design, now documented |
| violins | the horizontal violins drawn as spikes: the program swapped key and value (shown with numbers) |

## Missing features, to the backlog

| Lead | Feature | Note |
|---|---|---|
| F4 | a plot-level title over several rects (`suptitle`) | today a title belongs to one rect or a legend |
| F7 | the pixel position of an axis line (offset spines) | |
| F8 | irregular X/Y grids for colour maps (`pcolormesh`), and a docs page on shading modes | the docs part can come first |
| F9 | contour label formats and string labels (`clabel` `fmt`) | backlog n9 |
| F10 | a getter for an axis' ticker and its tick positions | |
| F11 | a vector-field (quiver) plottable | backlog n1 |
| F12 | a violin plottable; `setComponentFill` is not in the guide | backlog n3 |
| F13 | notched box plots | backlog n3 |
| F15 | a fill between two lines without the crossing cut (`interpolate=False`) | |
| F17 | polar bars | backlog n2 |
| F18 | a marker size per point | backlog n4 |
| — | hexagonal binning | backlog n7 |

## Seen in the pictures

- `\mathcal{R}` renders as a plain R. The maths is typeset by JKQTMathText; most likely its
  calligraphic font is missing on the test machine (not checked).
- The stackplot legends show line icons: the program put the line graphs in the legend, not
  the fills. A `QCPFillBetween` draws a filled box, and a graph with a component fill draws
  that fill. Not a library problem.
