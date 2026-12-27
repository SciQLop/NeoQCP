# NeoQCP 3.0: five old features go, repeated code is written once

The maintainer said yes to both on 2026-12-27. Removals are cheap before 3.0 and hard after it. The clean-up changes no
public name and no pixel.

Measured on `f8961270`: 1550 lines of `src/**/*.cpp` repeat a function body of another class word for word, and 380 setters
that emit take 4300 lines, most of them with the same steps: compare, redraw, assign, emit.

## Part 1: removals

| Goes | Stays | Instead |
|---|---|---|
| item creation mode (`setItemCreator`, `setItemPositioner`, `setCreationModeEnabled`, `setCreationModifier`, their signals and properties, `QCPItemCreationState`) | items, drags, `QCPAxisRect::add` | a mouse handler that adds an item |
| `QCPSelectionDecoratorBracket` | `QCPSelectionDecorator` and its virtual `drawDecoration()`; `QCPItemBracket` is another class and stays | subclass the decorator |
| `QCPFinancial::timeSeriesToOhlc()` | `setData()` with candles | bin the series before the call |
| `QCustomPlot::saveBmp()` | `savePng`, `saveJpg`, `savePdf`, `saveRastered` | `saveRastered(file, options, "BMP")` or its present form |
| `QCPAxisTickerTime` | `QCPAxisTickerDateTime` and the others | `QCPAxisTickerDateTime` in UTC below a day, or a ticker of one's own |

No forwarders and no deprecated names. Every trace goes: code, tests of the feature, guide, snippets, pictures, examples,
Python bindings and their tests, build lists. The migration page says what to use instead.

## Part 2: a plain setter is one line

One protected function next to `update()` does the four steps:

```cpp
void QCPItemLine::setHead(const QCPLineEnding& head) { change(mHead, head, &QCPItemLine::headChanged); }
```

It opens an emission scope, returns when the value is the same, calls `update()`, assigns and emits. A setter that claims a
theme colour keeps that line before it. A setter that does more (checks, conversion, several members, another object to
tell) uses it where it still reads well, and stays as it is where it does not.

## Part 3: bodies that several classes repeat

Contour setters of `QCPColorMap` and `QCPHistogram2D`, `feed()` of 13 plottables, colour renderer updates, rows helpers,
the `add<T>` forms in `construct.h`, and the blocks the Python type system repeats for each plottable.

## Approaches

- **A function template for setters** (picked): keeps each class's signal, property and Python name.
- A base class for pens, one for the two polar axes: Qt signals cannot live in a class template, the bases would show in the
  API and in Python, and little is left to share once the setters are one line.
- Macros for the 470 forwarders of the handle classes: declined. They would shorten the headers, but they hide the
  signatures from completion, from the documentation and from error messages.

## Rules

- No behaviour change in parts 2 and 3: same signals, same order, same number of redraws, same misuse reports, same pixels.
- A shared function is only made when the callers get shorter and easier to read.
- Not in this round: the old item position setters, the long functions (`binHexagons`, the replay).
