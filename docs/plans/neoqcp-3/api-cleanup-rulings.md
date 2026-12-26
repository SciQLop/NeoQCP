# NeoQCP 3.0 — API clean-up: rulings and results

Project 4, first stage. `53032c99..` the commit that adds this file. Design:
`docs/superpowers/specs/2026-12-26-neoqcp-3-api-cleanup-design.md`. What changes for users, in `docs/migrating.md`: "Rows are
`qsizetype`", "Cells and drag axes", "Item positions take a QCP::Position", "Pixel lengths", "Angles and widths" and
"Structs, durations and number formats".

## Rulings made on the way

1. **`setCoords()` and `setPixelPosition()` are gone everywhere.** Two more positions cover what only they could say: a ratio
   of the viewport (`QCP::ViewportRatio`) and a ratio with a pixel offset (`QCP::RatioOffset`).
2. **A position keeps the pixel offset of a ratio.** Reading a position and setting it again used to lose it.
3. **A fraction of a pixel is rounded** where the library counts whole pixels (margins, sizes of a layout, icon sizes). It
   is kept where lengths are floating point (pens, ends of lines, tick label padding of items).
4. **A copied theme copies every property**, by the meta-object: a property added later is copied too.
5. **Marker sizes compare exactly**, like all other values. Two sizes that differ by a rounding error make two markers in
   the cache, which costs memory and changes no picture.
6. **`setNumberFormat("g")` is `{ .format = 'g', .beautiful = false }`.** The struct's default is the axis' default, `"gb"`.
   `docs/migrating.md` has a row for it.
7. **Python writes `None_` for an enum value called `None`** (`QCPItemSpan.HitPart.None_`): `None` is a keyword there.
8. **`float(length)` works in Python** through a slot the module fills at import: shiboken does not map `__float__`.
9. **Durations are whole milliseconds in Python**, not `timedelta`: PySide converts `std::chrono::milliseconds` already, and a
   second converter for the same type would change its own calls (`QTimer`) in the user's program.

## Reviews

A review of all commits by another model (DeepSeek V4 Pro): no change in what is drawn. Of its 4 findings one became
ruling 6, one is ruling 5, one lists removed overloads that no longer compile (intended), and one is a class kept for the
life of the process (intended).

## Results

- C++, Python and the display run pass, and so does the C++ suite with the address sanitizer. No reference picture changed.
- `QCP::Length` is a union in the Python signatures: a number, `QCP.PixelLength` or `QCP.RatioLength`.
- A signature shows a default as Python writes it: `QCP.PixelLength(6)`.
- Two faults were found by the security review of the last commits, and fixed: a tuple given for a cell index asked its own converter
  without end, and a number larger than 32 bits was cut instead of refused.
