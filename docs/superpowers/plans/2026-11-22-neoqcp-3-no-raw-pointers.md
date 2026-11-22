# NeoQCP 3.0 no raw pointers in the user API Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development to implement this plan
> task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** no public getter hands out a raw pointer or a plain handle where a fluent one exists; an object given
away is a `std::unique_ptr`.

**Architecture:** name the fluent handle classes in a forward-declaration header so a getter can return one where
its type is incomplete (declared in the header, defined in the `.cpp`); NVI for virtual getters; a sub-object
handle that watches the owning QObject for parts that are not QObjects; `unique_ptr` for take.

**Tech Stack:** C++23, Qt 6.12, meson, QtTest.

**Spec:** maintainer 2026-11-22: the include cycle "should not be an excuse to not do it and leak raw pointers";
`takeAt()` returns a `unique_ptr` and the element is unparented. Runs before
`2026-11-22-neoqcp-3-strong-types.md` (same signatures).

## Global Constraints

- Branch `neoqcp-3.0`; explicit pathspecs; never commit `.superpowers`, `qt.ini`, `images/`, `plot.png`, `x/`,
  `subprojects/*`; never push.
- A failing test before every change; for a return type, a `static_assert(std::is_same_v<decltype(...), ...>)` in
  `tests/auto/test-handle` plus a runtime test of the chained call.
- No twins, no forwarders: the new return type replaces the old; every caller in src, examples, docs/snippets,
  tests moves. `tests/check-old-idioms.py` gains removed spellings.
- Getters stay ordinary (non-template) member functions: the Python bindings must be able to wrap them.
- Signals are out of scope (they keep raw pointers; revisit with the Python bindings).
- `docs/concepts.md`: the "stay plain" and "stay raw" paragraphs shrink to what is left, each with its reason.

## Review Focus

- A getter declared in a header where its type is incomplete: a TU that includes only that header and does not
  call the getter must still compile (check with one test TU including only the header).
- `takeAt` / `take`: the taken element has no parent, outlives the plot, and can be added back; a plot destroyed
  while the caller holds it does not double-free (ASan).
- Sub-object handles: the owner deleted → every access reports misuse, no dangling read (ASan).
- Library hot paths keep their raw `…Raw()` helpers (private), so per-frame loops do not gain a QPointer per
  element.
- A subclass of `QCustomPlot` (tests, examples) that used a protected raw helper still compiles or moves to the
  public handle getter.

---

### Task 1: inventory

**Files:** create `docs/plans/neoqcp-3/raw-pointers-inventory.md`. No code.

- [ ] Every public or protected member of an exported class (and every `*Ops` class) that returns `T*`,
  `QList<T*>`, `const QList<T*>&` with `T` a NeoQCP type, or returns a plain `QCPHandle<T>` where `T` has a fluent
  ops class. One row each: id, file:line, access, signature, category (A plain-handle getter blocked by an include
  cycle; B virtual getter; C take; D non-QObject part; E protected raw helper; F other), proposed new signature,
  caller count (src/examples/docs/tests).
- [ ] A second table: public setters/functions taking `T*` or `QList<T*>` (count only, with a one-line note on what
  a handle form would be). The controller decides their scope after reading it.
- [ ] Private members are not listed.

### Task 2: the forward-declaration header and the plain getters (category A)

**Files:** create `src/handle-fwd.h` (in `cmake/sources.cmake`); the headers of every A row.

- [ ] `src/handle-fwd.h` forward-declares each fluent ops class template with its default template arguments (the
  only place they appear; the definitions include it and drop theirs).
- [ ] Every A getter returns the ops type named directly (e.g. `QCPAxisRectOps<QCPAxisRect>`), declared in the
  header, defined in the `.cpp`.
- [ ] Tests: per getter a static_assert and a chained call (`axis.axisRect().setMinimumMargins(...)`); one TU that
  includes only `axis/axis.h` and compiles.

### Task 3: virtual getters (category B)

- [ ] Public non-virtual getter returning the handle; the virtual becomes private (`doX()` returning `T*`); a
  derived class that narrowed the type declares its own public getter returning the narrower handle.
- [ ] Tests: static_assert per class; calling through a base handle and a derived handle gives the same object.

### Task 4: take gives ownership (category C)

- [ ] `QCPLayout::takeAt(int)` and `take(QCPLayoutElement*)` (and overrides, the legend's included) return
  `std::unique_ptr<QCPLayoutElement>`; the element is removed, unparented (`setParent(nullptr)`), and loses its
  plot link as `QCustomPlot::take` does for plottables. `Q_INVOKABLE` goes. `remove`/`removeAt` delete as before.
- [ ] Tests: taken element has `parent() == nullptr`; it survives the plot's deletion (ASan clean); added back
  to a layout it draws; a bad index → misuse, `nullptr`.

### Task 5: parts that are not QObjects (category D)

- [ ] One sub-object handle template (owner `QPointer` + part pointer; access with a dead owner reports misuse) in
  `src/handle.h`; positions, anchors, the selection decorator, `QCPColorMapData`, `interface1D()` getters return
  it (with the fluent setters they need, e.g. position `set(QCP::Position)`).
- [ ] Tests: access after deleting the owner → misuse report, no crash (ASan); one chained call per part.

### Task 6: the rest (category F)

- [ ] Handle lists for R01, R02, R43; R40/R44 out of the public API (or handles if a caller outside src needs
  them); R64 protected; R71/R72 return `QCPHandle<QCPTheme>`. Protected raw helpers (category E) stay: they are the
  subclass-author API on hot paths (`docs/concepts.md` says so).

### Task 7: parameters take handles (inventory table 2)

- [ ] Public setters and functions taking a plot object take `const QCPHandle<T>&` (the `*Ops` setters too); a
  dead handle is a misuse report and changes nothing; `nullptr` still means "unset". A `Q_PROPERTY` WRITE names a
  private pointer setter. Anchors, label renderers and colour map data stay pointers (not QObjects).
- [ ] Tests: per group, a dead handle → misuse, state unchanged; `nullptr` → unset.

### Task 8: docs

- [ ] `docs/concepts.md` handle section rewritten to the new rule; `docs/migrating.md` one line per changed
  signature group; guard script lines.
