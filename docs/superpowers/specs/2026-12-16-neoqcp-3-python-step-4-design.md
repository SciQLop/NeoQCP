# NeoQCP 3.0 — Python step 4 (own items and plottables): design

Approved by the maintainer on 2026-12-16. Step 4 of `2026-12-03-neoqcp-3-python-bindings-design.md`.
Evidence: a read-only survey of the code on 2026-12-16 (the plan cites the files).

## Intent

A Python user writes their own item or plottable the way a C++ user does: subclass `QCPItem` or a plottable base,
override `draw()` and the mouse handlers, and hand it to the plot. `brick-breaker`, `asteroids` and `lollipop` become
pure-Python twins that draw the C++ programs' pictures.

## Facts that shape it

- `draw()` and `drawLegendIcon()` run only on the GUI thread: one call site (`QCPDrawnCore::ensureRecording`), reached
  from paint, export, hit test, autoscale and legend icons. Worker threads never record. Shiboken's virtual wrapper
  takes the GIL itself, so the step adds no GIL code.
- `draw()` records commands that are replayed across pans; it runs only when the recording is stale.
- Items have no key virtual. Keys come from the plot's `keyPress` and `keyRelease` signals, already bound.
- Today Python cannot build a `QCPItem`, `draw()` is removed from the bindings, the item mouse event and the draw
  context are unbound, and `QCPPlottable1D<QCPGraphData>` has no name Shiboken can see.

## Decided

- **Handing an object to the plot: `plot.add(obj)`** (maintainer, 2026-12-16, option A). It binds the existing public
  `QCustomPlot::add(std::unique_ptr<T>)` for items and plottables: the object lands in the default axis rect, and the
  plot owns it. It returns the object. No C++ change. A user moves it to another rect with its own setters.
- **The whole draw context is bound**, not only what the three games use: every public member except the three that
  hand out library internals (`drawList()`, `takeDrawList()`, `frame()`). Position arguments take any bound position
  type through the existing `positionFromPython`. Point and colour lists take numpy arrays or sequences.
- **The context and the mouse event are valid only during the call**, as PySide does for event handlers: one kept
  and used later raises `RuntimeError`.
- **Small types gain what C++ aggregate initialisation gives**: `QCP.PixelLength(5)` and `QCPTextStyle` keywords for
  every field (`color`, `alignment`, `textFlags`, `rotationDegrees` were missing).
- **`QCPGraphPlottable1D`** is the Python name of `QCPPlottable1D<QCPGraphData>`: a Shiboken typedef entry first, a
  binding-side class only if Shiboken refuses it. It takes `(keys, values)` through the numpy adapters.
- **`QCPDataSelection` and `QCPDataRange` become real Python value types**, with the members step 2 removed restored;
  lollipop reads `selection().contains(i)`.
- **Removing:** `plot.removeItem(obj)` / `plot.removePlottable(obj)`, which exist. No `remove()` method is added.
- **Errors inside a Python `draw()`** never crash: the exception reaches `sys.unraisablehook`, the rest of the plot
  still paints.

## Non-goals

- New C++ API. `ax.add(obj)` would need a new `QCPAxisRect::add(std::unique_ptr<T>)` (option B, not chosen).
- Python subclasses of coordinate systems, custom mappings and label renderers: step 4b, planned next, because the
  step-2 rulings tie them to Python overrides too.

## Anti-goals

- A crash from Python: adding an object twice, adding a built-in part the plot already owns, a kept context or event,
  a `draw()` that raises, an object deleted by a refused add, all give a Python exception or warning.
- A Python object that keeps its plot alive (the step-2 ownership lesson: a Python-made part adopted by C++ must not
  keep an owner link to its plot).
