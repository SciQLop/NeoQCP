"""Removed parts and refused ranges: a rect a new grid removed, or a plot that was
deleted, raises RuntimeError from Python; a refused range warns and keeps the old range."""

import gc
import os
import subprocess
import sys
import textwrap

import pytest
import shiboken6
from PySide6.QtCore import QCoreApplication, QEvent, QPoint, QPointF, Qt
from PySide6.QtGui import QKeyEvent, QMouseEvent, QWheelEvent
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QWidget

import NeoQCP


def test_a_rect_removed_by_a_new_grid_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.setAxisRectGrid(2, 1)
    lower = plot.axisRect(1, 0)
    plot.setAxisRectGrid(1, 1)              # the lower rect leaves the plot, freed by deleteLater
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    with pytest.raises(RuntimeError):
        lower.xAxis()


def test_a_rect_of_a_deleted_plot_raises(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    # `del plot` does not delete the plot: the rect keeps it alive, as an Axes keeps its Figure.
    shiboken6.delete(plot)
    gc.collect()
    with pytest.raises(RuntimeError):
        rect.xAxis()


def test_a_refused_range_warns_and_keeps_the_range(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    axis.setRange(0, 5)
    with pytest.warns(NeoQCP.MisuseWarning, match="outside the bounds the axis can show"):
        axis.setRange(1e300, 1e301)
    r = axis.range()
    assert (r.lower, r.upper) == (0, 5)


# Runs in a subprocess: the cycle's collection frees a rect's plot, whose teardown invalidates the
# rect wrapper while the collector is still clearing it. A crash here would take down pytest rather
# than report as a failure, so the child's exit code is what is checked.
_CYCLE_COLLECT_SCRIPT = textwrap.dedent("""
    import gc, sys
    sys.path.insert(0, sys.argv[1])
    from PySide6.QtWidgets import QApplication
    app = QApplication([])
    import NeoQCP
    cycle = [NeoQCP.QCustomPlot().axisRect()]
    cycle.append(cycle)
    del cycle
    gc.collect()
    NeoQCP.QCustomPlot().axisRect().xAxis().range()
    print("ok")
""")


def test_a_rect_collected_in_a_cycle_does_not_crash_the_next_plot():
    package_parent = os.path.dirname(os.path.dirname(NeoQCP.__file__))
    result = subprocess.run(
        [sys.executable, "-c", _CYCLE_COLLECT_SCRIPT, package_parent],
        capture_output=True, text=True, timeout=120,
        env={**os.environ, "QT_QPA_PLATFORM": "offscreen"},
    )
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-500:])
    assert result.stdout.strip() == "ok"
    assert "Fatal Python error" not in result.stderr


# Runs in a subprocess, as a crash. A shown plot is held by a cycle only, and its item's draw runs the collector,
# which drops the plot's last reference in the middle of the plot's own paint event. Qt goes on using the widget
# after the event, so the plot must be deleted later, by a DeferredDelete event, which an event filter sees. A Python
# override of event() drops its last reference after the override; one that runs a nested event loop must not
# end the plot's mark early.
_COLLECTED_MID_EVENT_SCRIPT = textwrap.dedent("""
    import gc, sys
    sys.path.insert(0, sys.argv[1])
    from PySide6.QtCore import QCoreApplication, QEvent, QObject
    from PySide6.QtTest import QTest
    from PySide6.QtWidgets import QApplication
    app = QApplication([])
    import NeoQCP

    class CollectingItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()
            self.at = self.createPosition("at")

        def draw(self, context):
            gc.collect()

    class Overriding(NeoQCP.QCustomPlot):
        def event(self, event):
            return super().event(event)

    class NestingLoop(NeoQCP.QCustomPlot):
        def event(self, event):
            handled = super().event(event)
            QCoreApplication.sendPostedEvents(app, QEvent.Type.MetaCall)
            return handled

    class DeferredDeleteSeen(QObject):
        seen = False

        def eventFilter(self, watched, event):
            if event.type() == QEvent.Type.DeferredDelete:
                DeferredDeleteSeen.seen = True
            return False

    deletion = DeferredDeleteSeen()
    destroyed = []

    def show_a_plot_only_a_cycle_holds(make):
        plot = make()
        plot.resize(300, 200)
        plot.show()
        QTest.qWaitForWindowExposed(plot)
        plot.installEventFilter(deletion)
        plot.destroyed.connect(lambda: destroyed.append(DeferredDeleteSeen.seen))
        plot.add(CollectingItem())
        cycle = [plot]
        cycle.append(cycle)
        plot.replot(NeoQCP.QCustomPlot.RefreshPriority.rpQueuedReplot)

    gc.disable()
    show_a_plot_only_a_cycle_holds(
        {"plain": NeoQCP.QCustomPlot, "overriding": Overriding, "nesting a loop": NestingLoop}[sys.argv[2]])
    for _ in range(5):
        app.processEvents()
        QTest.qWait(20)
    gc.collect()
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    print("destroyed", destroyed)
""")


