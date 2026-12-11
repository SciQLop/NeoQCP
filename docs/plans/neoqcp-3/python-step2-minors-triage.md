# Deferred minors triage (NeoQCP-3.0-review, HEAD 4ee81a81)

Read-only triage. Nothing was built or run. Evidence is file:line in /home/jeandet/Documents/prog/NeoQCP-3.0-review.
Paths are relative to that repo. "py/" = python/NeoQCPBindings, "pt/" = python/tests. Size: S/M/L.
Rule applied: no Python-only API, no C++ API bent for bindings. C++ changes are flagged **[C++]**.

## Findings that matter most

1. `setRangeDragAxes`, `setRangeZoomAxes` and `zoom` (they take `QList<QCPHandle<QCPAxis>>`) are never called by any Python
   test (grep over python/tests and examples: no hit). Whether a Python list of axes converts at all is unproven.
   The same four signatures are the "QCPHandle" UNRECOGNIZED group. One typesystem change fixes both (T13f.6).
2. `QCPAxisRect.zoomIndicator()` returns void in Python but the C++ function returns the item handle
   (py/typesystem.xml:1730 vs src/layoutelements/layoutelement-axisrect.h:409). The indicator cannot be restyled or removed (T10.4).
3. The comment saying "selection is not bound" (typesystem.xml:1394) is wrong: iSelectAxes works in Python, so
   `QCustomPlot.selectedAxes()` is a real gap (T3.3). `QCPAxis.linkSource` has the same stale reason (typesystem.xml:2621, "linking is not bound").
4. The UNRECOGNIZED root cause is now known (see section "UNRECOGNIZED"): the PySide signature parser only resolves bare
   names that PySide's own `init_*` functions put into its mapping namespace. This also explains why all 30 property keyword lines
   cannot be fixed from the typesystem.
5. Of the final review's "still open" Minors, **Minor 4 is already fixed** (docs/python.md:68-69 says an `array.array` cannot grow while shown).
6. glue-buffers.h is 942 lines, not 350 (T5.5).

## Status key
ALREADY-FIXED, OPEN-CODE, OPEN-TEST, OPEN-DOC, NEEDS-CI, NOT-A-DEFECT, FIXED (fixed while working through this list; the ruling is in the evidence cell), SETTLED (a question answered by a test or a measurement; the ruling is in the evidence or settle cell).

## Task 1
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T1.1 | depend_files glob sees new headers only after a meson reconfigure | NOT-A-DEFECT | The glob is evaluated at configure time (py/NeoQCPBindings/meson.build:7-9). That is how meson works. The common edit (typesystem.xml) reconfigures through `configure_file` (python/meson.build:38). Ruling line 10 documents the cost: one stale build after adding a header. | S |
| T1.2a | shiboken-gen takes the first match if both NeoQCPBindings and NeoQCPBindings.abi3 exist | NOT-A-DEFECT | One platform has one name (Windows `.pyd`, others `.abi3`), and `target_params` filters exact names (helper_scripts/shiboken-gen.py:36-40). Both names cannot exist in one meson tree. Tests pt/test_shiboken_gen.py cover each name and a lookalike. | S |
| T1.2b | test import order and extra blank lines | FIXED (878a67fd) | Done: stdlib imports first with one blank line before `pytest`, two blank lines before `write_targets`. | S |
| T1.3 | Windows target naming and Linux test environment unverified | NEEDS-CI | Naming logic is unit-tested for both names (pt/test_shiboken_gen.py), but only a Windows wheel run proves meson's real target name. Workflow: .github/workflows/python-wheels.yml. | S |

## Task 2
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T2.1 | test_graph_signature_names_no_unknown_type never failed, asserts nothing new | FIXED (c8bc0dde) | Deleted the no-op test (it only called `inspect.signature` and asserted nothing). The real check is the UNRECOGNIZED sweep in pt/test_import.py:36-62, which fails if a new unknown type name appears. No bug. | S |
| T2.2 | constructor test accepts TypeError too | FIXED (c8bc0dde) | Ran once: the abstract parts (QCPAxisRect/QCPLayer/QCPAxis/QCPGraph/QCPItem/QCPSpanItem/QCPPolarGrid) raise NotImplementedError "Class ... cannot be instantiated", not TypeError. Pinned `pytest.raises(NotImplementedError, match="cannot be instantiated")` in pt/test_surface.py and pt/test_item_bases_and_groups.py. No bug. | S |
| T2.3 | BOUND_CLASSES is every type in vars(NeoQCP), wider than NeoQCP classes | NOT-A-DEFECT | pt/test_surface.py:20. Enums and imported types have no `*Raw` or `mX` names, so the extra parametrized cases pass trivially and cost nothing. The point of the comment (line 18-19) is that no list needs updating. | S |
| T2.4 | QCustomPlot *Raw rejections untested until QCPArea is bound | ALREADY-FIXED | QCPArea is bound (py/typesystem.xml:986) and `test_no_raw_getters_or_protected_fields` runs on every exported class, QCustomPlot and QCPArea included (pt/test_surface.py:23-28). | S |

