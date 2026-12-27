# NeoQCP 3.0: API and code review, rulings and deferred items

Two reviewers read the public API and the code of `c5966818` on 2026-12-26: one in the manner of Scott Meyers and Kevlin
Henney, and Mistral. Every claim was checked against the code, most of them by running it. The user then asked for all the
bug fixes and nine API changes. The work was done in four parts, each reviewed again before it was merged: bugs, theme,
data and options, wide renames.

## Decisions

- **A wrong index is a misuse.** `plottable(i)`, `graph(i)`, `item(i)`, `layer(i)` and `axisRect(i)` report it, and the
  default handler stops a debug build. A loop that ran until the handle was empty must use the count.
  `axisRect(0)` of a plot without a rect stays silent: "nothing there" is a normal answer.
- **A part follows the theme until its colour is set.** The setter claims the colour. A C++ subclass that writes `mPen`
  itself has claimed nothing, so it must use the setter. No call gives a colour back to the theme.
- **Shortcuts set only the options that are given.** An unset pen stays with the theme.
- **Doubles are viewed, not copied, on the way in.** Appended rows are copied once, into the plottable. The first
  `addData()` after a moved `float` container makes one copy into doubles.
- **An export draws with the plottable's own contours**, so the labels and levels of the last draw are always known. The
  screen marches its lines once more afterwards.
- **A step that is a power of the tick step is the nearest power**, below one too. 2.x took the next larger one there.
- **`alreadySorted` is not checked in a release build**: the caller has promised it.
- **A fit takes named options, never a bare number or flag.** `rescale(0.1)` meant `rescale(true)`.
- **A colour map's fit is of all the data as it is now.** The bounds are kept only for a source that says its values
  cannot change (`QCPDataSource2D::isImmutable()`); an array the plot only views is searched at each call.
- **A polar area fits its radial axes**, every plottable on each, with the axis' margin.
- **`replot()` draws now, `requestReplot()` once on the next turn.** Neither takes an argument, so any signal connects.
- **`delete handle` does not compile.** A second, deleted pointer conversion does it. The price: `bool b = h;` needs
  `bool(h)`; a call with one overload for a pointer and one for `bool` needs `h.get()`; `*h` is an operator of its own
  that stops the program on an empty handle. If the overload case ever matters more, revert `6db202e6` alone.
- **Label renderers are shared.** Null is the default renderer, whichever that is when the axis draws;
  `QCPLabelRenderer::plainRenderer()` draws plain text.
- **Internals have one door**, `qcp::detail::Internals` in `src/internals.h`, which `qcustomplot.h` does not include. No
  plot type needs it.
- **Python knows the shared pointers a signal carries.** A slot with an argument on `tickerChanged` or
  `labelRendererChanged` was never called, and with a ticker the program crashed.

## Declined

- `rescale({0.1})` as a trap: a double to a bool in braces does not compile. A test pins it.
- One option struct for several calls: a field that one of the calls ignores is the fault this round removes.
- `plot.xAxis` as a function, and one namespace instead of `QCP::` and `qcp::`: skipped by agreement.
- Comparing a handle with a raw pointer: it is identity, on purpose, and documented.

## Second round, 2026-12-27: less code

The user said yes to two more points; design in `docs/superpowers/specs/2026-12-27-neoqcp-3-less-code-design.md`.

- **Five old features are gone**: the item creation mode, the bracket decorator, `timeSeriesToOhlc()`, `saveBmp()` and
  `QCPAxisTickerTime`. An item is drawn with a Qt event filter, not with a `mousePress` slot: the signal comes after the
  plot has taken the press, and the plot would pan.
- **A plain setter is one line**, `change(member, value, &Class::signal)`: store, redraw, emit. The value is stored before
  the redraw step runs. Setters that clamp, check, or redraw nothing on purpose stay written out.
- The helper takes no explicit object parameter: Shiboken reads the headers as C++20.
- **Left as they are**: `feed()` of the plottables (three lines each, nothing to win) and `QCPGraphFeed` on `QCPRowsFeed`
  (every method would be overridden).
- **Bug found on the way**: the margin of an axis was sometimes measured with the selected label font, so the plot area
  jumped. It is always the unselected one now.

## Open, for the user

- `setRange(position, size, alignment)`: the second number is a size, and the name does not say so.
- The `Self` parameter of the ops classes; a check that every setter has its fluent form; one word each for column,
  component, owner and index; the old item position setters; the long functions.
- `QCPRowsFeed` takes no braced lists. Some refusals still only print a debug line.
