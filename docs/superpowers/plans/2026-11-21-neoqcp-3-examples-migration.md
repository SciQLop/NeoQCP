# NeoQCP 3.0 — examples migration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every example and doc snippet uses the 3.0 API, and every API gap the rewrite exposes is fixed in the library or logged.

**Architecture:** One library fix first (one text colour rule), then a picture baseline, then one task per example group, then the doc snippets, then a guard test that keeps 2.x idioms out. Examples drive the API: a gap is fixed in the library with a failing test first, never hidden in the example.

**Tech Stack:** C++23, Qt 6.12, meson; QtTest auto-tests; `doc-shots` for doc pictures.

**Spec:** `docs/plans/neoqcp-3/examples-migration.md` (maintainer decision 2026-11-19). 6h deferred item "two colour rules for text": `docs/plans/neoqcp-3/milestone-6h-rulings.md`.

## Global Constraints

- Worktree `/home/jeandet/Documents/prog/NeoQCP-3.0`, branch `neoqcp-3.0`. Never push.
- Builds and suites run on Coder workspace `neoqcp` (`build` with `-Dwith_examples=true`, `build-asan`, `build-fco`). One build per build dir at a time, in the foreground. Never `meson setup` in the local worktree. Never stop the Coder workspace.
- Reference pictures and doc-shots are checked locally under Xvfb (fonts differ on Coder), `-j 4`.
- Commit with explicit pathspecs. Never commit `subprojects/.wraplock`, `subprojects/jkqtmathtext`, untracked `subprojects/*`, `qt.ini`, `.superpowers`, `images/`, `plot.png`, `x/`.
- New source or header files go into `cmake/sources.cmake` too; `python3 tests/cmake/check-sources.py` must pass.
- "Migrated" means (spec): plottables and items through the rect shortcuts (`ax->line`, `ax->colorMap`, `ax->fillBetween`, `ax->ellipse`, `ax->text`, `ax->annotation`, …) or `add<T>(...)`; never `addGraph` / `graph(i)`; keep and use the returned handle; chained handle setters where they read better; layout through `setAxisRectGrid`, `addInset`, `setTitle`; colour bars through the rect's `colorScale()`.
- Each `new QCP…` hit is checked against the API before changing it: some types are still made with `new` and handed over on purpose.
- No `std::*_distribution` in reference scenes. No interim designs, no forwarders, handles not raw pointers, small functions.

## Pre-flight decisions (maintainer approves before Task 1)

- **P-1 One text colour rule: the colour is read when drawing.** Today a plain text item gets the theme colour when it is added. `setTheme` then overwrites *every* text item's colour, including one the user set to red (`QCustomPlot::applyTheme`, `src/core.cpp` around line 937). The annotation instead reads the theme when it draws. The 6h report said a text item "does not recolour" after `setTheme`; that was wrong. It does recolour, and it also loses a colour the user chose. New rule for `QCPItemText` (and so `QCPItemRichText`): a colour the user set is kept across `setTheme`; an unset colour (normal and selected) follows the current theme at draw time. `color()` / `selectedColor()` return the colour that will be drawn (user's, else the theme's, else black / blue off a themed plot). `applyThemeColors` and the item loop in `applyTheme` go away.
- **P-2 Titles, legend and axes keep the push model in this plan.** `setTheme` still restyles them wholesale. Making every themed element keep a user colour is a larger change; it goes to the backlog (`docs/plans/neoqcp-3/examples-findings.md`) unless an example needs it.
- **P-3 The classic demo keeps its shape.** `examples/plots` stays one window with a demo selector and one `setupXDemo(QCustomPlot*)` per demo; each demo starts from `auto ax = customPlot->axisRect();`. The licence banner stays.
- **P-4 Pictures before and after.** Task 2 adds `--shots <dir>` to `examples/plots` (render every demo to PNG through `savePng`, no screen grab) and captures the baseline before any demo changes, into the git-ignored SDD workspace. Every later plots task re-renders and compares; a changed picture is explained in the task report.
- **P-5 Findings.** Each API gap goes in `docs/plans/neoqcp-3/examples-findings.md` (example, what it needed, what the API should offer, fixed-in commit or "backlog"). A gap fixable in one header plus one test is fixed in the task that meets it, failing test first. Anything bigger is logged as backlog and the example uses the best current API.
- **P-6 Old calls on purpose.** `docs/migrating.md`, `docs/snippets/migrating.cpp` and API docs that name the 2.x calls keep them. The guard (Task 10) excludes exactly those.

