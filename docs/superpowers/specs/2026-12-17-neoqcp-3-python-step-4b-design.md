# NeoQCP 3.0 — Python step 4b (own geometry, axis titles and ticks): design

Approved by the maintainer on 2026-12-17 (approach A). The second half of step 4 of
`2026-12-03-neoqcp-3-python-bindings-design.md`; listed as a non-goal of
`2026-12-16-neoqcp-3-python-step-4-design.md`. Evidence: a read-only survey of the code on 2026-12-17.

## Intent

A Python user customises how a plot turns data into a picture, the way a C++ user can:

- **their own plot geometry** (a sheared chart, a skew-T, a map projection): a custom mapping, a coordinate system
  that hands it out, and an axis rect that creates the system;
- **their own axis-title drawing**: a label renderer;
- **their own tick positions and tick text**: an axis ticker.

Python geometry is for prototyping, as matplotlib's own Python transforms are (maintainer, 2026-12-17): slower than
C++, usable, and the C++ class is the path when speed matters. The docs say so in one line.

## Facts that shape it

- Every virtual involved runs on the GUI thread only: paint, replay, export, hit test, mouse and layout. The worker
  threads (pipeline scheduler, graph resampler) never see a transform, system, mapping, ticker or renderer. So the
  GIL handling is Shiboken's own virtual wrapper, as for `draw()` in step 4.
- The mapping is the hot part. `QCPCustomMapping::map(keys, values, out)` is a batch call, once per recorded array
  each time the transform changes: every pan, zoom or resize frame, possibly millions of points, and once per hit test
  over the whole data set. `mapPoint` (per item position) defaults to the batch call with one-element spans.
  `inverse` runs per mouse event while dragging.
- `QCPCustomMapping` is not a QObject. C++ holds it as `std::shared_ptr<const QCPCustomMapping>`, copied into every
  `QCPTransform` (recordings, caches), so a mapping can outlive the system that made it.
- `QCPCoordinateSystem` is a QObject with a protected constructor, made by `QCPArea::createSystem(key, value)` (raw
  `new`, a child of the area), one per ordered axis pair, shared by every plottable and item of that pair.
  `transform()` is called per paint and per item position and must build its mapping once per `revision()`.
- `QCPLabelRenderer` is held by the axis as a raw, non-owning pointer, copied from the default when the axis is built; one renderer may serve many axes and be the
  process default (`setDefaultRenderer`). `draw` takes a `QCPPainter*`.
- `QCPAxisTicker` is held by `QSharedPointer`. `generate` returns its results through out-parameters (`QVector&`,
  `QVector*`); the protected hooks (`getTickStep`, `getSubTickCount`, `getTickLabel`, `createTickVector`,
  `createSubTickVector`, `createLabelVector`) return values.
- Today: systems, `QCPCustomMapping` and `QCPArea::createSystem` are not bound; `QCPTransform.custom` is removed
  ("waits for step 4b"; `test_draw_types.py` pins its absence); the `QCPAxisRect` constructor is removed;
  `QCPLabelRenderer` is bound force-abstract with `draw`, `drawWith`, `setDefaultRenderer`, `defaultRenderer` removed;
  tickers are bound with their virtuals and `setTicker` already keeps a Python ticker alive. No test subclasses a
  ticker or a renderer. `axis.linkTo(f, g)` (glue-axes.h) is the working precedent for a Python callable called from
  C++ (GIL state, `pythonIsGone`, NaN on error).
- The only C++ custom geometry is `docs/snippets/systems.cpp` (`ShearMapping`, `ShearSystem`, `ShearRect`, picture
  `systems_shear`). No C++ example subclasses a ticker; one test subclasses a renderer (`test-qcpaxisrect.cpp:55`).

## Approaches

- **A. Python mirrors the C++ classes. Chosen** (maintainer, 2026-12-17). Python subclasses `QCPCustomMapping`,
  `QCPCoordinateSystem`, `QCPAxisRect`, `QCPLabelRenderer` and `QCPAxisTicker` and overrides the same virtuals; the
  rect goes into the layout as in C++. One vocabulary, no new C++ API.
- B. A shortcut: a plain Python function as the mapping, set on a rect. Easier to type, but Python-only API (against
  the "names as in C++, no Python-only API" rule), and it cannot carry the inverse, the clip or the capabilities.
  Rejected.
- C. Bind the mapping alone. Impossible: a mapping reaches the plot only through a system's `transform()`, and a
  system only through an area's `createSystem`. Rejected.

## Decided

- **Mapping:** `QCPCustomMapping` is subclassable from Python. `map(keys, values, out)` receives owned numpy
  copies: two read-only `float64` arrays and an `(n, 2) float64` array that is writable and NaN-filled before the
  call and copied back into the `QPointF` output after the call returns; a numpy buffer export cannot be revoked,
  so aliased views over the C++ spans could not be made safe once kept past the call. A kept array stays safe, and
  a write to it after the call is lost. The interleaved `map(data, out)` gets `(n, 2)` arrays the same way.
  `mapPoint`, `inverse` and `equivalentTo` are overridable with the bound small types (`QCP.Data`, `QCP.Pixels`,
  `QPointF`).
- **`QCPTransform.custom(mapping, revision)` is restored.** The `shared_ptr` it builds keeps the Python object alive
  (a deleter that holds a reference and drops it under the GIL, as `setTicker` does), so a mapping outlives its
  system safely.
