"""Task 1: the package skeleton imports, and a plot exists."""

import os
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


def test_import_under_pyside_features_after_a_qapplication():
    # SciQLopPlots aborted Python on this exact sequence with PySide 6.12.0 ("failed to create a new feature set").
    script = (
        "import PySide6\n"
        "from __feature__ import true_property, snake_case\n"
        "from PySide6.QtWidgets import QApplication\n"
        "app = QApplication([])\n"
        "import NeoQCP\n"
        "plot = NeoQCP.QCustomPlot()\n"
        "plot.axis_rect().x_axis()\n"  # snake_case: the feature renames the camelCase methods
        "print('ok')\n"
    )
    r = subprocess.run([sys.executable, "-c", script], capture_output=True, text=True,
                       env={**os.environ, "QT_QPA_PLATFORM": "offscreen"}, timeout=120)
    assert (r.returncode, r.stdout.strip()) == (0, "ok"), r.stderr[-2000:]
