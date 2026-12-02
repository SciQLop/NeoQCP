# NeoQCP 3.0 — retrospective (2026-12-02)

Written after the no-raw-pointers and deferred-removal plans, as the maintainer asked on 2026-11-28:
what went wrong, which design issues remain, and whether 3.0 is worth it against a new library.

## The short answer

Keep 3.0. The one structural fault that made the last two plans long was fixed in place, not
by a rewrite. A new library would start again from zero on everything 3.0 already does well.

## What the last two plans were really about

Both plans (2026-11-22 to 2026-12-02, 310 commits, about 29k lines added in `src` and `tests`) chased
one bug class:

1. QCustomPlot sends its signals at once, in the middle of its own work.
2. A user slot may delete anything, the plot included.
3. Objects point at each other with raw pointers.
4. So a slot can free an object the library is still walking, and the library reads freed memory.

Each fix closed one path. The next review found a sibling path. Rounds 16-23 of the no-raw-pointers
plan and cleanup rounds 1-9 of deferred removal (task 3) were this loop.

The loop stopped only when the rule changed for the whole library, not per path:

- **One emission queue per thread.** While any library operation is open, every signal waits. It is
  sent when the outermost operation ends. User code never runs in the middle of library work.
- **The Qt model for removal.** Removing an object takes it out at once. The container sends a
  removed signal. The object is freed later, by `deleteLater()` or the drain. `destroyed()` keeps its
  Qt meaning.
- **Dying objects are quiet** (the 11-26 rulings). They block signals, and they neither take nor
  are taken.

That is the "no user code during a library operation" rule the 11-28 note asked about. 3.0 has it
now. Everything else in the fix list was a consequence.

## What went wrong

### In the design

- **Per-path fixes on a whole-library fault.** The bug class was visible by round 5. The global
  rule came around round 23. Lesson: after two findings with the same root, stop fixing doors and
  change the rule at the shared function.
- **Rulings that were wrong.** Five rulings had to be reversed:
  - a plot-less layout taking an element out of its plot silently moved data, and was replaced by a refusal;
  - the "parked take" created a retired-but-listed half-state, and was replaced by snapshot loops;
  - `default_library` let a parent project flip NeoQCP to shared, and was replaced by NeoQCP's own option;
  - Windows and macOS shared CI legs lost static coverage, and MSVC exports were incomplete;
  - one spike value in task 4.

  Each one cost a round. The common thread is designs that add a state, instead of removing one.
- **Too many states for one object.** An object can be live, retired, unlisted, being destroyed,
  or past its type in a base destructor. The library now answers each one correctly. The cost is a
  lint with eight rules and 177 self-test lines, which guards conventions the type system cannot see.

### In the process

- **Opencode needed a full check every round.** It skipped the Coder runs three times. It built
  locally against the rule twice. One of those local builds broke the Coder ASan folder. It also
  edited a project that is not ours. Every claim was re-run on Coder before it was accepted, and that
  is the only reason none of this shipped.
- **A wait loop stalled for 7 hours.** `pgrep -f` matched its own command line. Waiters now watch
  the agent's status.
- **CI found what Coder could not.** On the first push:
  - the CMake file list missed `retire.cpp` and `retire.h`;
  - the lint ran past 30 s on Intel macOS;
  - a death test could not read its child's output on Windows;
  - a picture was taken during the busy fade on Apple Silicon.

  The first was avoidable: `tests/cmake/check-sources.py` was already a known pre-push step (6h).
  It joins the clang check in the pre-push list.

## Design issues that remain

- **Raw pointers inside the library.** Users hold handles now. Inside, parts still point at each
  other (`mParentPlot`, an area's inset layout, axis links). The retire step makes this safe, but
  safety comes from discipline and the lint, not from the types.
- **One QObject per part.** Each axis, layer and item is a QObject with signals. That is the root
  of the "a slot runs mid-operation" exposure, and the reason the emission queue is needed at all.
- **Shared library on Windows.** MSVC does not export every class yet (backlog d1).
- **Leak check (done 12-02).** Valgrind over 36 classes found one leak of ours: a thread's signal
  queue was never freed, 32 B per ended worker thread. It is now freed at thread exit. All 94 doc
  pictures were redrawn and match. LeakSanitizer still cannot run on Coder (no ptrace).

## 3.0 or a new library?

A new library would be built differently:

- the plot owns every object;
- users hold ids;
- parts are plain data, not QObjects;
- events are queued by design.

That removes the whole bug class by construction.

But 3.0 now gives users the same guarantees:

- handles instead of pointers;
- no user code during an operation;
- removals announced the Qt way.

What it keeps is worth a lot:

- the QRhi renderer;
- the data pipeline;
- the matplotlib-grade targets;
- SciQLopPlots on top;
- 5889 tests that pin all of it.

A rewrite would spend months reaching that, and its first users would find the bugs these tests
already hold.

**Recommendation:** keep 3.0. Treat "parts are plain data, users hold ids" as a direction for
new code in 3.x, not a rewrite. Revisit only if a new feature cannot be built without another
per-path teardown fix. That would be the sign the model leaks again.