@pytest.mark.parametrize("kind", ["plain", "overriding", "nesting a loop"])
def test_a_plot_collected_during_its_own_event_is_deleted_after_it(kind):
    package_parent = os.path.dirname(os.path.dirname(NeoQCP.__file__))
    result = subprocess.run(
        [sys.executable, "-X", "faulthandler", "-c", _COLLECTED_MID_EVENT_SCRIPT, package_parent, kind],
        capture_output=True, text=True, timeout=120,
        env={**os.environ, "QT_QPA_PLATFORM": "offscreen", "PYTHONMALLOC": "debug"},
    )
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-1500:])
    assert result.stdout.strip() == "destroyed [True]"


def test_a_new_rect_at_a_freed_address_is_usable(qapp):
    # A freed rect's address is reused by the next rect; the new rect must not get the dead wrapper.
    plot = NeoQCP.QCustomPlot()
    plot.setAxisRectGrid(2, 1)
    lower = plot.axisRect(1, 0)
    address = shiboken6.getCppPointer(lower)[0]
    plot.setAxisRectGrid(1, 1)
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    for _ in range(100):
        plot.setAxisRectGrid(2, 1)
        rect = plot.axisRect(1, 0)
        if shiboken6.getCppPointer(rect)[0] == address:
            break
        plot.setAxisRectGrid(1, 1)
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    else:
        pytest.skip("the allocator never reused the freed rect's address (seen on macOS)")
    assert rect.xAxis() is not None
    del lower
    gc.collect()
    assert rect.xAxis() is not None


# A part that reaches Python as a C++-emitted click argument, fired by a real mouse click. Each case
# runs in a subprocess: a use-after-free there crashes the child, not pytest.
# The script prints "RESULT <outcome>": RAISED (a stored part used after its part or plot is
# gone), KEPT VALID (the stored part keeps its plot alive and still works).
CLICK_SCRIPT = textwrap.dedent("""
    import gc, sys, weakref
    import shiboken6
    from PySide6.QtCore import QCoreApplication, QEvent, QPoint, Qt
    from PySide6.QtTest import QTest
    from PySide6.QtWidgets import QApplication
    import NeoQCP

    def scenario(case, mode):
        stored = []
        plot = NeoQCP.QCustomPlot()
        plot.resize(400, 300)
        plot.show()
        QTest.qWaitForWindowExposed(plot)
        rect = plot.axisRect()
        x, y = rect.xAxis(), rect.yAxis()
        x.setRange(0, 10)
        y.setRange(-1, 1)
        rect.line([0.0, 10.0], [0.0, 0.0])
        plot.replot()
        if case == "plottable":
            plot.plottableClick.connect(lambda part, index, event: stored.append(part))
            pixel = QPoint(round(x.coordToPixel(5.0)), round(y.coordToPixel(0.0)))
        else:
            plot.axisClick.connect(lambda axis, part, event: stored.append(axis))
            pixel = QPoint(round(x.coordToPixel(5.0)), rect.bottom() + 4)
        QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, pixel)
        if not stored:
            sys.exit("NO_CLICK")
        getattr(plot, "plottableClick" if case == "plottable" else "axisClick").disconnect()
        if mode == "remove":
            plot.removePlottable(0)
        return weakref.ref(plot), stored


    def touch(case, part):
        return part.name() if case == "plottable" else part.label()


    case, mode = sys.argv[1], sys.argv[2]
    app = QApplication([])
    plot_ref, stored = scenario(case, mode)
    gc.collect()
    part = stored[0]
    if mode == "remove":
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    if mode == "delete":
        shiboken6.delete(plot_ref())
    gc.collect()
    if mode == "keep":
        alive = plot_ref() is not None
        valid = touch(case, part) is not None
        print("RESULT", "KEPT VALID" if alive and valid else f"FREED alive={alive}")
        sys.exit(0)
    try:
        touch(case, part)
    except RuntimeError:
        print("RESULT RAISED")
        sys.exit(0)
    print("RESULT NO_ERROR")
    sys.exit(3)
""")


@pytest.mark.parametrize(
    "case, mode, expected",
    [
        ("plottable", "remove", "RAISED"),
        ("plottable", "delete", "RAISED"),
        ("axis", "delete", "RAISED"),
    ],
)
def test_a_part_from_a_cpp_click_follows_its_plot(case, mode, expected):
    result = subprocess.run(
        [sys.executable, "-c", CLICK_SCRIPT, case, mode],
        capture_output=True, text=True, timeout=120,
        env={**os.environ, "QT_QPA_PLATFORM": "offscreen"},
    )
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-500:])
    assert f"RESULT {expected}" in result.stdout, result.stdout