- **System:** `QCPCoordinateSystem` is bound with its protected constructor and every virtual overridable
  (`transform`, `clipRect`, `clipPath`, `clipsToPath`, `contains`, `iconTransform`, `keyWindow`, `kind`,
  `capabilities`), plus the protected helpers a subclass needs (`revision()`, `parametersChanged()`, `area()`,
  `keyAxis()`, `valueAxis()`). `QCPCartesianSystem` and `QCPPolarSystem` are bound so `transform()` and
  `createSystem` can fall back to them.
- **Rect:** the `QCPAxisRect(QCustomPlot*, bool)` constructor comes back and `createSystem` is overridable; a Python
  rect enters the plot through the layout calls C++ uses (`plotLayout().addElement(...)`). C++ takes ownership; the
  Python wrapper keeps no owner link to the plot (the step-2 cycle lesson). A system returned from a Python
  `createSystem` becomes C++-owned (child of the area).
- **Label renderer:** subclassable; `measure`, `draw`, `elide` overridable. `draw` hands the painter as a PySide
  `QPainter` (the step-4 `QCPPainter` ruling). `setDefaultRenderer`/`defaultRenderer` are restored; the module keeps
  a reference to a Python default and resets to the built-in one before the interpreter finalises.
- **Ticker:** a Python subclass overrides the value-returning hooks (`getTickStep`, `getSubTickCount`,
  `getTickLabel`, `createTickVector`, `createSubTickVector`, `createLabelVector`). `generate` stays callable but is
  not a Python override point, because its results go through out-parameters (ruled 2026-12-17; matplotlib's
  locator/formatter split maps onto the hooks).
- **Calls made after the builder check (Claude, 2026-12-17; each mirrors C++):**
  - *Default renderer.* Every axis copies the default renderer's raw pointer when it is built (axis.cpp:718) and
    keeps it after the default changes; axes built earlier never see a new default. That is the C++ contract and
    stays. To keep it safe, the module keeps every Python renderer ever installed as the default alive for the rest
    of the process (a few objects at most). No change under `src/`.
  - *A system built outside `createSystem`.* C++ allows it and it stays unregistered and harmless; Python behaves
    the same, with no extra guard. A system returned by `createSystem` is owned by C++ (child of the area); when C++
    deletes it, its wrapper raises "Internal C++ object already deleted", as for every NeoQCP part.
  - *The mapping deleter at exit.* Copies of a transform die on the GUI thread; one released after the interpreter
    is gone does nothing (the `pythonIsGone()` rule of glue-axes.h), leaking the Python object as `linkTo` does.
  - *Helpers return what step 2 already returns* for `keyAxis()`, `valueAxis()` and `area()` (the bound part types,
    not raw handles), and `QCPAxisRect.rect()` is reachable, so the shear twin reads like the C++ snippet.
  - *Protected methods* (`createSystem`, `revision`, `parametersChanged`, the system constructor) are callable from
    a Python subclass (`super().createSystem(key, value)`), as PySide does for protected members; they are not made
    public. `createSystem` is overridable on `QCPAxisRect` (QCPArea's stays pure and unbound). The Cartesian and
    polar system classes have private C++ constructors (friends of their area), so Python gets one through
    `super().createSystem(key, value)` rather than a constructor call.
  - *`plotLayout().clear()`* is reachable with the ownership rules of `addElement`, so a twin can drop the default
    rect; the Python rect keeps no owner link to the plot.
- **Errors in any Python override** never crash and never leak: the step-4 `OverrideErrorReporter` reports them to
  `sys.unraisablehook`, and C++ gets a safe fallback (mapping: NaN pixels; `inverse`: NaN data; `clipRect`: empty;
  `contains`: false; ticker: no ticks; renderer: nothing drawn, measure zero).
- **Acceptance:** a Python twin of the `systems_shear` snippet draws the C++ picture (the picture-test tolerance);
  a Python ticker and a Python renderer each have a test that checks what they draw; one sample in `docs/python.md`
  per kind, with the prototyping line.

## Goals

- A Python user writes each of the five subclasses with the same method names and arguments as C++.
- The shear twin's picture matches C++.
- Panning a Python-mapped plot of 100 000 points stays interactive (numpy in `map`, no per-point Python call).

## Non-goals

- New C++ API, and any change under `src/` except the MSVC 19.52 miscompile workaround in `QCPPlottable1D::at` (and the same clamp in `QCPDataContainer::at`, plus defensive rewrites in `preallocateGrow` and `advanceCycleIndices`; no API or behaviour change).
- Python mappings at C++ speed. A user who needs speed writes the C++ class.
- New built-in geometries (skew-T, map projections) shipped by the library.

## Anti-goals

- A crash from Python: a mapping that raises or returns wrong shapes, a kept numpy view used after `map`, a
  `createSystem` returning `None` or a non-system, a system made outside `createSystem`, a renderer deleted while
  an axis or the default still points at it, a ticker returning non-numbers. Each gives a Python exception,
  `MisuseWarning` or unraisable report.
- A Python object that keeps its plot alive, or a C++ object that outlives the Python object it calls.

## Left to the builder

- How the numpy views over spans are built (the step-2/step-4 numpy glue), and how the "valid only during the call"
  rule is enforced for them.
- The typesystem layout, and whether `QCPArea::createSystem` is overridden on `QCPAxisRect` only or on `QCPArea`.
- How the shear twin's picture is compared with the C++ snippet picture.
- The order of tasks (the mapping and `QCPTransform.custom` first is suggested: everything else depends on it).