## Review Focus

- A text item coloured before the add, then `setTheme` twice: keeps its colour both times (Task 1 test `textColourSurvivesSetTheme`).
- A text item with no colour, plot theme switched light → dark → light: draws the current foreground each time (Task 1 test `unsetTextColourFollowsTheTheme`).
- A text item not on any plot: `color()` is black, `selectedColor()` blue, as before (Task 1 test `textColourOffAPlot`).
- A demo whose picture changes by accident in the rewrite (a lost pen, a dropped axis label): caught by the before/after comparison in every plots task.
- A snippet that compiles but now draws something else: caught by eyeballing every changed doc-shot (Task 9).

---

### Task 1: One text colour rule (P-1)

**Files:**
- Modify: `src/items/item-text.h`, `src/items/item-text.cpp`, `src/core.cpp` (`applyTheme`, `registerItem` theme block around line 5749)
- Test: `tests/auto/test-theme/test-theme.{h,cpp}`

**Interfaces:**
- Produces: `QCPItemText::color()` / `selectedColor()` return the drawn colour; `setColor` / `setSelectedColor` unchanged; `applyThemeColors` removed.

- [ ] **Step 1: Write the failing tests** in `test-theme.cpp`:

```cpp
void TestTheme::textColourSurvivesSetTheme()
{
    auto text = mPlot->axisRect()->text(QCP::Pixels { 10, 10 }, QStringLiteral("t"));
    text->setColor(Qt::red);
    std::unique_ptr<QCPTheme> dark(QCPTheme::dark()), light(QCPTheme::light());
    mPlot->setTheme(dark.get());
    QCOMPARE(text->color(), QColor(Qt::red));
    mPlot->setTheme(light.get());
    QCOMPARE(text->color(), QColor(Qt::red));
    mPlot->setTheme(nullptr);
}

void TestTheme::unsetTextColourFollowsTheTheme()
{
    auto text = mPlot->axisRect()->text(QCP::Pixels { 10, 10 }, QStringLiteral("t"));
    std::unique_ptr<QCPTheme> dark(QCPTheme::dark()), light(QCPTheme::light());
    mPlot->setTheme(dark.get());
    QCOMPARE(text->color(), dark->foreground());
    QCOMPARE(text->selectedColor(), dark->selection());
    mPlot->setTheme(light.get());
    QCOMPARE(text->color(), light->foreground());
    mPlot->setTheme(nullptr);
}

void TestTheme::textColourOffAPlot()
{
    QCPItemText text;
    QCOMPARE(text.color(), QColor(Qt::black));
    QCOMPARE(text.selectedColor(), QColor(Qt::blue));
}
```

Also add a draw-level check in the same file: render a dark-themed plot holding a red text item and an unset one with `toPixmap`, switch to light, render again; assert a red pixel inside the red item's box in both images, and the unset item's box contains the current foreground. Adapt `itemColorsGivenBeforeTheAdd` only if it fails for a reason P-1 intends (it should still pass). Check how `setTheme` owns its argument before choosing `unique_ptr` vs `delete` (follow the existing tests).