def test_axis_click_hands_back_the_rects_own_axis(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.resize(400, 300)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    rect = plot.axisRect()
    rect.xAxis().setRange(0, 10)
    rect.yAxis().setRange(-1, 1)
    rect.line([0.0, 10.0], [0.0, 0.0])
    plot.replot()
    clicked = []
    plot.axisClick.connect(lambda axis, part, event: clicked.append(axis))
    below_x_axis = QPoint(round(rect.xAxis().coordToPixel(5.0)), rect.bottom() + 4)
    QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, below_x_axis)
    assert clicked and clicked[0] is rect.xAxis()


def test_selected_axes_are_the_rects_own_axes_until_deselected(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.setInteractions(NeoQCP.QCP.iSelectAxes)
    plot.resize(400, 300)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    rect = plot.axisRect()
    rect.xAxis().setRange(0, 10)
    rect.yAxis().setRange(-1, 1)
    plot.replot()
    assert plot.selectedAxes() == []
    below_x_axis = QPoint(round(rect.xAxis().coordToPixel(5.0)), rect.bottom() + 4)
    QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, below_x_axis)
    selected = plot.selectedAxes()
    assert len(selected) == 1 and selected[0] is rect.xAxis()
    plot.deselectAll()
    assert plot.selectedAxes() == []


# A click part held by the caller, with the plot's only other reference dropped. Nothing else holds
# the plot here: the stored part must keep it alive, or the part is left pointing at a freed plot.
HELD_PART_SCRIPT = textwrap.dedent("""
    import gc, weakref
    from PySide6.QtCore import QPoint, Qt
    from PySide6.QtTest import QTest
    from PySide6.QtWidgets import QApplication
    import NeoQCP

    app = QApplication([])


    def clicked_part():
        plot = NeoQCP.QCustomPlot()
        plot.resize(400, 300)
        plot.show()
        QTest.qWaitForWindowExposed(plot)
        rect = plot.axisRect()
        x, y = rect.xAxis(), rect.yAxis()
        x.setRange(0, 10)
        y.setRange(-1, 1)
        rect.line([0.0, 10.0], [0.0, 0.0])
        plot.replot()
        stored = []
        plot.plottableClick.connect(lambda part, index, event: stored.append(part))
        QTest.mouseClick(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier,
                         QPoint(round(x.coordToPixel(5.0)), round(y.coordToPixel(0.0))))
        plot.plottableClick.disconnect()
        return weakref.ref(plot), stored[0]


    plot_ref, part = clicked_part()
    gc.collect()
    if plot_ref() is None:
        print("RESULT FREED")
        raise SystemExit(0)
    print("RESULT", "KEPT VALID" if part.name() is not None else "INVALID")
""")


def test_a_held_click_part_keeps_its_plot_alive():
    result = subprocess.run(
        [sys.executable, "-c", HELD_PART_SCRIPT],
        capture_output=True, text=True, timeout=120,
        env={**os.environ, "QT_QPA_PLATFORM": "offscreen"},
    )
    assert result.returncode == 0, (result.returncode, result.stdout, result.stderr[-500:])
    assert "RESULT KEPT VALID" in result.stdout, result.stdout