## Task 3
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T3.1 | misnamed destroyed-hook test, blank line, `simplify:` comment | ALREADY-FIXED | Ruling line 69 says folded into round 1. Not re-read test by test. | S |
| T3.2 | signatures name QCPAxisOps<QCPAxis> | ALREADY-FIXED | 013c6a04; coverage.md:65-67. | S |
| T3.3 | `selectedAxes` dropped from Python | OPEN-CODE | The stated reason ("selection is not bound", py/typesystem.xml:1394) is false: `selectedLegends` is kept and axes are click-selectable. Fix: add-function returning a list of QCPAxis through `neoqcpHandlePartToPython`; reuse the list helper from T13f.6. Files: typesystem.xml (QCustomPlot section), glue.h. Test: pt/test_lifetime-style click under the x axis with `iSelectAxes` set, then `plot.selectedAxes() == [rect.xAxis()]` (identity), and `[]` after `deselectAll()`. No C++ change. | M |
| T3.4a | `doLinkSource`, `doMoveTarget` dropped | NOT-A-DEFECT | Protected virtual hooks (src/axis/axis-base.h:334-335, axis.h:414-415), removed at py/typesystem.xml:1080-1082, 2623-2625. No Python caller. | S |
| T3.4b | `QCPAxis.linkSource` dropped | OPEN-TEST | The reason in the comment (typesystem.xml:2621, "linking is not bound") is stale since 13d. The base `QCPAxisBase.linkSource()` stays bound (axis-base.h:234), so it is probably inherited. Fix the comment. Test: after `follower.linkTo(source, f, g)`, `follower.linkSource() is source`, and `None` before linking. | S |
| T3.5 | list checks look at element 0 only | OPEN-TEST | pt/test_part_returns.py:284 `part = value[0] if isinstance(value, list) else value`. Check every element: `all(isinstance)` and every part invalid after the plot is freed. | S |
| T3.6 | UNREADABLE = {selectTest, layerableAt} hand-kept | ALREADY-FIXED | `UNREADABLE = set()` (pt/test_part_returns.py:68); b6671bb5. (selectTest is still never called: see T13f.4.) | S |
| T3.7 | elements() bound status unconfirmed | ALREADY-FIXED | pt/test_item_bases_and_groups.py:103-110 and pt/test_part_returns.py:239. | S |
| T3.8 | derived part class without Q_OBJECT gets its ancestor's wrapper | NOT-A-DEFECT | The only such class is `QCPIntervals::LabelLayer`, a private nested class (src/plottables/plottable-intervals.cpp:19). Python can only meet it as a QCPLayerable, which is its real base and a valid wrapper. | S |
| T3.9 | `PySide::getWrapperForQObject` declared by hand, pinned to 6.12.0 | NOT-A-DEFECT | The pin is real (pyproject.toml:7-9,18). A signature change in PySide breaks the link or the import loudly, not silently. | S |
| T3.10 | a part type missing from installPartConverters silently keeps the default converter | OPEN-CODE | py/glue.h:188-194 `if (!converter) return;`, list at py/typesystem.xml:31-48+. A typo or a newly bound part type gives no error. Fix: raise ImportError on a missing name; add a test that every bound subclass of QCPLayerable, QCPLayoutElement and QCPPlottable has a converter entry (or is deliberately excluded in a named list). Python glue only. | M |
| T3.11 | no test runs the converter on the QCPAxis signal path | ALREADY-FIXED | pt/test_lifetime.py:171-182 (`axisClick` delivers `rect.xAxis()` by identity). | S |

## Task 4
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T4.1 | setRange(0,0) says "outside the bounds the axis can show" | FIXED (61a9969a) | **[C++]** Done: the three sites now give a zero-width range its own message, `"the range (0, 0) is empty (lower == upper)"`, distinct from the out-of-bounds `"the range (...) is outside the bounds ... can show"` (kept for genuinely OOB ranges). A shared helper `qcp::invalidRangeMessage` in src/misuse.cpp builds both texts and is called from axis-base.cpp commitRange (axis), layoutelement-colorscale.cpp setDataRange, plottable-colormapped.cpp setDataRange. C++ tests added to tests/auto/test-misuse (anAxisRefusesAnEmptySpan, aColourScaleRefusesAnEmptySpan, aColourMapRefusesAnEmptySpan) assert both messages per site. The Python zero-span test now matches "is empty"; the out-of-bounds tests (pt/test_misuse.py, pt/test_lifetime.py) still match "outside the bounds". | S |
| T4.2 | xfail tests never seen passing once their API is bound | NOT-A-DEFECT | One xfail is left (pt/test_misuse.py:253) and it is `strict=True`, so binding `take`/`add` turns it into a suite failure that forces a review. | S |
| T4.3 | plan doc sentence garbled, "raises under error" in plan text | NOT-A-DEFECT | The plan file is not in this repo. The user page is already correct (docs/python.md:100-105, I1 fixed in 8491b823). | S |
| T4.4 | a misuse report is dropped silently when another Python error is pending | OPEN-CODE | py/glue-misuse.h:28-29 returns. Fix: fetch the pending exception with `PyErr_GetRaisedException` (stable ABI 3.12, which the module targets), warn, restore it. Test: hard to trigger from Python; a Python override of a virtual that raises while C++ then reports misuse. If that is not reachable, close as NOT-A-DEFECT by decision and keep the comment. Low value. | S |

## Task 5
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T5.1 | 100 key x value template instantiations (wheel size) | NEEDS-CI | Variant of 10 spans, visited twice (py/glue-buffers.h:23-27, 364-371). Not measured. Settle locally on Coder: size of the .so with and without; act only if the cost is large. | S |
| T5.2 | bool list accepted vs np.bool_ refused | ALREADY-FIXED | py/glue-buffers.h:192-193; pt/test_numpy_data.py:451-455. | S |
| T5.3 | make_shared-throw buffer leak, Py_buffer copied by value | ALREADY-FIXED | `acquireBuffer` fills the view in place inside the shared object (py/glue-buffers.h:146-155). | S |
| T5.4 | no itemsize check | NOT-A-DEFECT | Only the integer letters vary in width (`l`, `L`), and they switch on itemsize (glue-buffers.h:122-135). `d` and `f` are fixed-width by the buffer protocol, so no real exporter can give a mismatch and no test could reach one. | S |
| T5.5 | glue-buffers.h is too long (now 942 lines) | OPEN-CODE | Pure move into three headers: columns and views (lines 1-390), colour-map grids (391-640), argument readers for pens, brushes, positions, intervals (640-942). Files: py/glue-buffers.h plus two new headers, py/bindings.h, the `inject-code file=` lines in typesystem.xml, py/NeoQCPBindings/meson.build `depend_files`. Test: the whole suite, no new test. | M |
| T5.6 | exit test ignores stderr | OPEN-TEST | pt/test_misuse.py:137-157 asserts only the return code. Add: stderr has no "Fatal Python error" or "terminate called". | S |
| T5.7 | finalization comment | OPEN-DOC | Same as F2 (final Minor 8): the `pythonIsGone` comment (py/glue.h:19-23) does not say the check-then-GIL window is inherent. | S |
| T5.8 | own-on-append runs before the thread and misuse checks | ALREADY-FIXED | `ownDataForAppend` now starts with `qcp::onObjectThread` (py/glue-buffers.h:417-420); test pt/test_numpy_data.py:456-466. | S |
| T5.9 | first-append copy without reserve | OPEN-CODE | py/glue-buffers.h:422-428: `keys` and each `columns[c]` grow by push_back. `reserve(edited.size())`. No test (mechanical). | S |
| T5.10 | NaN-key test drops all 3 rows, confirm intent | NOT-A-DEFECT | C++ contract: "the source refused the shape or a non-finite key: no change" (src/plottables/plottable-graph.cpp:115,449,464). The test pins exactly that (pt/test_numpy_data.py:231-234). The refusal is silent in C++ too. | S |
| T5.11 | setColorValues return path has no red test | ALREADY-FIXED | pt/test_numpy_data.py:192-206 (TypeError on strings, misuse on wrong length). | S |

