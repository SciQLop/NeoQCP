"""Every Python program of examples/user-code starts, draws, and reacts to the mouse where that is its point."""

import importlib
from pathlib import Path

import numpy as np
import pytest
from PySide6.QtCore import QPoint, Qt
from PySide6.QtTest import QTest

EXAMPLES = Path(__file__).resolve().parents[2] / "examples" / "user-code"
PROGRAMS = sorted({path.stem for path in EXAMPLES.glob("*/*.py")} - {"streaming"})  # it is in test_twins.py


@pytest.mark.parametrize("name", PROGRAMS)
def test_the_program_draws(qapp, name):
    plot = importlib.import_module(name).make()
    plot.replot()
    assert plot.plottableCount() + plot.itemCount() > 0


def test_a_dragged_peak_refits_the_model(qapp):
    plot = importlib.import_module("peak_fit").make()
    plot.show()
    QTest.qWaitForWindowExposed(plot)
    plot.replot()
    model = plot.plottable(1)
    before = np.array([model.componentValueAt(0, row) for row in range(model.dataCount())])
    x, y = plot.axisRect(0, 0).xAxis(), plot.axisRect(0, 0).yAxis()
    height = round(y.coordToPixel(y.range().center()))
    start, end = (QPoint(round(x.coordToPixel(at)), height) for at in (23.0, 30.0))
    QTest.mousePress(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, start)
    QTest.mouseMove(plot, end)
    QTest.mouseRelease(plot, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, end)
    after = np.array([model.componentValueAt(0, row) for row in range(model.dataCount())])
    assert model.name() == "fit" and np.abs(after - before).max() > 1.0
