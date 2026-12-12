# Python bindings step 2: rulings and deferred minors

Copied from the subagent-driven-development ledger before the workspace was deleted (2026-12-09).
Branch `neoqcp-3.0-python-step2`, 8a7d95ef..HEAD. Each ruling: what was decided, why, and what it costs if wrong.

## Rulings, in the order they were made

- Ruling: Task 1's export and non-blank PNG tests may pass before any change — they pin untested step-1 leftovers, not bugs; the exact-target-name test is the RED — cost if wrong: two tests that never failed.
- Ruling: Coder tree ~/NeoQCP-3.0 is synced from this worktree by absolute path: `rsync -a --delete --exclude 'build*/' --exclude '.venv*/' --exclude .git/ --exclude .superpowers/ --exclude qt.ini --exclude 'subprojects/*/' --exclude 'subprojects/packagecache/' --exclude opencode.json -e coder-rsh /home/jeandet/Documents/prog/NeoQCP-3.0-review/ neoqcp:NeoQCP-3.0/`, then touch changed files there; check `ls python/` before trusting it — cost if wrong: a resync.
- Ruling: depend_files is a configure-time glob of src/**/*.h* instead of the moc header list — bindings.h reaches headers the moc/extra_files lists miss, so the brief's "reuse the existing list" would leave bindings stale; a new header joins after a meson regeneration — cost if wrong: one stale build after adding a header.
- Ruling: the exact target name is NeoQCPBindings.abi3 (limited API), hard-coded in python/NeoQCPBindings/meson.build — fails loudly if limited_api is dropped — cost if wrong: one-line change.
- Task 1: review Needs fixes — Important: NeoQCPBindings.abi3 hard-coded breaks Windows (.pyd target is NeoQCPBindings). Ruling: generator accepts exact name or name+".abi3", clear not-found error — cost: none.
- Task 2: review Needs fixes — I1 surface test covers 5/13 classes (+ latent plotLayoutRaw/areasRaw/areaAtRaw); I2 true_property test misses private-WRITE properties. Ruling: private-WRITE properties read fine and writing works or raises a Python exception, never crashes — cost: none.
- Ruling: QCustomPlot.theme/selectionRect unreadable under true_property (QCPTheme/QCPSelectionRect unbound) is accepted for now; Task 12 binds QCPTheme and must make plot.theme readable and decide what writing None does; Task 13 binds QCPSelectionRect — cost: two properties wait.
- Ruling: the hook and keep-alive go into each part type's own conversion to Python, so every path (return, signal arg, list element) is covered; per-function rules removed where that holds; an inventory test pins every part-returning method — cost if wrong: a later round.
- Ruling: the implementer may meson-setup a separate debug bindings dir build-py-dbg on Coder to prove the debug-build abort is replaced by a warning — the brief requires that proof and build-py is release — cost: one extra build dir on Coder.
- Task 4: review Approved (0 Critical/Important). Ruling: re-graded minors 1-3 to fix-round items — 33 pasted thread checks (copied logic + one C++ row per entry point was required), warning-as-error left set outside a bound call (later SystemError: a bug), no finalizing guard (hang: a bug) — cost: one round.
- Ruling: warnMisuse never leaves a Python error set; when the warning machinery raises (an 'error' filter), the exception goes to PyErr_WriteUnraisable at once, on every thread — a misuse report cannot know whether a bound wrapper will check the error (event loop, queued slot), and a stale error breaks later slots and hides later reports — cost if wrong: under -W error, misuse inside a direct call is reported through sys.unraisablehook instead of raising in the caller; the default warning path is unchanged
- Ruling: a line built from a numpy buffer is a read-only view, so addData/removeData on it gives the 'needs a source the graph owns' misuse, as in C++ with a span source — zero-copy was the point and growing a view is impossible — cost if wrong: add copy-on-grow later; Task 14 docs must say 'pass a list or call setData again to append'
- Ruling: unsorted or non-finite keys are copied once into the owned, sorted path; sorted finite buffers stay views — a view cannot be sorted in place without mutating the caller's array — cost if wrong: one copy for unsorted input
- Ruling: 2-D C-order (n,k) values stay copied once (simplify: comment names it; upgrade = strided span source) — the plan already accepted one copy for strided input — cost: one copy for 2-D
- Ruling: re-graded to fix items: complex dtype silently drops the imaginary part (garbage read, Review Focus 2); empty arrays + key/value length mismatch untested (crash risk, anti-goal)
- Ruling: setData drops C++'s alreadySorted (sortedness is detected) — a dead flag in Python — cost: TypeError for a caller passing it
- Ruling: the brief's neoqcpMultiSource is named viewSourceOf/setDataInPlace in glue-buffers.h; later dispatches get the real names — cost: none
- Ruling: the picture test skips with a stated reason when NEOQCP_CPP_BUILD is unset; Task 14 must wire a Linux CI job that builds the examples and sets it, so the check really runs in CI — the wheel job has no C++ example build — cost if wrong: the picture check is silent in CI until Task 14 (ledgered as a Task 14 must-do)
- Ruling: NEOQCP_CPP_BUILD env var replaces the python/meson.build change, unless build-py itself builds the examples — the C++ tree and the bindings tree are separate meson builds — cost: one env var to set
- Ruling: assert_same_picture(a, b, out_dir) with three arguments is the interface later tasks use — failure images need a place — cost: none
- Ruling: Tasks 7–11 share one plan heading; each brief = that shared section + its table row — cost: none
- Ruling: Task 8 also fixes the axisClick must-fix bug (QCPAxis::SelectablePart signal argument does not convert) — it binds the first signal with a C++ argument (keyPress/QKeyEvent), same machinery — cost: a larger Task 8
- Ruling: ⚠️ QKeyEvent kept by a Python slot after keyPress returns may dangle (anti-goal crash) — Task 12 (shortcuts/keys) must test it under debug+ASan and fix (copy the event or invalidate the wrapper after emit) — cost: a crash in user code storing events
- Ruling: fillBetween returns None while C++ returns a handle — Task 13 (coverage sweep) returns the QCPFillBetween part object so users can restyle/remove the fill — cost: users index plottable(n) until then
- Ruling: insert Task 8b before Task 9 — fix the bindings not regenerating after typesystem.xml/glue edits — every remaining task edits the typesystem and pays for stale wrappers — cost: one small task
- Ruling: the Coder sync becomes 'rsync -rlpc --delete ...' (no -t; checksum decides, changed files get a fresh mtime) in every later dispatch; the build-system MUST-FIX is withdrawn — not a code bug; it also explains Task 7's debug-only crash — cost: -c reads every file on both sides (small tree, fine)
- Ruling: 2-D axes follow the 1-D rule — an axis the C++ 2-D contract requires sorted that is unsorted or non-finite goes to the copy path: drop non-finite axis entries with their z rows/cols, sort the axis and permute z to match — consistent with Task 5, picture is right instead of silently wrong — cost: one copy for such input
- Ruling: re-graded to fix: UNRECOGNIZED QCPColorGradient warnings (test-output noise likely from this diff); empty z with non-empty axes raises ValueError
- Task 9: Ruling: pre-existing QCPRange/QCPScale UNRECOGNIZED warnings → Task 13; step-2-added ones (gpViridis default, setGradient Union) fixed in round 1 or explained — they predate this task — cost: noisy import warnings until Task 13
- Task 9: Ruling: all UNRECOGNIZED warnings (incl. step-2 gpViridis default + setGradient Union) → Task 13 — same root cause as the pre-existing ones (signature parser can't resolve value types: init ordering), and dropping the preset conversion would remove setGradient(preset) — cost: noisy import warnings until Task 13
- Task 11: Ruling: I1/I2 (positions, anchors, AnchorOffset, the 7 QCP::Position forms, getters) stay in Task 11, not Task 13 — the brief's row 11 lists them — cost: a longer task
- Task 11: Ruling: I3 removed natives (setTextStyle, 2-arg setTitle, glyphSize, operator==, copy ctors) must be restored in Task 11 by add-function/inject-code if the generator can't — full-API goal — cost: some hand-written glue
- Task 12: Ruling: the key-event wrapper invalidation must live in the bindings (inject code after offerKey in the wrapper's keyPressEvent/keyReleaseEvent), and the C++ setKeyEventHandler hook is removed; keep it only if that route provably fails, then with a C++ test — NeoQCP API is never bent for a consumer — cost: a little injected code
- Ruling: Task 13 split into 13a (carried must-fix bugs + gaps, task-13a-carry.md) then 13b (the brief's 30-program coverage sweep) — Task 13 owns ~12 carried items on top of the sweep; one Haiku context would not hold both — cost: one extra review cycle
- Task 13a: Ruling: item 2 residue (~30 UNRECOGNIZED: QCPHandle<...>, handle vectors, QVariant*, templates) → Task 13b, which binds the remaining public types — cost: help()/inspect.signature show raw names until 13b
- Task 13a: Ruling: M2 (restaged pending source loses staged colour values) re-graded to a fix — silent data loss — and item 6 PARTIAL (fill returned as QCPPlottable) enter fix round 1
- Task 13a: Ruling: M2 closed as matching C++ (appending without colours clears colour values in C++ too) — keeping colours on append is a C++ API decision, out of scope — cost: users re-set colours after appending
- Task 13a: Ruling: the stale-wrapper build bug is real (shiboken output list frozen by src_list.py at configure; a typesystem.xml edit does not reconfigure) — fixed in 13a round 2 by making meson track typesystem.xml as a build-definition file (e.g. fs.read) so ninja reconfigures itself — supersedes the Task 7 ruling — cost: a reconfigure on every typesystem edit
- Task 13a: Ruling: I3 closed — keep the QCPSelectionRect part converter for uniformity; no Python-reachable emission exists where the rect has no wrapper, so no test can go red; lifetime is covered by shiboken parent/child + the destroyed hook — cost: one possibly-dead converter line
- Ruling: Task 13's binding sweep runs as four batches 13c layout+legend, 13d axes/tickers/pens/colour maps/error bars, 13e remaining plottables+items, 13f signature residue (task-13-batches.md), each a fresh Haiku implementer + Sonnet review — one task cannot hold ~25 bindings — cost: four review cycles
- Ruling: layout ownership — elements are plot-owned parts via glue.h; Python-made elements transfer to C++ on add; removal follows the 3.0 removal model (destroyed hook invalidates) — matches the 3.0 C++ ownership design — cost: a Python-made element cannot be reused after removal
- Task 13c: Ruling: setTitle(text, style=) keyword refusal re-graded to a fix (project rule: keywords where C++ names them) and legend.addItem(None)/other-plot misuse joined to round 1 — cheap, user-facing
- Task 13d: Ruling: I2 uses an atexit-registered flag (set before finalization, readable without the GIL) inside pythonIsGone(), applied at every skip site incl. glue-misuse.h:34 — works under the abi3 limited API — cost: a hook per process
- Task 13d: Ruling: minors 'token checked before GIL', 'cleanup frees callables before token', QCP_CHECK_OR_RETURN in plottable.cpp join round 2 — safety, cheap
- Ruling: 13e finishes as two parts — 13e-1 (resume the Haiku implementer: green the suite, dbg+ASan, commit what is bound) and 13e-2 (fresh Sonnet implementer: the unbound list + the setLabelPosition defect) — shiboken abstract/cycle limits need judgment — cost: one more review cycle
- Ruling: 13e-1's I1/I2 and M1/M2 carry into the 13e-2 brief (task-13e2-brief.md) instead of a separate fix round — same files, one implementer at a time, and 13e-2 gets its own review that checks them — cost: 13e-1 closes with two Important findings parked into the next part
- Task 13e-2: Ruling: interval id / lane casts to qint64/int without range check re-graded to a fix (C++ UB on out-of-range cast) and joined to round 1
- Task 13e-2: Ruling: replace classicColorMap with a plain per-type add<QCPColorMap> creator (add<T>'s arguments only) + bound QCPColorMapData (setSize/setRange/setCell/cell) — mirrors C++ and docs/colormaps.md line for line, removes the silent uneven-grid misplacement — cost: Python users fill cells like C++ users do
- Task 13f: Ruling: stale allow-list entries check joins round 1 (cheap, keeps the list honest)
- Task 13f: Ruling: accept 48 named UNRECOGNIZED leftovers — re-review grades all Minor (no signature names a type the user doesn't get except QCPHandle lists); Q_PROPERTY group needs a C++ type change (never bend C++ for bindings) — cost: 48 bare names in help()
- Task 14: Ruling: docs follow 13a's copy-on-first-append (ownDataForAppend), not the line-81 'append is misuse' ruling, which 13a superseded — cost if wrong: one doc paragraph
- Task 14: Ruling: fold two minor doc inaccuracies into round 1 (thread guard covers QCPGraph setData/addData + replot + shortcuts only; refused-range findings line is Done, test_lifetime.py:43) — a wrong sentence in a user page is cheap to fix now — cost: none
- Final: Ruling: re-grade 5 minors into the fix wave by effect — list of bools accepted though docs say TypeError (untrue doc); stale strict-xfail reason 'bound in a later task' for unbound QCustomPlot.take (untrue doc + undocumented gap); append copy runs before the thread check (off-thread read of the source); no test mutates a viewed array in place (Review Focus 1 half); Python-only names fromTicks/attachTo/histogram2D etc. (project rule: bindings mirror C++) — cost if wrong: a slightly bigger fix wave

## Deferred minors

- Task 1: minor (deferred): depend_files glob picks up new headers only after a meson regeneration (documented).
- Task 1: minor (deferred): shiboken-gen takes the first match if both NeoQCPBindings and NeoQCPBindings.abi3 exist; test import order/blank lines.
- Task 1: minor (deferred): Windows target naming and the Linux test-environment change are unverified until CI runs.
- Task 2: minor (deferred): test_graph_signature_names_no_unknown_type never failed (asserts nothing new); constructor test accepts TypeError too, should assert NotImplementedError "cannot be instantiated".
- Task 2: minor (deferred): BOUND_CLASSES = every type in vars(NeoQCP), wider than NeoQCP classes (enums, imported types); the three QCustomPlot *Raw rejections have no test until QCPArea is bound.
- Task 3: minor (deferred → folded into round 1): misnamed destroyed-hook test, blank line, simplify: on the unsynchronised watched set. Deferred: signatures name QCPAxisOps<QCPAxis> (introspection warning).
- Task 3: minor (deferred): selectedAxes/linkSource/doLinkSource/doMoveTarget dropped from the Python API (documented); list checks look at element 0 only; UNREADABLE={selectTest, layerableAt} hand-kept; elements() bound status unconfirmed.
- Task 3: minor (deferred): wrapper type comes from Q_OBJECT names — a derived part class without Q_OBJECT (plottable-intervals.cpp) gets its ancestor's wrapper; PySide::getWrapperForQObject declared by hand (pinned 6.12.0); a part type missing from installPartConverters silently keeps the default converter; no test runs the converter on the QCPAxis signal path (blocked by the axisClick bug).
- Task 4: minor (deferred): setRange(0,0) is refused with "outside the bounds the axis can show" — wording wrong for an empty span (C++ message); r3 expected silent widening.
- Task 4: minor (deferred): xfail tests never seen passing once their API is bound; setRange(0,0) wording (already logged).
- Task 4: minor (deferred): plan doc item 4 sentence garbled + Task 4 interface/sample test still say 'raises under error' (plan text only)
- Task 4: minor (deferred): a misuse report is dropped silently when another Python error is already pending
- Task 5: minor (deferred): 100 key x value template instantiations (wheel size); bool list accepted vs np.bool_ refused; make_shared-throw buffer leak + Py_buffer copied by value; no itemsize check; glue-buffers.h 350 lines; exit test ignores stderr; finalization comment
- Task 5: minor (deferred): own-on-append runs before the thread/misuse checks (benign); first-append copy without reserve; NaN-key test drops all 3 rows — confirm intent; setColorValues return path has no red test
- Task 6: minor (deferred): run.h --png without a file returns 1 silently; double pixel copy in _write_failure; example fonts are machine fonts (no tests/auto font loading)
- Task 6: minor (deferred): twin --png without a file -> IndexError; TimeoutExpired output may be bytes; non-zero-exit/timeout/isNull branches untested; twin --png subprocess test runs on all platforms (fine)
- Task 7: minor (deferred): grid visibility setters untested in Python (picture only); TWINS line spacing + stale comment; release 'Enum ... no type entry' warnings (pre-existing)
- Task 8: minor (deferred): line() keyAxis/valueAxis from another plot untested (Task 13 should check it warns); no test that belowBrush colours the lower side / NoBrush; keyword tests not red first; orange_values relies on creation order; UNRECOGNIZED warnings unchecked (Task 13)
- Task 9: minor (deferred): no behaviour tests for shared x / log axes beyond the picture; strided/F-order tests do not assert copy-once by refcount; setScale returns None (C++ chains)
- Task 9: minor (deferred → Task 13 sweep): all-non-finite x or y axis silently gives an empty map / clears instead of ValueError; x=[] with non-empty y and empty z clears silently; no test for an unsorted AND non-finite axis
- Task 10: minor (deferred → Task 13 sweep): gc reproducer has no weakref assertion; rejected addInset returns None silently, untested; injected code doesn't null-check plot wrapper; zoom indicator not editable from Python; no zoomIndicator misuse test
- Task 11: minor (deferred): no gc test for text(); no misuse test for shrink NaN/negative; position conversion repeated across add-functions
- Task 11: minor (deferred → Task 13): no test reads a handle after its item is deleted; positional QCPTextStyle(QPen) may be captured by the PyObject copy overload (test it); QCPItemAnnotation setTextStyle removed twice in typesystem
- Task 12: minor (deferred): offerKey doc comment displaced (moot if hook removed); plot.theme not writable as property (setThemeRaw/<property> route); savePdf only size>0; setTheme(3) NameError strict xfail (→ Task 13 with removePlottable); QCPTheme.light/dark take the plot in Python only (justified)
- Task 12: minor (deferred): re-sending the same event object from a slot while a subclass override holds it invalidates the outer wrapper
- Task 13a: minor (deferred): item 3 test lacks the different-component-count case; tests for 7/9/10 are pins
- Task 13a: minor (deferred): addData numpy float32/int scalar key goes through the row reader, untested; error path untested; M3 plot.theme property not writable (setThemeRaw private)
- Task 13a: minor (deferred): setSelectionRect untested for replacement / old rect wrapper invalid after swap / dropping the Python name first; a future type with no shiboken header fails loudly at build
- Task 13c: minor (deferred): no plot-level layout creator (C++ has none either); coverage row 4 should name the plot-level colorScale creator
- Task 13c: minor (deferred): no test for a wrong-type or explicit-None setTitle style; temporary-plot pattern in the setTitle tests is fragile
- Task 13d: minor (deferred): linkTo untested for axis-dies-first, non-callable, None, forward-without-inverse, non-number return, re-entrant call; setTicker(None) silent no-op; ticker replacement / two-axes untested; coverage rows 17/24/25/29 marked 'runs' though pictures differ (no interpolation in QCPColorMap2)
- Task 13d: minor (deferred): no test for setKeyAxis(None) detach
- Task 13d: minor (deferred): link release-order comment should say it relies on CPython tuple_dealloc order; N3 and I2 hang fixes verified by inspection only (no reproducer); release vs debug skip count 7 vs 6 uninvestigated (final review)
- Task 13e-1: minor (deferred): row 1 'unbound' text likely stale; test style; stale report section
- Task 13e-2: minor (deferred): no test reaches a removed group wrapper before the deferred delete, nor the self-deleting last-member path; untidy test imports; scalar NaN/inf for statisticalBox not pinned
- Task 13e-2: minor (deferred): two cosmetic test-file formatting lines
- Task 13e-2: minor (deferred): pin 'QCPColorMap.setData stays unbound' with a test; QCPColorMapData mutators skip the thread guard the old setData path had; one-axis error tested only with keyAxis
- Task 13f: minor (deferred): Q_PROPERTY-keyword reason unproven, QCP.PixelLength misfiled; flag-OR/QPen leftovers untried with None-able pointer or overloads; selectTest never called, details unreachable; literal defaults not pinned against kDefault*
- Task 13f: minor (deferred): QCPHandle lists (12) untried with replace-type to QList<QCPAxis*> + conversion rule; allow-list matches by name only; flag-OR/MarginSides/QPen defaults keep C++ text
- Task 14: minor (deferred): garbage-cycle test fails only by crashing; drawnDataRange + dropped-function list = surface gap; redundant LLVM_INSTALL_DIR line; CI job unproven until PR/merge to neoqcp-3.0
- Final: minor (deferred): interval ids above 2^53 silently rounded; narrow exit race on link callables (Minor 8), link-callable path untested; remaining minors in final-review.md
- Final: minor (deferred): InputEventScope resets currentInputEvent to nullptr instead of restoring; hook takes the GIL twice per mouse move/wheel with no Python slot; copiedColumn per-item attribute lookup on numpy scalars in lists

## Python step 2 minors pass (113338b1..HEAD)

Rulings of the plan that worked through the deferred minors, from its ledger (the ledger is not committed).
Each line says what was decided and what it costs if wrong.

- Thread guards (D4 / T13e2.6): settled by the user on 2026-12-12. NeoQCP is called from the GUI thread, as Qt and
  PySide expect. They do not check threads on setters, and guarding the roughly 700 NeoQCP setters was judged not worth
  it. Only the entry points guarded today stay guarded (the ones listed in docs/python.md: `replot`, the shortcuts, the
  graph data setters). Cost if wrong: an off-thread call to an unguarded setter races the GUI thread and can crash.
- T6.4 was fixed although the triage called it not a defect. It was cheap and nothing may be deferred. Cost if wrong: one small diff.
- A removed or deleted part in an axis list or a layout-element list raises `RuntimeError`, like every use of a dead part.
  The first ruling kept the C++ `MisuseWarning`, but a part the event loop freed leaves a dangling pointer in its wrapper,
  so reading it was a use-after-free. The helpers now check the wrapper first. Cost if wrong: one exception type.
- A foreign axis (an axis of another rect) in `setRangeDragAxes` is accepted, as in C++. C++ does no rect check, and
  QCustomPlot lets one rect drag another rect's axes. The triage line "a foreign axis warns" was wrong. Cost if wrong: a
  rect can drag an axis it does not own, which is what C++ users already get.
- No part gets the part-to-plot "owner" link when its wrapper is C++ owned and is a shiboken C++ wrapper class (a part
  made in Python, then adopted by the plot, a layout or a plottable: theme, title, polar area, selection rect, bars
  group, decorator). The decision uses the wrapper's state alone, whatever the part's type or the type it is read back
  as. Such a wrapper holds one extra reference until its C++ destructor runs, so the link would close a cycle the
  collector cannot see and the plot would never die. The part is the plot's: it dies with it, and touching it
  afterwards raises RuntimeError. Parts C++ made and creator results are plain wrappers and keep the link, so holding
  one keeps the plot alive. Cost if wrong: a Python-made part that is held no longer keeps its plot alive.
- The PySide signature hook writes bare type names into PySide's private `type_map` at import. PySide is pinned to 6.12.0
  and a test fails when the hook moves. A name another extension already registered is left alone and warned about.
  The table is process-wide, so two extensions that print the same bare name can show wrong type hints. Cost if wrong:
  wrong hints in a signature, never a crash.
- A link function that deletes its own axis with `shiboken6.delete` during a paint can crash. `removeAxis()` defers the
  delete and is safe. This is documented in docs/python.md. Cost if wrong: a crash for a user who deletes inside a link function.
- Releasing a link's state tuple inside QObject teardown can run a Python destructor, the same design as the part hooks.
  The GIL is held and `pythonIsGone` is checked. Cost if wrong: a user `__del__` that touches the dying plot.
- The token check in a link relies on CPython releasing a tuple last item first. That is an implementation detail, now
  said in the comment. Cost if wrong: a read of a freed callable if CPython changes it.
- The check-then-GIL window at interpreter exit cannot be closed: the limited API has no `Py_IsFinalizing`. The comment
  in glue.h says so. Cost if wrong: a rare hang or crash at exit.
- T4.4: the branch that reports misuse while another Python error is pending is kept as defensive code and has no test.
  Python cannot reach it: the error indicator is per thread, shiboken never calls C++ after a failed conversion, and
  ctypes raises at once. A Python override of a virtual that raises was not tried. Cost if wrong: three untested lines.
- D3: the pipeline-job stress test runs 12 rounds per mode and is probabilistic. A deterministic one would need a test
  hook in library code, and library code is not bent for tests. Cost if wrong: the last-guard-on-a-worker case may go
  unexercised on some runs.
- F10 (the input hook): measured from Python with the GIL held it cost +2.5% (0.6 us per event) and +4.8% contended. In a
  real event loop with a busy thread it cost about 8 ms per event (two GIL waits). So C++ got a `connectNotify` flag and
  the hook runs only on plots that have a slot on an input signal. After that: busy 9920 us against 9853 us before. The
  9.8 ms floor is any PySide widget. Cost if wrong: a few percent per event on plots with an input slot.
- A connection made from another thread may get one event before `connectNotify` sets the flag (Qt delivers first). The
  plan covers Python calls from the GUI thread, and an exit re-read narrows it. Cost if wrong: one unhooked event for a cross-thread connect.
- A selection rect made with a plot but never installed (or refused) stays a child of that plot until the plot dies,
  as in C++. Cost if wrong: a little memory per stray rect.
- `bars.barsGroup` is read-only in Python, like `theme` and `selectionRect`; `setBarsGroup()` is the write path. It is
  in the behaviour-change notes. Cost if wrong: one setter to restore.
- Commit bad8bb83 keeps its message. Rewriting history mid-branch for a prefix is not worth a rebase. Cost if wrong: one unprefixed commit.
- `setTitle(text, style)` checks the style by hand, so its signature shows `object`, not `QCPTextStyle`. A clear
  `TypeError` beats a typed hint with a wrong error. Cost if wrong: an IDE hint is lost.
- The enum guard in the generator header is three lines; the regex patch over generated C++ was 34 and fragile. Both
  fail loudly. Cost if wrong: one revert.
- A selection decorator is installed from Python with `setSelectionDecorator()` (4ebf0cb1 and the fixes after it). C++ takes it, and
  the wrapper of the decorator it replaces is invalidated. The unbound `QObject.setProperty(obj, ...)` and
  `QMetaProperty.write()` reach the raw writer and can delete a decorator twice: no binding can intercept them. It is
  documented. Cost if wrong: a crash for a user who writes raw meta-properties.
- `QCPCoordinateSystem` and Python subclasses of label renderers are not bound. They need converters for
  `QCPTransform` and the key window, and Python overrides of C++ virtuals. This is API scope for a later step, not a minor.
  Python overrides of C++ virtuals in general are the same later step. Cost if wrong: Python users cannot make their own system or renderer.
- A NaN `shrink` on an annotation is kept as given and draws as zero (`std::max(0.0, shrink)` in the connector).
  Cost if wrong: a NaN shrink looks like no shrink.
- The address-reuse test of the decorator map skips where malloc does not reuse addresses at once. The Python suite runs
  on macOS and Windows only in the `build_wheels` job (cibuildwheel runs `pytest {project}/python/tests`, set in
  pyproject.toml); `twins_and_pictures` is ubuntu-latest only. On those two systems the case may skip. Cost if wrong:
  that case is only certain on Linux.
- Process rulings: tasks 6 to 10 went to the local Qwen through opencode; the delicate rounds (GIL, ownership, finalisation)
  stayed on Sonnet; the final review minors joined the fix wave because the no-deferred-item rule beats the skill's
  default. Cost if wrong: more Claude tokens, a bigger wave.

## Release notes

- Task 4: release note: under -W error, misuse is reported via sys.unraisablehook, not raised in the caller
- Task 5: release note: appending to or trimming a graph built from a numpy array copies its data on first use
- In Python, QCPTheme.light and QCPTheme.dark take the plot.
- Key, mouse, wheel and click events handed to a Python slot become invalid when the event has been handled; keeping one and using it later raises RuntimeError. C++: QCustomPlot::setKeyEventHandler is now setInputEventHandler and covers mouse and wheel events too.
- QCPAxisTickerText.fromTicks is gone from Python; use QCPAxisTickerText() then addTicks(...), as in C++.
- QCPPolarAxisAngular::setLabelPosition is removed from the C++ header (it was declared, never defined).
- In Python the QCPBars.barsGroup property is read-only: assigning `bars.barsGroup = g` raises AttributeError; use `bars.setBarsGroup(g)`.