## Task 6
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T6.1 | run.h `--png` without a file returns 1 silently | FIXED (62ae81a5) | Done: run.h now checks the file argument before `savePng`; a bare `--png` prints "--png needs a file" to stderr and returns 2 (was: `args.value(flag + 1)` = "" and `savePng` failed silently with 1). Test: pt/test_pictures.py test_the_cpp_example_with_a_bare_png_refuses_and_exits_2 runs user-code-shared-x with a bare `--png` (skips without NEOQCP_CPP_BUILD); run on Coder with NEOQCP_CPP_BUILD=build — RED before the fix (exit 1, no message), GREEN after. | S |
| T6.2 | double pixel copy in _write_failure | FIXED (f0b9ae4d) | Done: dropped the redundant `.copy()`, `pixels()` already returns a copy (pt/pictures.py). No behaviour change; the diff.png path is covered by test_twenty_one_pixels_fail. | S |
| T6.3 | example fonts are machine fonts | NEEDS-CI | Pictures compare PySide's Qt with the C++ build's Qt on the same machine. Only a CI run on ubuntu-latest shows whether text matches (see D2). | S |
| T6.4 | twin `--png` without a file gives IndexError | FIXED (62ae81a5) | The plan overrode NOT-A-DEFECT: the six twins (examples/user-code/*/*.py) now check that a file follows `--png`; without it they print "--png needs a file" to stderr and exit 2, the same check in each file, no shared module (was: IndexError). Test: pt/test_pictures.py test_a_twin_with_a_bare_png_refuses_and_exits_2 parametrized over the six twins (offscreen subprocess): RED before (IndexError, exit 1), GREEN after. | S |
| T6.5 | TimeoutExpired output may be bytes | FIXED (f0b9ae4d) | Done: `_text` in pt/pictures.py decodes the bytes `TimeoutExpired` carries even with `text=True`, so the timeout message no longer prints `b'...'`. Test: pt/test_pictures.py test_a_hanging_cpp_example_reports_decoded_output — RED on the bytes message before the fix (`stderr: b'still-hanging\n'`), GREEN after. | S |
| T6.6 | non-zero-exit, timeout and isNull branches untested | FIXED (7710e219) | Done: fake executables under a fake `NEOQCP_CPP_BUILD` cover the three failure branches of cpp_picture — non-zero exit (`exit 3` -> "exited 3"), timeout (sleep + patched `TIMEOUT_S=1` -> "timed out after 1 s" with decoded stderr), missing picture (`exit 0`, no file -> "could not read the C++ picture"). Tests: pt/test_pictures.py test_a_cpp_example_that_exits_nonzero_reports_its_code, test_a_hanging_cpp_example_reports_decoded_output, test_a_cpp_example_that_writes_no_picture_is_reported. | S |
| T6.7 | twin `--png` subprocess test runs on all platforms | NOT-A-DEFECT | Ruling says "fine"; it uses offscreen and no font-sensitive compare (pt/test_pictures.py:55+). | S |

## Task 7
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T7.1 | grid visibility setters untested in Python | FIXED (12acaa79) | pt/test_axes_tickers_bars.py test_grid_visibility_setters_change_the_picture: on `rect.xAxis().grid()`, `setVisible(False)` -> `visible()` False and the sub-grid / zero-line setters move their getters; each toggle changes the picture and the changed pixels sit on a grid line (a changed pixel is the background colour when hidden and drawn when shown, while an off-line pixel stays background). No bug. | S |
| T7.2 | TWINS line spacing and stale comment | FIXED (7710e219) | Done: dropped the long spacing and the stale "later tasks append their target" comment at pt/test_pictures.py:15 (all six targets are listed). | S |
| T7.3 | release "Enum ... no type entry" warnings | NEEDS-CI | Visible only in the shiboken stderr of a build. Settle on Coder by reading one build log. | S |

## Task 8
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T8.1 | line() keyAxis/valueAxis from another plot untested | ALREADY-FIXED | pt/test_misuse.py:305-314. | S |
| T8.2 | belowBrush colour on the lower side / NoBrush untested | FIXED (12acaa79) | pt/test_fill_between.py renders two crossing lines and reads pixels: a distinct belowBrush colours the side where the first line is below (blue lower / red upper), None keeps the main brush on both sides, NoBrush leaves the lower side open (the lower point is the background colour, not just "not red"). No bug. | M |
| T8.3 | keyword tests not red first | NOT-A-DEFECT | A past-process note; it cannot be repaired afterwards. The tests assert behaviour now. | S |
| T8.4 | orange_values relies on creation order | NOT-A-DEFECT | Order is stated at pt/test_fill_between.py:15 and any change breaks the numeric assertion loudly. | S |
| T8.5 | UNRECOGNIZED warnings unchecked | ALREADY-FIXED | pt/test_import.py:36-62. | S |

## Task 9
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T9.1a | shared x behaviour untested beyond the picture | ALREADY-FIXED | pt/test_shared_x.py:22. | S |
| T9.1b | log axes behaviour untested beyond the picture | OPEN-TEST | Only `setScale(log)` at pt/test_misuse.py:199 exists. Test: set `QCPScale.log()` and `symlog()`, then `coordToPixel` of 1, 10, 100 are equally spaced (log) and symlog is odd. | S |
| T9.2 | strided and F-order tests do not assert copy-once by refcount | OPEN-TEST | pt/test_numpy_data.py:156-169,255 cover F-order 2-D values and float64 C grids only. Add refcount asserts: strided 1-D `x[::2]` and F-order / transposed grid z are copied once (`getrefcount == rc`). | S |
| T9.3 | setScale returns None while C++ chains | NOT-A-DEFECT | C++ is `Q_SLOT void setScale` (src/axis/axis-base.h:184). Nothing chains. | S |
| T9.4 | all-non-finite axis gives an empty map silently | ALREADY-FIXED | pt/test_numpy_data.py:397-405. | S |
| T9.5 | x=[] with non-empty y and empty z clears silently | ALREADY-FIXED | Same test, cases 3 and 4. | S |
| T9.6 | no test for unsorted AND non-finite axis | ALREADY-FIXED | pt/test_numpy_data.py:408-413. | S |

## Task 10
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T10.1 | gc reproducer has no weakref assertion | ALREADY-FIXED | pt/test_part_returns.py:303-312 (`inset_ref() is None`). | S |
| T10.2 | rejected addInset returns None silently, untested | ALREADY-FIXED | pt/test_misuse.py:317-321. | S |
| T10.3 | injected code does not null-check the plot wrapper | OPEN-CODE | py/typesystem.xml has 6 copies of `partPointerToPython<QCustomPlot>(parentPlot())` (addInset 1665-1668, text 1699-1702, annotation, bar and others). If it returns null (error set), the code goes on and returns a result with an error set. Fix once: a glue helper `plotOwnedToPython(type, object, rect)` that checks null and sets the owner, used by every creator (same helper as T11.3). Test: a rect whose plot wrapper cannot be made is hard to build; test through existing creators plus a plotless rect (`QCPAxisRect(None)`-style) calling `text()`: no SystemError. | M |
| T10.4 | zoom indicator not editable from Python | OPEN-CODE | py/typesystem.xml:1730 returns `void`; C++ returns `QCPItemOps<QCPItemZoomIndicator, void>` (layoutelement-axisrect.h:409). Return the item as the other creators do. No C++ change. Test: add `"zoomIndicator"` to the covered returns in pt/test_part_returns.py; `item.setPen(...)` works; `plot.removeItem(item)` removes it. | S |
| T10.5 | no zoomIndicator misuse test | OPEN-TEST | C++ reports misuse and returns an empty handle for a rect that is not an inset (axisrect.h:406-408). Test: warns, returns None, adds no item. | S |

## Task 11
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T11.1 | no gc test for text() with a weakref | OPEN-TEST | pt/test_item_positions.py:118-122 has no assertion. Copy the inset pattern (pt/test_part_returns.py:303-312): `weakref.ref(text)` dies. | S |
| T11.2 | no misuse test for shrink NaN/negative | OPEN-TEST | Negative is pinned as accepted (pt/test_item_positions.py:125-129; C++ doc: negative counts as zero, axisrect.h:170). NaN is not. Run once, pin what happens. | S |
| T11.3 | position conversion repeated across add-functions | OPEN-CODE | `positionFromPython` appears 8 times in py/typesystem.xml. One helper returning the converted item (or null with the error set) removes it; do it together with T10.3. Test: existing position tests (pt/test_item_positions.py) stay green. | M |
| T11.4 | no test reads a handle after its item is deleted | ALREADY-FIXED | pt/test_item_positions.py:132-139. | S |
| T11.5 | positional QCPTextStyle(QPen) may be captured by the PyObject copy overload | OPEN-TEST | py/typesystem.xml:866 takes `PyObject@other@` before the keyword ctor (line 879). Test `QCPTextStyle(QPen(Qt.red))` and `QCPTextStyle(QPen(...), QBrush(...))`. If it raises TypeError, the fix is to order or filter the copy overload; that becomes OPEN-CODE. | S |
| T11.6 | QCPItemAnnotation setTextStyle removed twice | ALREADY-FIXED | One removal left (py/typesystem.xml:1194). | S |

## Task 12
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T12.1 | offerKey doc comment displaced | ALREADY-FIXED | Hook replaced by setInputEventHandler; the comment sits above `offerKey` (src/core.cpp:5172-5178). | S |
| T12.2 | plot.theme not writable as a property | NOT-A-DEFECT | The Q_PROPERTY WRITE is the private `setThemeRaw` (src/core.h:299,825). Pinned by pt/test_surface.py:86-93; write goes through `setTheme()` (pt/test_styling_export.py:29). | S |
| T12.3 | savePdf only checks size > 0 | FIXED (c8bc0dde) | pt/test_styling_export.py test_pdf_starts_with_the_header_and_grows_with_content: savePdf returns True, the file starts with `%PDF`, and a plot with a graph is larger than an empty plot. No bug. | S |
| T12.4 | setTheme(3) NameError strict xfail | ALREADY-FIXED | No xfail now; `TypeError` test at pt/test_styling_export.py:41-43. | S |
| T12.5 | QCPTheme.light/dark take the plot in Python only | NOT-A-DEFECT | C++ also takes a parent: `static light(QObject* parent)` (src/theme.h:78-80). Documented at docs/python.md:29. | S |
| T12.6 | re-sending the same event from a slot invalidates the outer wrapper | OPEN-CODE | py/glue.h:69-91 keeps a set; the inner scope erases the key, so the outer after-phase invalidates a wrapper a subclass override still holds. Use a counter map. Python glue only. Test: a QCustomPlot subclass whose `keyPressEvent` override holds the event while a slot re-sends it with `QApplication.sendEvent`; the override's event stays valid. | S |

## Task 13a, 13c, 13d, 13e, 13f, 14
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| T13a.1 | addData with a different component count, and the error path, untested | OPEN-TEST | No such case in pt/test_numpy_data.py (addData at 140,392,420,432...). Add: row of the wrong length on a 1- and a 2-component graph. Pin what C++ does (misuse warning or refusal) and that the count is unchanged. | S |
| T13a.2 | tests for items 7/9/10 are pins | NOT-A-DEFECT | A pin is an intended regression test. | S |
| T13a.3 | numpy float32 / int scalar key goes through the row reader | ALREADY-FIXED | I3: `isOneNumber` accepts numpy scalars (py/glue-buffers.h:265-272); tests pt/test_numpy_data.py:424-449. | S |
| T13a.4 | M3 theme not writable | NOT-A-DEFECT | Same as T12.2. | S |
| T13a.5 | setSelectionRect: replacement, old wrapper after swap, dropping the Python name first | FIXED (b6141064) | pt/test_handles.py: setting a second rect deletes the first (its wrapper raises RuntimeError after the deferred delete; selectionRect() is the new one); dropping the Python name of a set rect then drag-selecting does not crash (a rect made with the plot is the plot's — agrees with eaa36e85/67e42f4c). No bug. | S |
| T13a.6 | a future type with no shiboken header fails loudly at build | NOT-A-DEFECT | By the review's own words: loud, at build. | S |
| T13c.1 | no plot-level layout creator | NOT-A-DEFECT | C++ has none either (coverage.md:105). | S |
| T13c.2 | coverage row 4 should name the plot-level colorScale creator | ALREADY-FIXED | Row 4 names `QCustomPlot.colorScale(row, column)` (coverage.md:30). | S |
| T13c.3 | no test for a wrong-type or explicit-None setTitle style | FIXED (0185ce48) | The test found a binding bug: with the C++ one-arg setTitle overload kept, `setTitle("a", style=3)` raised ValueError "wrong argument values ... setTitle(title: str, /)" whose message hid the style parameter. Fixed in py/typesystem.xml (QCPAxisRect and QCPLegend): removed the one-arg overload and took style as a PyObject with an inject-code check. Now `setTitle("a", style=3)` raises TypeError "style must be a QCPTextStyle or None" with title/titleStyle unchanged; a QCPTextStyle sets it and None keeps the stored style (pt/test_coverage_gaps.py). C++ unchanged. | S |
| T13c.4 | temporary-plot pattern in setTitle tests is fragile | FIXED (0185ce48) | The setTitle tests now hold one plot in a variable and loop the two owners (axisRect, legend) instead of building throwaway `QCustomPlot().axisRect()` / two identical plots (pt/test_coverage_gaps.py). No bug. | S |
| T13d.1 | linkTo untested for: axis dies first, non-callable, None, forward without inverse, non-number return, re-entrant call | OPEN-TEST | Existing: pt/test_axes_tickers_bars.py:117-260. Add each (non-callable gives TypeError `isLinkFunction`, glue-axes.h:60-66; None is identity; non-number return reports unraisable and gives NaN). The re-entrant case is D5 and may expose a bug. | M |
| T13d.2 | setTicker(None) is a silent no-op | OPEN-CODE | `sharedTickerOf` accepts None (null pointer converts) and C++ only `qDebug`s (src/axis/axis-base.cpp:430-434). Refuse None in `sharedTickerOf` (py/glue-axes.h:30-40) with the existing TypeError. No C++ change; an optional C++ `reportMisuse` instead of `qDebug` would be a genuine improvement but is not needed. Test: `setTicker(None)` raises TypeError and the ticker stays. | S |
| T13d.3 | ticker replacement and two axes sharing a ticker untested | OPEN-TEST | pt/test_axes_tickers_bars.py:101 covers keep-alive only. Add: replacing the ticker frees the old one; one ticker on two axes. | S |
| T13d.4 | coverage rows 17/24/25/29 marked runs though pictures differ | ALREADY-FIXED | Classic colour map is bound (db50ff9d); rows say so (coverage.md:46-49). | S |
| T13d.5 | no test for setKeyAxis(None) detach | OPEN-TEST | `setKeyAxis(QCPAxis*)` with None builds a null handle (py/typesystem.xml:2081-2086; C++ src/plottables/plottable.cpp:975-983). Run once, pin the outcome (misuse warning or detach). | S |
| T13d.6 | link release-order comment relies on CPython tuple_dealloc | OPEN-DOC | py/glue-axes.h:109-111 says "CPython releases..." and not that it is an implementation detail. Add one sentence. Same as final Minor 10. | S |
| T13d.7 | N3 and I2 hang fixes verified by inspection only | ALREADY-FIXED | pt/test_axes_tickers_bars.py:162-180,223-243 (link) and pt/test_misuse.py:137-157 (misuse). | S |
| T13d.8 | release 7 vs debug 6 skip count | NOT-A-DEFECT | Final review area 7: one release-only skip plus six twin pictures. | S |
| T13e1.1 | coverage row 1 "whisker length and outlier style still unbound" likely stale | FIXED (0c3ba0f7) | Done: confirmed with `dir(QCPStatisticalBox)` on Coder (setWhiskerWidth, setWhiskerPen, setOutlierStyle and their properties all bound); the row now says whisker width, whisker pen and outlier style are its public setters. | S |
| T13e1.2 | "test style" (unspecific) | FIXED (878a67fd) | Done: closed together with the cosmetic sweep (T13e2.3) — the import lists are alphabetical on even lines. | S |
| T13e1.3 | stale report section | FIXED (0c3ba0f7) | Done: the header now says "Status after the minors pass": 29 of 30 running (rows 1-29), 0 failing, 1 not ported. | S |
| T13e2.1 | no test reaches a removed group wrapper before the deferred delete | FIXED (b6141064) | pt/test_item_bases_and_groups.py: right after `removePlottableGroup(group)` (before the deferred delete) touching `group.name()` does not crash (still valid, delete pending); it is invalid (RuntimeError) after `run_deferred_deletes`. No bug. | S |
| T13e2.2 | self-deleting last-member path untested | FIXED (b6141064 + fix1) | pt/test_item_bases_and_groups.py, two tests: `test_the_last_member_leaving_by_plot_removal_leaves_an_empty_group` — removing the last member by `plot.removePlottable(graph)` leaves an EMPTY group, not a deleted one (`memberLeft()` src/plottables/plottable-group.cpp:245 only emits; the group is a plot child, freed only by removePlottableGroup or plot teardown); pinned group valid, members()==[], still listed. And `test_a_members_changed_slot_that_deletes_the_emptied_group_does_not_crash` — the path the "a slot of the first membersChanged may delete this group" comment names: a membersChanged slot calls `plot.removePlottableGroup(group)` once it empties, run in a subprocess (a crash would take down pytest, not fail it); the group wrapper is invalid and the plot no longer lists it; clean under build-py-asan. No bug. | S |
| T13e2.3 | untidy test imports, two cosmetic formatting lines | FIXED (878a67fd) | Done: pt/test_item_bases_and_groups.py and pt/test_remaining_classes.py (found by the 13e-2 diff, e2c31889) both have alphabetical, evenly wrapped import lists; pt/test_shiboken_gen.py got the stdlib-first reorder with it (T1.2b). | S |
| T13e2.4 | scalar NaN/inf for statisticalBox not pinned | OPEN-TEST | pt/test_remaining_classes.py:226-229 covers outliers only. Pin `addData(nan, ...)` and `inf` quartiles. | S |
| T13e2.5 | pin "QCPColorMap.setData stays unbound" | FIXED (b6141064) | pt/test_classic_color_map.py: no class in QCPColorMap's MRO defines setData (checked via vars along the MRO, not hasattr) and `QCPColorMap.setData` raises AttributeError. No bug. | S |
| T13e2.6 | QCPColorMapData mutators skip the thread guard | NOT-A-DEFECT | Documented (docs/python.md:106-107); same scope ruling as D4. A guard would need an owner-thread query on QCPColorMapData, which is not a QObject: a C++ change, only if wanted. | S |
| T13e2.7 | one-axis error tested only with keyAxis | FIXED (b6141064) | pt/test_classic_color_map.py: `addColorMap(valueAxis=rect.yAxis())` is now refused with the same "both axes" ValueError as key-axis-only. No bug. | S |
| T13f.1 | Q_PROPERTY-keyword reason unproven | FIXED (869100f0) | Done: the cause (the PySide signature parser evals in the shibokensupport mapping namespace) and the type_map fix are documented in coverage.md "Signature residue" and the pt/test_import.py comment points at it. | S |
| T13f.2 | QCP.PixelLength misfiled | FIXED (0c3ba0f7) | Done: the pt/test_import.py leftovers comment now lists the dotted member with the property-keyword group. | S |
| T13f.3 | flag-OR and QPen leftovers untried with a None-able pointer or overloads | OPEN-CODE | See groups C and D below; typesystem-only. | M |
| T13f.4 | selectTest never called, details unreachable | FIXED (12acaa79) | pt/test_part_returns.py test_select_test_returns_only_the_distance calls selectTest(pos, False) on a graph, an axis and an item: a pixel on the graph gives a small distance (<5), a far pixel gives -1, and a third positional argument raises TypeError. The details out-argument is intentionally dropped; documented in docs/python.md (see T14.2). No bug. | S |
| T13f.5 | literal defaults not pinned against kDefault* | OPEN-TEST | py/typesystem.xml:782-788 use 10.0, 2.0, 1.0. Add `static_assert(QCPScale::kDefaultBase == 10.0 && kDefaultThreshold == 2.0 && kDefaultLinearScale == 1.0)` to py/glue.h (compile-time, no C++ API change) and a Python test that `QCPScale.symlog()` equals `symlog(2.0, 10.0, 1.0)`. | S |
| T13f.6 | QCPHandle lists (12 lines) untried with replace-type + conversion rule | OPEN-CODE | Do not use replace-type (already refused by shiboken). Replace the four functions with add-functions taking `PyObject` sequences of QCPAxis, with a glue helper like `layoutElementsOf` (py/glue.h:~250), and `remove` the protected `refuseRangeAxes`. No C++ change. Tests: `setRangeDragAxes([x])`, `setRangeDragAxes([x],[y])`, same for Zoom, `zoom(rect, [x, y])`, wrong item type raises TypeError, a foreign axis warns. These calls are untested today. | M |
| T13f.7 | allow-list matches by name only | OPEN-TEST | pt/test_import.py:57-62 compares sets. Compare a `Counter` of names (the sum of group counts is 47 but the doc says 48: the Counter also settles that). | S |
| T13f.8 | flag-OR/MarginSides/QPen defaults keep C++ text | OPEN-CODE | Same as T13f.3. | S |
| T14.1 | garbage-cycle test fails only by crashing | FIXED (b6141064) | pt/test_lifetime.py: the rect-collected-in-a-cycle test now runs in a subprocess (child exit code checked, "ok" printed); a crash is a reported failure, not a pytest crash. Clean under build-py-asan too. No bug. | S |
| T14.2 | drawnDataRange and the dropped-function list are a surface gap | FIXED (89a45ad6) | Done: docs/python.md "Not yet in Python" now names `drawnDataRange` (optional QCPDataBox, no conversion), the `layerableAt` QVariant out-argument and the painter/raw-buffer members, next to the already-named `selectTest` details and `take`/`add`. | S |
| T14.3 | redundant LLVM_INSTALL_DIR line | NOT-A-DEFECT | One occurrence only (.github/workflows/python-wheels.yml:133) and shiboken needs it. | S |
| T14.4 | CI job unproven until PR | NEEDS-CI | The `twins_and_pictures` job triggers on push/PR to neoqcp-3.0 only. Read its pytest summary for "6 passed" in test_pictures, not "skipped". Same as final Minor 11. | S |

## Final-review minors and the "Final" ruling line
| id | item | status | evidence / proposed fix, files, test | size |
|----|------|--------|--------------------------------------|------|
| F1 | interval ids above 2^53 silently rounded (Minor 2, ruling "Final") | OPEN-CODE | py/glue-buffers.h:859-870 reads ids through `doublesOf`. For Python ints in a list the rounding happens before any check, so a range check on the double is not enough. Fix: read ids with `PyLong_AsLongLong` per item and from int64/uint64 buffers by itemsize. Test: `ids=[2**53 + 1]` and an int64 array give exact ids; `2**63` raises ValueError. | M |
| F2 | check-then-GIL window at finalisation (Minor 8) | OPEN-DOC | Say in the `pythonIsGone` comment (py/glue.h:19-23) that the window is inherent to the limited API. | S |
| F3 | link-callable path untested at exit | ALREADY-FIXED | pt/test_axes_tickers_bars.py:162-180,223-243. | S |
| F4 | Minor 1, 3, 5, 6, 7 | ALREADY-FIXED | Per the caller (8491b823). Spot checks: refusal of bool lists (T5.2), not-yet-bound note (docs/python.md:112-115), thread check first (T5.8). | S |
| F5 | Minor 4: array.array/bytearray cannot grow while shown | ALREADY-FIXED | docs/python.md:68-69. The list given to me still counted it as open. | S |
| F6 | Minor 9: `unlink()` leaves the link callables on the plot wrapper | OPEN-CODE | py/glue-axes.h:142 keeps the state under `linkTo.<addr>.`; `unlink()` (src/axis/axis-base.h:233) is bound as is. Add an injected prelude on `unlink` that drops the key (`Shiboken::Object::removeReference` on the plot wrapper). Test: closure over a large object via weakref dies after `unlink()`. A follower that dies first keeps one tuple until the plot dies: bounded, note it in the comment. | S |
| F7 | Minor 10 | OPEN-DOC | Same as T13d.6. | S |
| F8 | Minor 11 | NEEDS-CI | Same as T14.4. | S |
| F9 | InputEventScope resets currentInputEvent to nullptr instead of restoring | OPEN-CODE | **[C++]** src/core.cpp:4544-4550. Nested scopes for different events (a slot sends another event): the inner exit clears the outer's mark, so a later same-event nested entry fires the hook again. Save the previous value in the scope and restore it. It is a genuine C++ fix, not for the bindings. C++ test: in tests/auto next to `keyEventHookRunsAroundTheKeySignals`, a slot that sends a second event; assert the hook runs once per event, in matching pairs. | S |
| F10 | hook takes the GIL twice per mouse move/wheel with no Python slot | FIXED | Was: py/glue.h:73-91 locks the GIL before it knows whether a wrapper can exist. Ruling: fixed in C++. In a real event loop (events posted, GIL released by PySide) a busy Python thread made the hook cost about 8 ms per event: 17.8 ms with the hook against 9.6 ms without (1000 moves, 5 interleaved runs; the 9.6 ms is shiboken's own override lookups). Idle: 6.65 vs 5.91 us. Now each plot knows whether a slot is connected to a signal that hands out an input event, and without one the hook is not called. connectNotify (final) on the plot, the selection rect and text elements reports a connection; an element that joins a plot later reports the connections it already has; the library's own connections (selection rect, legend groups, intervals) do not count; a slot connected during an event still gets the hook after it. After: idle 5.79 vs 5.87 us, busy 9.92 ms vs 9.85 ms. C++ tests in tests/auto/test-qcustomplot (theInputHookWaitsForASlotOnAnInputSignal and the tests after it). Limit: a Python override that keeps its event past its return is invalidated by PySide, not by the hook (pt/test_lifetime.py, plot and layerable overrides). | M |
| F11 | copiedColumn does a per-item attribute lookup on numpy scalars in lists | OPEN-CODE | py/glue-buffers.h:191-193 sends every non-exact float to `refusesNonNumbers`, which reads `.dtype.kind`. Test `PyFloat_Check` (subclass, so np.float64) and `PyLong_Check` minus `PyBool_Check` first. Mechanical; existing bool and numpy tests cover it. | S |

## Declined to judge (final review)
| id | item | status | how to settle |
|----|------|--------|---------------|
| D1 | does shiboken write a header for every name `src_list.py --headers` predicts | NEEDS-CI | Locally on Coder: build once, then `ninja -n -C build-py`; "no work to do" means yes. A header that is always missing keeps the target dirty. No need for CI. |
| D2 | twins job: same text from the C++ and PySide Qt on ubuntu-latest, and offscreen GL/EGL for QRhi | NEEDS-CI | Only a CI run on ubuntu-latest. Locally one can only prove the pictures match on this machine. |
| D3 | does shiboken 6.12 release the GIL around the C++ destructor on every delete path | SETTLED | Ruling: probabilistic stress, 12 rounds per mode; deterministic would need a C++ test hook, and library code is not bent for tests. pt/test_lifetime.py test_a_pipeline_job_holding_the_column_does_not_deadlock_the_plot_delete: a subprocess shows a plot with a 2M-point numpy-viewed line, replots and deletes it (shiboken6.delete, del, interpreter teardown) under a spinning daemon thread; no deadlock, no crash, clean under build-py-asan. |
| D4 | thread guards cover only data setters, replot, shortcuts | NOT-A-DEFECT | Plan scope ("Python calls from the GUI thread"). docs/python.md:104-107 lists exactly what is guarded, so the page is right. |
| D5 | re-entrant re-link from inside a link callable or from a slot at the end of linkTo's emission scope | OPEN-TEST | Local: write the test (a forward callable that calls `follower.linkTo(...)` again; a `rangeChanged` slot that re-links). It may expose a bug; if it does the item becomes OPEN-CODE in py/glue-axes.h `linkAxisTo`. M. Part of T13d.1. |

## UNRECOGNIZED: the leftover signature lines
Allow-list: pt/test_import.py:28-39 (`UNRESOLVED_LEFTOVERS`). Counts per coverage.md:73-95: 12 + 30 + 4 + 1 = 47, the doc and ruling say 48 (one line unexplained; T13f.7 settles it).

Root cause, read from PySide 6.12 sources (~/.cache/pyside-setup-v6120/sources/shiboken6/shibokenmodule/files.dir/shibokensupport/signature/parser.py and mapping.py): the parser resolves a type or default text by `eval` in the namespace of `mapping.py` (`_resolve_type` -> `_resolve_value`, parser.py:251-274, 341-390). That namespace holds the module objects (so `NeoQCPBindings.QCPAxis` resolves) and, for PySide's own modules only, the bare names their `init_PySide6_*` functions import (mapping.py `Reloader.update`, "init_" + module name). `type_map` is checked first, before any eval.

| group | lines | what | typesystem-only fix? | C++ change needed? |
|-------|-------|------|----------------------|--------------------|
| A | 12 | `QList<QCPHandle<QCPAxis>>` arguments of setRangeDragAxes, setRangeZoomAxes, zoom, protected static refuseRangeAxes (src/layoutelements/layoutelement-axisrect.h:307-313, 486, 586) | Yes (T13f.6): `remove` the originals, add functions taking `PyObject` sequences, a glue helper, `remove` refuseRangeAxes. replace-type was refused by shiboken ("Unable to build meta type"). A conversion rule on `QCPHandle` would not change the printed name. | No (a `QList<QCPAxis*>` overload in C++ would be an API bent for the bindings: rejected) |
| B | 30 | Constructor keyword arguments made from Q_PROPERTY declarations, type printed as the bare C++ name: QCPRange, QCPScale, QCPScatterStyle, QCPLineEnding, QCPLayer, QCPColorGradient, QCPTheme, QCPTextStyle, QCPSelectionRect, QCPPlottable, QCPGraph, QCPDataSelection, QCPConnector, QCPColorScale, QCPBarsGroup, QCPAxisRect, QCPAxis, QCP.PixelLength | Not from the typesystem: shiboken prints the property's C++ text and the typesystem has no hook for it. A Python-side route exists without touching the API: after import, register the bare names in `shibokensupport.signature.mapping.type_map` (`{"QCPRange": NeoQCPBindings.QCPRange, ...}`), because `type_map` is checked first. Open questions that need a build: whether `shibokensupport` is importable before the first signature access, and that it touches a private PySide module (pinned 6.12.0, a test fails loudly on a bump). If that is unwanted, keep this group in the allow-list as "PySide cannot resolve third-party property types". Needs Sonnet-level judgment. | No (changing the Q_PROPERTY text is a C++ change for the bindings: rejected) |
| C | 4 | Default expressions with `|`: 3 `QCP.Capabilities required = capRectangular | capStraightKey [| capColourScale]` in constructors of QCPPlottable, QCPPlottable1D, QCPLine, QCPIntervals (src/plottables/plottable.h:140, plottable1d.h:69, plottable-line.h:36, plottable-intervals.h:40), and 1 `MarginSides(msLeft|msRight)` in the `QCPAlignmentGroup.create` add-function (typesystem.xml:2353) | Yes. For the add-function: `PyObject@sides@ = nullptr` and fall back to left|right in the body (the pen pattern). For the constructors: `<modify-argument index="1"><remove-argument/><replace-default-expression with="..."/></modify-argument>` so Python never sees `required` (it is a subclassing parameter). Alternative for all four: the `type_map` registration of group B. | No |
| D | 1 | `QPen(Qt::NoPen)` default of the `QCPTextStyle` add-function (typesystem.xml:879) | Yes: `PyObject@pen@ = nullptr` with the existing `penArgument` helper (None keeps NoPen); same pattern the pen keywords already use. Keep keyword name `pen`. | No |

Result if groups A, C, D are done: 35 lines go, 30 stay (group B) unless the `type_map` route works, which empties the list.

## Declined items that can be settled locally vs only on CI
- Local on Coder: D1 (`ninja -n`), D3 (subprocess stress test), D5 (write the test), T5.1 (measure size), T7.3 (read the shiboken log), F10 (measure).
- Only on CI: D2 (fonts and GL on ubuntu-latest), T1.3 (Windows target naming), T14.4/F8 (first run of the twins job), T6.3 (same as D2).

## Proposed task grouping (OPEN items only)
Judgment = needs Sonnet-level reading. Mechanical = a careful implementer with the row text is enough.

1. **W1 Signature residue** (typesystem.xml, glue.h, pt/test_import.py, coverage.md): T13f.3, T13f.6, T13f.8, T13f.7, T13f.5, T13f.1, T13f.2, group B decision. Group A, C, D mechanical; group B and the new list tests need judgment. Size M. Build on Coder, one build at a time.
2. **W2 Creators and parts** (typesystem.xml creator sections, glue.h, pt/test_part_returns.py, pt/test_item_positions.py, pt/test_misuse.py): T10.3, T11.3, T10.4, T10.5, T11.1, T11.2, T11.5, T3.3, T3.4b, T3.5, T3.10. Judgment (T10.3/T11.3 refactor, T3.3, T3.10). M.
3. **W3 Linked axes and tickers** (glue-axes.h, typesystem.xml axis sections, pt/test_axes_tickers_bars.py): T13d.1, T13d.2, T13d.3, T13d.5, F6, D5, T13d.6/F7. Judgment (re-entrancy may expose a bug). M.
4. **W4 Input events and finalisation** (glue.h, glue-misuse.h, src/core.cpp, tests/auto/test-qcustomplot.cpp, pt/test_lifetime.py, pt/test_misuse.py): T12.6, F9 **[C++]**, F10 (measure first), T4.4, T5.6, F2/T5.7, D3. Judgment. M. Needs a C++ test for F9.
5. **W5 Data columns** (glue-buffers.h and new headers, typesystem.xml includes, meson.build, pt/test_numpy_data.py, pt/test_remaining_classes.py): T5.5 (split, mechanical), T5.9, F11, F1 (judgment), T13a.1, T9.2, T9.1b, T13e2.4. M.
6. **W6 C++ misuse message** (src/axis/axis-base.cpp, layoutelement-colorscale.cpp, plottable-colormapped.cpp, tests/auto, pt/test_misuse.py): T4.1 **[C++]**. Small, but the C++ test and the three message sites need care. S.
7. **W7 Lifetime and ownership tests** (pt/test_item_bases_and_groups.py, pt/test_handles.py, pt/test_lifetime.py, pt/test_classic_color_map.py): T13a.5, T13e2.1, T13e2.2, T13e2.5, T13e2.7, T14.1. Mechanical once the intended outcome is pinned by running; the pin choice is a small judgment. S.
8. **W8 Remaining Python tests** (pt/test_surface.py, pt/test_styling_export.py, pt/test_coverage_gaps.py, pt/test_fill_between.py, pt/test_part_returns.py): T2.1, T2.2, T7.1, T8.2, T12.3, T13c.3, T13c.4, T13f.4. Mechanical (T8.2 pixel test needs some care). S.
9. **W9 Example and picture helpers** (examples/user-code/run.h, pt/pictures.py, pt/test_pictures.py): T6.1, T6.2, T6.5, T6.6, T7.2. Mechanical. S.
10. **W10 Docs and comments** (docs/python.md, docs/plans/neoqcp-3/python-step2-coverage.md, test comments): T1.2b, T13e1.1, T13e1.2, T13e1.3, T13e2.3, T14.2, plus the doc parts of T13f.1/2 and F2. Mechanical. S.
11. **W11 Verification on Coder / CI (no code)**: D1, D2, T1.3, T5.1, T7.3, T14.4/F8, T6.3. Run once, record the answers; D2, T1.3, T14.4 wait for the merge PR.
