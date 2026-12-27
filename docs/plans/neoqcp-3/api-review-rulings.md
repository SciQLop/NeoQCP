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

## Declined

- `rescale({0.1})` as a trap: a double to a bool in braces does not compile. A test pins it.
- One option struct for several calls: a field that one of the calls ignores is the fault this round removes.
- `plot.xAxis` as a function, and one namespace instead of `QCP::` and `qcp::`: skipped by agreement.
- Comparing a handle with a raw pointer: it is identity, on purpose, and documented.

## Open, for the user

- Remove the item creation mode, the bracket decorator, `timeSeriesToOhlc`, `saveBmp`, `QCPAxisTickerTime`.
- The duplicated-code refactors.
- `setRange(position, size, alignment)`: the second number is a size, and the name does not say so.
- The `Self` parameter of the ops classes; a check that every setter has its fluent form; one word each for column,
  component, owner and index; the old item position setters; the long functions.
- `QCPRowsFeed` takes no braced lists. Some refusals still only print a debug line.