- [ ] **Step 2: Run, expect FAIL** — `textColourSurvivesSetTheme` fails (red becomes the dark foreground). Run on Coder: `meson test -C build test-theme --print-errorlogs`.
- [ ] **Step 3: Implement.** Store the user's colours as `std::optional<QColor>`; `color()` resolves user → parent plot's theme → default; the draw path uses the resolved colour. Remove `applyThemeColors`, `mColorFromTheme`, `mSelectedColorFromTheme`, the text-item loop in `applyTheme` and the theme block in the item registration. `setTheme` must still repaint (the draw-level test proves it). Update the `QCPItemText` class doc with the rule in one sentence.
- [ ] **Step 4: Run the whole suite on Coder** (`build`, `build-asan`, `build-fco`): all pass, no sanitizer report. Locally under Xvfb: `test-theme` and the reference pictures.
- [ ] **Step 5: Commit** `fix(theme): a text item keeps a colour it was given; an unset one follows the theme at draw time`.

### Task 2: Demo pictures baseline and findings log (P-4, P-5)

**Files:**
- Modify: `examples/plots/main.cpp`, `examples/plots/mainwindow.{h,cpp}`
- Create: `docs/plans/neoqcp-3/examples-findings.md`

- [ ] **Step 1:** Add `--shots <dir>`: for each demo index, `setupDemo(i)`, `replot()`, `savePng(dir/NN-<name>.png, 800, 600)`, then exit 0. Realtime demos render one frame with their timer stopped. Remove the dead `screenShot` / `allScreenShots` screen-grab code (it uses `qApp->desktop()`, gone in Qt 6) and their commented-out timers.
- [ ] **Step 2:** The local build has no examples and must not be reconfigured, so the shots come from Coder: build `build` there, run `xvfb-run -a env QT_QPA_PLATFORM=xcb build/examples/plots/<binary> --shots ~/shots-before`, rsync the PNGs to `<sdd workspace>/shots-before/`. Before and after both come from Coder, so its fonts don't matter.
- [ ] **Step 3:** Look at every PNG (22 demos + playground): each shows its demo, none blank.
- [ ] **Step 4:** Create `examples-findings.md` with a header and an empty table: `| # | Example | Needed | API should offer | Status (commit or backlog) |`.
- [ ] **Step 5: Commit** `examples(plots): --shots renders every demo to PNG; findings log`.

### Tasks 3–5: `examples/plots` demos

Same steps for each; only the demo list differs.

- **Task 3:** Quadratic, Simple, SincScatter, ScatterStyle, LineStyle, ScatterPixmap, Date, TextureBrush.
- **Task 4:** MultiAxis, Logarithmic, RealtimeData (+ `realtimeDataSlot`), ParametricCurve, BarChart, Statistical, SimpleItem.
- **Task 5:** Item (+ `bracketDataSlot`), Styled, AdvancedAxes, ColorMap, Financial, PolarPlot, Playground.

**Files:** `examples/plots/mainwindow.{h,cpp}`; library files for any finding fixed in-task (P-5); `docs/plans/neoqcp-3/examples-findings.md`.

- [ ] **Step 1:** Rewrite each listed demo in the 3.0 style (Global Constraints). Slots that look graphs up by index keep the handle in a `MainWindow` member instead.
- [ ] **Step 2:** For each API gap: log it; if it fits P-5's size, write the failing library test, see it fail, fix, see it pass, then use it in the demo.
- [ ] **Step 3:** Build on Coder `build` with examples; run `--shots` to `<sdd workspace>/shots-after/`; compare each listed demo with its baseline. Report every visible difference with its cause; a difference that is a regression is fixed.
- [ ] **Step 4:** `grep -nE 'addGraph|->graph\(|new QCP|addPlottable|addItem'` over the rewritten functions: only hits justified in the report.
- [ ] **Step 5:** Whole suite on Coder `build` passes (plus `build-asan` if library code changed).
- [ ] **Step 6: Commit** `examples(plots): <demo names> in the 3.0 style` (library fixes as their own commits before it).

### Task 6: Interactions, theme demo, wasm gallery

**Files:** `examples/interactions/*`, `examples/theme-demo/main.cpp`, `examples/wasm-gallery/*`, findings log.

