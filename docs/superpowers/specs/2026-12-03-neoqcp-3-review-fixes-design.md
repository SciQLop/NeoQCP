# NeoQCP 3.0 — fixes from the Vibe API and code-quality reviews: design

Agreed with the maintainer on 2026-12-03, after two Mistral Vibe reviews of branch `neoqcp-3.0` at 49bee927: one of
the user API (9 findings), one of `src/` against the maintainer's code style rules (22 findings). Every finding was
checked against the code by Claude before this design; all hold, with the corrections noted below.

## Intent

The 3.0 API promises handles everywhere, no casts, no `new`, and a matplotlib-like one-call path. The reviews found
the places where that promise still breaks, mostly 2.x shapes the 3.0 work never reached. The code review found
large 2.x functions, copied logic and a few mechanical gaps. Both go before Python step 2, because several API fixes
(raw anchors, raw item callbacks, the writable `component(i)`) are also shapes the bindings would have to work around.

## Decisions (maintainer, 2026-12-03)

- **All findings are addressed.**
- **New one-call shortcuts take matplotlib's names** ("MPL names are more common; the class name is a detail"):
  `bar`, `scatter`, `errorbar`, `hist`, `boxplot`, `axvline`, `axhline`, `axvspan`, `axhspan`. Where matplotlib
  has no call, a short plain name: `curve`, `candlestick`, `rect`, `arrow`, `tracer`. The existing `line`,
  `fillBetween`, `colorMap`, `text`, `annotation`, `ellipse`, `zoomIndicator` stay.
- **No exception to "handles everywhere" for item positions and anchors.** Ruling R-3 of milestone 5b kept them raw
  because a handle then needed a `QObject`; part handles (`QCPItemPositionOps`, `QCPItemAnchorOps`) now cover parts
  that are not. Binding convenience is not a reason (the Python spec's anti-goal). The members keep their 2.x names
  and become part handles, so `label->position->setCoords(...)` still compiles.
- **Signals keep raw pointers**, as Qt does (`docs/concepts.md`, "What stays raw"). The item creation callbacks are
  not signals and get typed handles.

## Decided by Claude (the maintainer may override)

- **Axes in the options, not a second overload:** `QCPLineOptions` (and the options of every new plottable shortcut)
  gain `keyAxis` and `valueAxis` handles. Named options read like the rest of the shortcut API and map to Python
  keyword arguments.
- **`errorbar` draws through the graph's own error-bar components** (`setComponentErrorBars`), not a separate
  `QCPErrorBars`: one plottable, one legend entry, the graph's linked-handle behaviour.
- **`[[nodiscard]]` sweep follows the existing rule** (memory `feedback-nodiscard-returns`): queries get it; an action
  whose `bool` only says "it worked" becomes `void` (misuse is already reported); creators returning handles and
  chainable setters are exempt. The review's ~176 count includes exempt creators.
- **Brace style finding dropped:** style only, and clang-format is never run on this repository.
- **Refactors are behaviour-preserving:** the existing suite and the reference pictures are their tests; a refactor
  that changes a picture is a bug in the refactor.

## Non-goals

- Renaming the existing shortcuts to matplotlib names (`line` → `plot`): `line` was accepted in the user test.
- A pyplot-style global figure (Python step 5).
- Any change to SciQLopPlots.

## Anti-goals

- A deprecated forwarder or a second, raw spelling kept "for compatibility" (no interim designs, NeoQCP-only APIs).
- A refactor that moves code without making the function read at one level of abstraction.
