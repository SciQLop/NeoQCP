# NeoQCP 3.0 — Python: the last "Not yet in Python" gaps (short design)

Agreed with the maintainer on 2026-12-18. A small change: five C++ members that Python does not have yet.

## Intent

A Python user gets the same calls as a C++ user. Today `docs/python.md` ("Not yet in Python") lists what is
missing. After this change, that list names only what stays C++-only on purpose: painters, raw buffers, and the
`layerableAt` QVariant out-argument.

## Approaches (for the out-arguments)

- **A. Chosen (maintainer, 2026-12-18): PySide's rule.** An out-argument comes back as an extra return value, in
  a tuple. The bindings are unreleased, so nothing outside this repo depends on today's float.
- B. Keep the float and add a second spelling for the details. Rejected: that is Python-only API.

## Decided

- **`selectTest(pos, onlySelectable)` returns `(distance, details)`** on every bound class that has it.
  - `details` is what C++ puts in the `QVariant`, converted:
    - a `QCPDataSelection` (already bound);
    - an `int` part number;
    - a `dict` (`dataIndex`, `part`, `selection`);
    - `None` when C++ leaves it empty.
  - A Python override may return a plain number or a `(distance, details)` pair; both work. Errors keep the
    step-4 rule: they are reported to `sys.unraisablehook`, and C++ gets -1.
- **`QCustomPlot.plottableAt(pos, onlySelectable=False)` returns `(plottable, dataIndex)`.** This is the
  non-template overload.
  - `plottable` is the bound part, as other getters give it, or `None` on a miss.
  - `dataIndex` is -1 when nothing was hit or the hit has no data index. C++ leaves the int untouched in that
    case, and -1 is the value a caller would start it at.
- **`QCustomPlot.take(obj)` takes a plottable or an item, the object itself, as `removeItem` and
  `removePlottable` do in Python.**
  - It returns the same object, now owned by Python, with no plot or parent. So `other.add(obj)` works.
  - It returns `None` where C++ returns an empty pointer: a dead object, or one from another plot, reported as
    misuse the same way.
- **`QCPDrawable.drawnDataRange()` returns a `QCPDataBox` or `None`.** `QCPDataBox` is bound as a value type with
  its four fields: `keyLower`, `keyUpper`, `valueLower`, `valueUpper`.
- **`QCPItemPosition.system()` and `QCPPlottable.system()` return the coordinate system**, the same bound part
  that `QCPAxisRect.system(key, value)` gives, or `None`.
- The six `selectTest` calls in `python/tests` and the docs line are updated. The docs list loses the five items,
  and each item gets one example line in `docs/python.md`.

## Non-goals

- Any change under `src/`. The C++ API is not bent for the bindings.
- The `layerableAt` QVariant out-argument, the painter members and the raw-buffer members.

## Anti-goals

- A crash from Python:
  - a taken object used after its new plot dies;
  - a `take()` on a dead or foreign object;
  - an override returning something odd from `selectTest`;
  - a `system()` whose system the area has deleted.

  Each one gives a Python exception, a `MisuseWarning` or an unraisable report.
- A taken object that keeps its old plot alive, or a wrapper that ends up owned twice.

## Left to the builder

- How the `QVariant` details are converted (the typesystem `QVariant` conversion or a glue helper).
- How `take` gives ownership back (`Shiboken::Object::releaseOwnership` in reverse, as `add` does).
- The test layout: one test file, or added to the existing part tests.