- [ ] **Step 1:** Rewrite. Titles through `setTitle`; graphs held as handles (the interactions demo's "add / remove / selected graph" logic works on `axisRect()->graphs()` or kept handles, never `graph(i)`). The theme demo shows P-1: a text item with a chosen colour and one without, so a theme switch shows both rules.
- [ ] **Step 2:** Findings as in Tasks 3–5.
- [ ] **Step 3:** Build on Coder; run each under `xvfb-run` with `QT_QPA_PLATFORM=xcb timeout 10`: exits by timeout, no warning or crash in the output. The wasm gallery only needs to compile on desktop (the wasm build is CI's job).
- [ ] **Step 4: Commit** `examples: interactions, theme demo and wasm gallery in the 3.0 style`.

### Task 7: Scrollbar, text-document integration, axis tags, custom drawable

Same steps as Task 6 for `examples/scrollbar-axis-range-control`, `examples/text-document-integration`, `examples/axis-tags`, `examples/custom-drawable`. The last two have no 2.x calls: check their style only (raw `QCP…*` held by the user, manual `delete`, index lookups, one setter per line where a chain reads better). Commit `examples: scrollbar, text document, axis tags, custom drawable in the 3.0 style`.

### Task 8: User-code targets polish

**Files:** `examples/user-code/*/*.cpp`, `examples/user-code/*.cpp`, `examples/user-code/README.md`.

- [ ] **Step 1:** Chain axis setters where it reads better; remove leftovers the milestone-6 "compile unchanged" rule kept (unused variables — e.g. the unused `auto graph` in the annotations snippet noted in 6h — repeated setup, comments that explain code instead of the source link). Behaviour unchanged.
- [ ] **Step 2:** Build on Coder; the reference pictures built from these programs (`annotations-target` and the other user-code targets) still pass locally under Xvfb.
- [ ] **Step 3: Commit** `examples(user-code): polish the milestone-6 targets`.

### Task 9: Doc snippets

**Files:** `docs/snippets/*.cpp` except `migrating.cpp`; the `.md` guides only where they quote changed code; `docs/images/*` regenerated.

- [ ] **Step 1:** Rewrite every 2.x idiom in `axes, concepts, export, gallery, graphs, items, layout, plottables, polar, styling, systems` (68 hits on 2026-11-21) and check the rest for style. `QCPAxisTickerLog` and the like: use the 3.0 way to set a ticker if one exists, else log a finding.
- [ ] **Step 2:** Run the `doc-snippets` test on Coder `build`. Then render the images locally (existing local build dir, `ninja -j 4 doc-shots`, run under Xvfb into `docs/images/`), because the committed images use local fonts.
- [ ] **Step 3:** Look at every image that changed (`git diff --stat docs/images`): each change explained.
- [ ] **Step 4: Commit** `docs: snippets in the 3.0 style`.

### Task 10: Guard against 2.x idioms

**Files:**
- Create: `tests/check-old-idioms.py`
- Modify: `tests/meson.build` (register it as a test), `.github` CMake job only if `check-sources.py` is wired there and this belongs next to it.

- [ ] **Step 1:** The script greps `examples/` and `docs/snippets/` for `addGraph`, `->graph(`, `addPlottable`, `addItem`, and `new QCP` followed by a type in an explicit deny list (`QCPAxisRect`, `QCPColorScale`, `QCPTextElement`, `QCPGraph`, `QCPItem\w+`), excluding `docs/snippets/migrating.cpp`. It prints each hit as `file:line` and exits 1 on any. Data, not logic: the patterns and exclusions are two lists at the top.
- [ ] **Step 2:** Run it on the tree before this task's other changes would matter: expect exit 0 (Tasks 3–9 removed all hits). Temporarily add `plot.addGraph();` to a snippet: expect exit 1 naming that line; revert.
- [ ] **Step 3:** Whole suite on Coder (`build`, `build-asan`, `build-fco`) and locally `auto-tests`: read the totals.
- [ ] **Step 4: Commit** `test: keep 2.x idioms out of the examples and snippets`.