def test_key_event_kept_by_a_slot_raises_once_the_emit_returns(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.resize(200, 150)
    plot.show()
    kept = []
    plot.keyPress.connect(kept.append)
    QTest.keyClick(plot, Qt.Key_A)
    assert len(kept) == 1
    with pytest.raises(RuntimeError):
        kept[0].key()


def test_key_release_kept_by_a_slot_raises_once_the_emit_returns(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.resize(200, 150)
    plot.show()
    kept = []
    plot.keyRelease.connect(kept.append)
    QTest.keyRelease(plot, Qt.Key_A)
    assert len(kept) == 1
    with pytest.raises(RuntimeError):
        kept[0].key()


def test_a_key_accepted_in_a_slot_is_accepted_for_qt(qapp):
    plot = NeoQCP.QCustomPlot()
    plot.resize(200, 150)
    plot.show()
    plot.keyPress.connect(lambda event: event.accept())
    event = QKeyEvent(QEvent.KeyPress, Qt.Key_A, Qt.NoModifier)
    QApplication.sendEvent(plot, event)
    assert event.isAccepted()


def test_a_subclass_reads_its_key_press_after_super(qapp):
    seen = []

    class Plot(NeoQCP.QCustomPlot):
        def keyPressEvent(self, event):
            super().keyPressEvent(event)
            seen.append((event.key(), event.isAccepted()))

    plot = Plot()
    plot.resize(200, 150)
    plot.show()
    QTest.keyClick(plot, Qt.Key_A)
    assert seen == [(int(Qt.Key_A), False)]


def test_a_subclass_reads_its_key_release_after_super(qapp):
    seen = []

    class Plot(NeoQCP.QCustomPlot):
        def keyReleaseEvent(self, event):
            super().keyReleaseEvent(event)
            seen.append((event.key(), event.isAccepted()))

    plot = Plot()
    plot.resize(200, 150)
    plot.show()
    QTest.keyRelease(plot, Qt.Key_A)
    assert seen == [(int(Qt.Key_A), False)]


def test_a_subclass_slot_keeps_its_key_press_raises_once_the_override_returns(qapp):
    kept = []

    class Plot(NeoQCP.QCustomPlot):
        def keyPressEvent(self, event):
            super().keyPressEvent(event)

    plot = Plot()
    plot.resize(200, 150)
    plot.show()
    plot.keyPress.connect(kept.append)
    QTest.keyClick(plot, Qt.Key_A)
    assert len(kept) == 1
    with pytest.raises(RuntimeError):
        kept[0].key()


def test_a_subclass_slot_keeps_its_key_release_raises_once_the_override_returns(qapp):
    kept = []

    class Plot(NeoQCP.QCustomPlot):
        def keyReleaseEvent(self, event):
            super().keyReleaseEvent(event)

    plot = Plot()
    plot.resize(200, 150)
    plot.show()
    plot.keyRelease.connect(kept.append)
    QTest.keyRelease(plot, Qt.Key_A)
    assert len(kept) == 1
    with pytest.raises(RuntimeError):
        kept[0].key()


def test_a_slot_that_sends_the_same_key_event_again_leaves_the_override_its_event(qapp):
    inside_override = []

    class Plot(NeoQCP.QCustomPlot):
        def keyPressEvent(self, event):
            super().keyPressEvent(event)
            inside_override.append(event.key())

    plot = Plot()
    plot.resize(200, 150)
    plot.show()
    resent = []

    def resend_once(kept):
        if not resent:
            resent.append(True)
            QApplication.sendEvent(plot, kept)

    plot.keyPress.connect(resend_once)
    QTest.keyClick(plot, Qt.Key_A)
    assert resent == [True]
    assert inside_override == [int(Qt.Key_A)] * 2


def test_a_slot_that_sends_another_key_event_then_the_first_again_leaves_both_overrides_their_events(qapp):
    seen = []

    class Plot(NeoQCP.QCustomPlot):
        def keyPressEvent(self, event):
            super().keyPressEvent(event)
            seen.append(event.key())

    plot = Plot()
    plot.resize(200, 150)
    plot.show()
    other = QKeyEvent(QEvent.KeyPress, Qt.Key_B, Qt.NoModifier)
    sending = []

    def send_b_then_a_again(kept):
        if not sending:
            sending.append(True)
            QApplication.sendEvent(plot, other)
            QApplication.sendEvent(plot, kept)

    plot.keyPress.connect(send_b_then_a_again)
    QTest.keyClick(plot, Qt.Key_A)
    assert seen == [int(Qt.Key_B), int(Qt.Key_A), int(Qt.Key_A)]    # the slots run inside super(), so A reads its event last


LEFT, NO_MODIFIER = Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier


def shown_plot_with_a_line(cls=NeoQCP.QCustomPlot):
    plot = cls()
    plot.resize(400, 300)
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    rect = plot.axisRect()
    rect.xAxis().setRange(0, 10)
    rect.yAxis().setRange(-1, 1)
    rect.line([0.0, 10.0], [0.0, 0.0])
    plot.replot()
    return plot, QPoint(round(rect.xAxis().coordToPixel(5.0)), round(rect.yAxis().coordToPixel(0.0)))


def wheel_at(plot, pixel):
    point = QPointF(pixel)
    return QWheelEvent(point, point, QPoint(), QPoint(0, 120), Qt.MouseButton.NoButton, NO_MODIFIER,
                       Qt.ScrollPhase.NoScrollPhase, False)


def dragged_to(pixel):
    point = QPointF(pixel)
    return QMouseEvent(QEvent.Type.MouseMove, point, point, Qt.MouseButton.NoButton, LEFT, NO_MODIFIER)


def assert_every_kept_event_is_dead(kept, at_least):
    assert len(kept) >= at_least
    for event in kept:
        with pytest.raises(RuntimeError):
            event.position()


def test_a_slot_keeps_a_mouse_event_raises_once_the_signal_is_done(qapp):
    plot, pixel = shown_plot_with_a_line()
    kept = []
    for signal in (plot.mousePress, plot.mouseMove, plot.mouseRelease, plot.mouseDoubleClick):
        signal.connect(kept.append)
    QTest.mouseMove(plot, pixel)
    QTest.mousePress(plot, LEFT, NO_MODIFIER, pixel)
    QTest.mouseRelease(plot, LEFT, NO_MODIFIER, pixel)
    QTest.mouseDClick(plot, LEFT, NO_MODIFIER, pixel)
    assert_every_kept_event_is_dead(kept, 3)


def test_a_slot_keeps_a_wheel_event_raises_once_the_signal_is_done(qapp):
    plot, pixel = shown_plot_with_a_line()
    kept = []
    plot.mouseWheel.connect(kept.append)
    QApplication.postEvent(plot, wheel_at(plot, pixel))     # a posted event is Qt's, as a real wheel is
    QApplication.processEvents()
    assert_every_kept_event_is_dead(kept, 1)


def test_a_slot_keeps_a_click_signal_event_raises_once_the_signal_is_done(qapp):
    plot, pixel = shown_plot_with_a_line()
    kept = []
    plot.plottableClick.connect(lambda plottable, index, event: kept.append(event))
    plot.plottableDoubleClick.connect(lambda plottable, index, event: kept.append(event))
    QTest.mouseClick(plot, LEFT, NO_MODIFIER, pixel)
    QTest.mouseDClick(plot, LEFT, NO_MODIFIER, pixel)
    assert_every_kept_event_is_dead(kept, 2)


def test_a_slot_keeps_a_text_element_click_event_raises_once_the_signal_is_done(qapp):
    plot, _ = shown_plot_with_a_line()
    title = NeoQCP.QCPTextElement(plot, "Title")
    plot.plotLayout().insertRow(0)
    plot.plotLayout().addElement(0, 0, title)
    plot.replot()
    kept = []
    title.clicked.connect(kept.append)
    title.doubleClicked.connect(kept.append)
    where = title.outerRect().center()
    QTest.mouseClick(plot, LEFT, NO_MODIFIER, where)
    QTest.mouseDClick(plot, LEFT, NO_MODIFIER, where)
    assert_every_kept_event_is_dead(kept, 2)


def test_a_mouse_event_made_in_python_stays_valid_after_its_signals(qapp):
    plot, pixel = shown_plot_with_a_line()
    plot.mousePress.connect(lambda event: None)
    point = QPointF(pixel)
    event = QMouseEvent(QEvent.Type.MouseButtonPress, point, point, LEFT, LEFT, NO_MODIFIER)
    QApplication.sendEvent(plot, event)
    assert event.position() == point


def test_a_subclass_reads_its_mouse_press_after_super_and_a_kept_one_dies(qapp):
    seen, kept = [], []

    class Plot(NeoQCP.QCustomPlot):
        def mousePressEvent(self, event):
            super().mousePressEvent(event)
            seen.append(event.position().toPoint())

    plot, pixel = shown_plot_with_a_line(Plot)
    plot.mousePress.connect(kept.append)
    QTest.mousePress(plot, LEFT, NO_MODIFIER, pixel)
    assert seen == [pixel]
    assert_every_kept_event_is_dead(kept, 1)


# The last holder of a numpy column can be a pipeline job on a QThreadPool thread: it holds the data source, so
# its buffer guard, and the guard takes the GIL to release the buffer. Each round shows a plot with a big
# numpy-viewed line, starts its resampling by a replot, and deletes the plot while the job may still run. A
# daemon thread spins in Python all the time, so the guard has to win the GIL from it. A deadlock shows as the
# subprocess timeout, a crash as the return code. The spin count must keep advancing after each delete.
_DELETE_WHILE_A_JOB_HOLDS_THE_COLUMN = """
import sys, threading, time
sys.path.insert(0, {package_parent!r})
from PySide6.QtWidgets import QApplication
app = QApplication([])
import numpy as np, shiboken6, NeoQCP
turns = [0]
started = threading.Event()
def spin():
    started.set()
    while True:
        turns[0] += 1
threading.Thread(target=spin, daemon=True).start()
started.wait()
def make_plot():
    plot = NeoQCP.QCustomPlot()
    plot.resize(300, 200)
    plot.show()
    x = np.arange(2_000_000, dtype=float)
    plot.axisRect().line(x, np.sin(x * 1e-3))
    plot.axisRect().xAxis().setRange(0, 2_000_000)
    plot.replot()
    return plot
def advances(before):
    deadline = time.monotonic() + 20
    while turns[0] == before and time.monotonic() < deadline:
        pass
    assert turns[0] > before, "the spinning thread stopped after the delete"
mode = {mode!r}
for _ in range(12):
    plot = make_plot()
    before = turns[0]
    if mode == "shiboken_delete":
        shiboken6.delete(plot)
    elif mode == "del":
        del plot
    else:
        break
    advances(before)
    app.processEvents()
print("ok")
"""


@pytest.mark.parametrize("mode", ["shiboken_delete", "del", "interpreter_teardown"])
def test_a_pipeline_job_holding_the_column_does_not_deadlock_the_plot_delete(mode):
    package_parent = os.path.dirname(os.path.dirname(NeoQCP.__file__))
    script = textwrap.dedent(_DELETE_WHILE_A_JOB_HOLDS_THE_COLUMN).format(package_parent=package_parent, mode=mode)
    result = subprocess.run([sys.executable, "-c", script], capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == "ok"
    assert "Fatal Python error" not in result.stderr


def test_an_override_that_keeps_its_input_event_cannot_read_it_afterwards(qapp, counted_input_hook):
    # No slot is connected, so the plot never calls the input hook (a counter here, in place of the bindings'
    # own): the RuntimeError comes from PySide, which invalidates the argument of a virtual call after it.
    kept = []

    class Plot(NeoQCP.QCustomPlot):
        def mouseMoveEvent(self, event):
            kept.append(event)
            super().mouseMoveEvent(event)

        def wheelEvent(self, event):
            kept.append(event)
            super().wheelEvent(event)

        def keyPressEvent(self, event):
            kept.append(event)
            super().keyPressEvent(event)

    plot, pixel = shown_plot_with_a_line(Plot)
    with counted_input_hook() as hook_calls:
        QTest.mouseMove(plot, pixel)
        QApplication.postEvent(plot, wheel_at(plot, pixel))
        QApplication.processEvents()
        QTest.keyClick(plot, Qt.Key_A)
    assert hook_calls == []
    assert len(kept) >= 3
    for event in kept:
        with pytest.raises(RuntimeError):
            event.accept()
            event.isAccepted()


def test_a_layerable_override_that_keeps_its_input_event_cannot_read_it_afterwards(qapp, counted_input_hook):
    # The layerables' input virtuals (a text element here) take their event from the plot, not from a signal:
    # PySide invalidates the argument after the override, with the plot's hook off (no slot connected).
    kept = {}

    class Title(NeoQCP.QCPTextElement):
        def mousePressEvent(self, event, details):
            kept.setdefault("press", event)
            super().mousePressEvent(event, details)

        def mouseMoveEvent(self, event, start):
            kept.setdefault("move", event)
            super().mouseMoveEvent(event, start)

        def mouseReleaseEvent(self, event, start):
            kept.setdefault("release", event)
            super().mouseReleaseEvent(event, start)

        def mouseDoubleClickEvent(self, event, details):
            kept.setdefault("double click", event)
            super().mouseDoubleClickEvent(event, details)

        def wheelEvent(self, event):
            kept.setdefault("wheel", event)
            super().wheelEvent(event)

        def selectEvent(self, event, additive, details, changed):
            kept.setdefault("select", event)

    plot, _ = shown_plot_with_a_line()
    plot.setInteractions(NeoQCP.QCP.Interaction.iSelectOther)
    title = Title(plot, "Title")
    title.setSelectable(NeoQCP.QCP.SelectionType.stWhole)
    plot.plotLayout().insertRow(0)
    plot.plotLayout().addElement(0, 0, title)
    plot.replot()
    where = title.outerRect().center()
    with counted_input_hook() as hook_calls:
        QTest.mousePress(plot, LEFT, NO_MODIFIER, where)
        QApplication.postEvent(plot, dragged_to(where + QPoint(20, 0)))    # posted: the event is Qt's; past the click threshold
        QApplication.processEvents()
        QTest.mouseRelease(plot, LEFT, NO_MODIFIER, where + QPoint(20, 0))
        QTest.mouseClick(plot, LEFT, NO_MODIFIER, where)                     # a click that does not move selects
        QTest.mouseDClick(plot, LEFT, NO_MODIFIER, where)
        QApplication.postEvent(plot, wheel_at(plot, where))
        QApplication.processEvents()
    assert hook_calls == []
    assert set(kept) == {"press", "move", "release", "double click", "wheel", "select"}
    assert_every_kept_event_is_dead(list(kept.values()), 6)


def test_a_text_element_connected_before_it_joins_the_plot_kills_a_kept_event(qapp):
    plot, _ = shown_plot_with_a_line()
    title = NeoQCP.QCPTextElement(None, "Title")
    kept = []
    title.clicked.connect(kept.append)
    title.doubleClicked.connect(kept.append)
    plot.plotLayout().insertRow(0)
    plot.plotLayout().addElement(0, 0, title)
    plot.replot()
    where = title.outerRect().center()
    QTest.mouseClick(plot, LEFT, NO_MODIFIER, where)
    QTest.mouseDClick(plot, LEFT, NO_MODIFIER, where)
    assert_every_kept_event_is_dead(kept, 2)


# The bindings do not let Python override connectNotify on the three classes with input signals: a Python
# connectNotify is ignored (never called), so one that skips super() cannot hide a slot from the input hook.
_PYTHON_CONNECT_NOTIFY_CALLS = []


class _SilentPlot(NeoQCP.QCustomPlot):
    def connectNotify(self, signal):
        _PYTHON_CONNECT_NOTIFY_CALLS.append(signal)


class _SilentTitle(NeoQCP.QCPTextElement):
    def connectNotify(self, signal):
        _PYTHON_CONNECT_NOTIFY_CALLS.append(signal)


class _SilentRect(NeoQCP.QCPSelectionRect):
    def connectNotify(self, signal):
        _PYTHON_CONNECT_NOTIFY_CALLS.append(signal)


@pytest.fixture
def python_connect_notify_calls():
    _PYTHON_CONNECT_NOTIFY_CALLS.clear()
    yield _PYTHON_CONNECT_NOTIFY_CALLS
    assert _PYTHON_CONNECT_NOTIFY_CALLS == []


def test_a_plot_connectNotify_without_super_still_kills_a_kept_event(qapp, python_connect_notify_calls):
    plot, pixel = shown_plot_with_a_line(_SilentPlot)
    kept = []
    plot.mousePress.connect(kept.append)
    QTest.mousePress(plot, LEFT, NO_MODIFIER, pixel)
    assert_every_kept_event_is_dead(kept, 1)


def test_a_text_element_connectNotify_without_super_still_kills_a_kept_event(qapp, python_connect_notify_calls):
    plot, _ = shown_plot_with_a_line()
    title = _SilentTitle(plot, "Title")
    plot.plotLayout().insertRow(0)
    plot.plotLayout().addElement(0, 0, title)
    plot.replot()
    kept = []
    title.clicked.connect(kept.append)
    QTest.mouseClick(plot, LEFT, NO_MODIFIER, title.outerRect().center())
    assert_every_kept_event_is_dead(kept, 1)


def test_a_selection_rect_connectNotify_without_super_still_kills_a_kept_event(qapp, python_connect_notify_calls):
    plot, pixel = shown_plot_with_a_line()
    plot.setSelectionRect(_SilentRect(plot))
    assert isinstance(plot.selectionRect(), _SilentRect)
    plot.setSelectionRectMode(NeoQCP.QCP.SelectionRectMode.srmZoom)
    kept = []
    plot.selectionRect().started.connect(kept.append)
    start = pixel + QPoint(0, -40)
    QTest.mousePress(plot, LEFT, NO_MODIFIER, start)
    QTest.mouseMove(plot, start + QPoint(30, 20))
    QTest.mouseRelease(plot, LEFT, NO_MODIFIER, start + QPoint(30, 20))
    assert_every_kept_event_is_dead(kept, 1)


def test_a_rect_zoom_override_that_keeps_its_input_event_cannot_read_it_afterwards(qapp, counted_input_hook):
    # The selection rect's steps and the plot's rect-zoom slot are virtuals that take the event too.
    kept = {}

    class Rect(NeoQCP.QCPSelectionRect):
        def startSelection(self, event):
            kept.setdefault("start", event)
            super().startSelection(event)

        def moveSelection(self, event):
            kept.setdefault("move", event)
            super().moveSelection(event)

        def endSelection(self, event):
            kept.setdefault("end", event)
            super().endSelection(event)

    class Plot(NeoQCP.QCustomPlot):
        def processRectZoom(self, rect, event):
            kept.setdefault("zoom", event)
            super().processRectZoom(rect, event)

    plot, pixel = shown_plot_with_a_line(Plot)
    plot.setSelectionRect(Rect(plot))
    plot.setSelectionRectMode(NeoQCP.QCP.SelectionRectMode.srmZoom)
    start = pixel + QPoint(0, -40)
    with counted_input_hook() as hook_calls:
        QTest.mousePress(plot, LEFT, NO_MODIFIER, start)
        QApplication.postEvent(plot, dragged_to(start + QPoint(30, 20)))
        QApplication.processEvents()
        QTest.mouseRelease(plot, LEFT, NO_MODIFIER, start + QPoint(30, 20))
    assert hook_calls == []
    assert set(kept) == {"start", "move", "end", "zoom"}
    assert_every_kept_event_is_dead(list(kept.values()), 4)


def test_selection_and_key_overrides_that_keep_their_input_event_cannot_read_it_afterwards(qapp, counted_input_hook):
    kept = {}

    class Rect(NeoQCP.QCPSelectionRect):
        def keyPressEvent(self, event):
            kept.setdefault("rect key", event)
            super().keyPressEvent(event)

    class Plot(NeoQCP.QCustomPlot):
        def processRectSelection(self, rect, event):
            kept.setdefault("rect selection", event)
            super().processRectSelection(rect, event)

        def processPointSelection(self, event):
            kept.setdefault("point selection", event)
            super().processPointSelection(event)

    plot, pixel = shown_plot_with_a_line(Plot)
    plot.setInteractions(NeoQCP.QCP.Interaction.iSelectPlottables)
    plot.setSelectionRect(Rect(plot))
    start, end = pixel + QPoint(0, -40), pixel + QPoint(30, 20)
    with counted_input_hook() as hook_calls:
        QTest.mouseClick(plot, LEFT, NO_MODIFIER, pixel)
        plot.setSelectionRectMode(NeoQCP.QCP.SelectionRectMode.srmSelect)
        QTest.mousePress(plot, LEFT, NO_MODIFIER, start)
        QApplication.postEvent(plot, dragged_to(end))
        QApplication.processEvents()
        QTest.mouseRelease(plot, LEFT, NO_MODIFIER, end)
        QTest.mousePress(plot, LEFT, NO_MODIFIER, start)
        QApplication.postEvent(plot, dragged_to(end))
        QApplication.processEvents()
        QTest.keyClick(plot, Qt.Key_Escape)                 # an active rect takes the key
        QTest.mouseRelease(plot, LEFT, NO_MODIFIER, end)
    assert hook_calls == []
    assert set(kept) == {"rect key", "rect selection", "point selection"}
    for event in kept.values():
        with pytest.raises(RuntimeError):
            event.type()


# QObject's own event virtuals: a Python override of the plot's event() or eventFilter() that keeps its event.
def test_an_event_override_that_keeps_its_input_event_cannot_read_it_afterwards(qapp):
    kept = []

    class Plot(NeoQCP.QCustomPlot):
        def event(self, event):
            if event.type() in (QEvent.Type.MouseButtonPress, QEvent.Type.KeyPress):
                kept.append(event)
            return super().event(event)

    plot, pixel = shown_plot_with_a_line(Plot)
    QTest.mousePress(plot, LEFT, NO_MODIFIER, pixel)
    QTest.keyClick(plot, Qt.Key_A)
    assert len(kept) >= 2
    for event in kept:
        with pytest.raises(RuntimeError):
            event.type()


def test_an_event_filter_override_that_keeps_its_input_event_cannot_read_it_afterwards(qapp):
    kept = []

    class Plot(NeoQCP.QCustomPlot):
        def eventFilter(self, watched, event):
            if event.type() in (QEvent.Type.MouseButtonPress, QEvent.Type.KeyPress):
                kept.append(event)
            return super().eventFilter(watched, event)

    plot = Plot()
    other = QWidget()
    other.installEventFilter(plot)
    QTest.mousePress(other, LEFT, NO_MODIFIER, QPoint(5, 5))
    QTest.keyClick(other, Qt.Key_A)
    assert len(kept) >= 2
    for event in kept:
        with pytest.raises(RuntimeError):
            event.type()


# An event() override still holds its event after super().event(): a slot connecting the first input slot during
# that event must not make the hook invalidate the override's wrapper while the override runs.
def test_an_event_override_reads_its_event_after_a_slot_connected_during_it(qapp):
    seen = []

    class Plot(NeoQCP.QCustomPlot):
        def event(self, event):
            handled = super().event(event)
            if event.type() == QEvent.Type.MouseButtonRelease:
                seen.append(event.position().toPoint())
            return handled

    plot, pixel = shown_plot_with_a_line(Plot)
    plot.setInteractions(NeoQCP.QCP.Interaction.iSelectPlottables)
    plot.selectionChangedByUser.connect(lambda: plot.mousePress.connect(lambda event: None))
    QTest.mouseClick(plot, LEFT, NO_MODIFIER, pixel)
    assert seen == [pixel]


def test_add_refused_by_a_capability_mismatch_returns_none_and_invalidates(qapp):
    class ImpossiblePlottable(NeoQCP.QCPPlottable):
        def draw(self, context):
            pass

    plot = NeoQCP.QCustomPlot()
    plottable = ImpossiblePlottable(required=NeoQCP.QCP.Capability(0x100))
    with pytest.warns(NeoQCP.MisuseWarning, match="capability"):
        assert plot.add(plottable) is None
    with pytest.raises(RuntimeError):
        plottable.requiredCapabilities()
    plot.replot()


def test_add_to_a_plot_without_default_axes_returns_none_and_invalidates(qapp):
    class PositionedItem(NeoQCP.QCPItem):
        def __init__(self):
            super().__init__()
            self._anchor = self.createPosition("anchor")
            self._anchor.set(NeoQCP.QCP.Data(1.0, 2.0))

        def draw(self, context):
            pass

    class Plottable(NeoQCP.QCPPlottable):
        def draw(self, context):
            pass

    plot = NeoQCP.QCustomPlot()
    plot.axisRect().removeAxis(plot.axisRect().xAxis())

    plottable = Plottable()
    with pytest.warns(NeoQCP.MisuseWarning, match="no bottom or left axis"):
        assert plot.add(plottable) is None
    with pytest.raises(RuntimeError):
        plottable.name()

    item = PositionedItem()
    with pytest.warns(NeoQCP.MisuseWarning, match="no bottom and left axis"):
        assert plot.add(item) is None
    with pytest.raises(RuntimeError):
        item.dataRect()

    plot.replot()
