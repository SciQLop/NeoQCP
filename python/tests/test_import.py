"""Task 1: the package skeleton imports, and a plot exists."""

import subprocess
import sys

import NeoQCP
from PySide6.QtWidgets import QWidget


def test_import_without_pyside_first():
    # a fresh interpreter: NeoQCP must import PySide6 itself
    r = subprocess.run([sys.executable, "-c", "import NeoQCP; print(NeoQCP.QCustomPlot)"],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr


def test_a_plot_is_a_widget(qapp):
    plot = NeoQCP.QCustomPlot()
    assert isinstance(plot, QWidget)


def test_a_plot_saves_a_picture(qapp, tmp_path):
    plot = NeoQCP.QCustomPlot()
    plot.resize(320, 240)
    path = tmp_path / "plot.png"
    plot.savePng(str(path))          # the C++ return value, if any, is not asserted here
    assert path.stat().st_size > 0
