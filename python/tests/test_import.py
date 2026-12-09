"""Task 1: the package skeleton imports, and a plot exists."""

import os
import re
import subprocess
import sys

import pytest
import NeoQCP
from PySide6.QtGui import QImage
from PySide6.QtWidgets import QWidget


def test_import_without_pyside_first():
    # a fresh interpreter: NeoQCP must import PySide6 itself
    r = subprocess.run([sys.executable, "-c", "import NeoQCP; print(NeoQCP.QCustomPlot)"],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr


def test_import_prints_no_unrecognized_signature():
    # shiboken reports "UNRECOGNIZED" on stderr when it cannot resolve a type named in a signature
    r = subprocess.run([sys.executable, "-W", "error", "-c", "import NeoQCP"], capture_output=True, text=True)
    assert (r.returncode, "UNRECOGNIZED" in r.stderr) == (0, False), r.stderr[-2000:]


# The named leftovers: type names shiboken prints but the signature parser cannot resolve. The reasons are in
# docs/plans/neoqcp-3/python-step2-coverage.md ("Signature residue"). The check is exact: a name that stops
# appearing must leave this set too.
UNRESOLVED_LEFTOVERS = {
    # the QCPHandle<QCPAxis> lists of setRangeDragAxes, setRangeZoomAxes, zoom and refuseRangeAxes
    "QCPHandle", "QCPHandle[NeoQCPBindings.QCPAxis]",
    # Q_PROPERTY types of constructor keyword arguments: shiboken prints the property's C++ type bare
    "QCPRange", "QCPScale", "QCPScatterStyle", "QCPLineEnding", "QCPLayer", "QCPColorGradient", "QCPTheme",
    "QCPTextStyle", "QCPSelectionRect", "QCPPlottable", "QCPGraph", "QCPDataSelection", "QCPConnector",
    "QCPColorScale", "QCPBarsGroup", "QCPAxisRect", "QCPAxis", "QCP.PixelLength",
    # default expressions with the '|' operator: the parser cannot evaluate them, whatever the spelling
    "QCP.capRectangular | QCP.capStraightKey | QCP.capColourScale", "QCP.capRectangular | QCP.capStraightKey",
    "QCP.MarginSides(QCP.msLeft|QCP.msRight)",
    # the pen default: its C++ spelling QPen(Qt::NoPen) cannot be a Python-evaluable docstring text
    "QPen(Qt.NoPen)",
}


def test_every_signature_resolves_without_warnings():
    script = (
        "import inspect, NeoQCP\n"
        "for item in vars(NeoQCP.NeoQCPBindings).values():\n"
        "    for name in dir(item):\n"
        "        try:\n"
        "            inspect.signature(getattr(item, name))\n"
        "        except (TypeError, ValueError):\n"
        "            pass\n"
    )
    r = subprocess.run([sys.executable, "-c", script], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr[-2000:]
    found = re.findall(r"UNRECOGNIZED:\s+'(.*)'", r.stderr)
    # canary: every UNRECOGNIZED line must have been parsed, or the check below could pass on an empty list
    assert r.stderr.count("UNRECOGNIZED") == len(found), r.stderr[-2000:]
    assert set(found) == UNRESOLVED_LEFTOVERS, (sorted(set(found) - UNRESOLVED_LEFTOVERS),
                                                sorted(UNRESOLVED_LEFTOVERS - set(found)))


@pytest.mark.parametrize("name", ["QCustomPlot", "QCPAxisRect", "QCPAxis", "QCPGraph", "QCP"])
def test_public_names_are_exported(name):
    assert hasattr(NeoQCP, name)


def test_a_plot_is_a_widget(qapp):
    plot = NeoQCP.QCustomPlot()
    assert isinstance(plot, QWidget)


def test_a_plot_saves_a_picture(qapp, tmp_path):
    plot = NeoQCP.QCustomPlot()
    plot.resize(320, 240)
    path = tmp_path / "plot.png"
    plot.savePng(str(path))          # the C++ return value, if any, is not asserted here
    assert path.stat().st_size > 0


def test_saved_png_is_not_blank(qapp, tmp_path):
    plot = NeoQCP.QCustomPlot()
    plot.resize(200, 150)
    plot.axisRect().line([0, 1, 2], [0, 1, 0])
    path = tmp_path / "p.png"
    assert plot.savePng(str(path), 200, 150)
    image = QImage(str(path))
    assert len({image.pixel(x, y) for x in range(0, 200, 7) for y in range(0, 150, 7)}) > 2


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


def test_package_path_to_the_bindings_is_the_same_module():
    # importing the extension through its package name must reuse the module already loaded, not load it again
    script = (
        "import sys, NeoQCP\n"
        "from NeoQCP.NeoQCPBindings import QCustomPlot\n"
        "assert QCustomPlot is NeoQCP.QCustomPlot\n"
        "assert sys.modules['NeoQCP.NeoQCPBindings'] is sys.modules['NeoQCPBindings']\n"
        "print('ok')\n"
    )
    r = subprocess.run([sys.executable, "-c", script], capture_output=True, text=True)
    assert (r.returncode, r.stdout.strip()) == (0, "ok"), r.stderr[-2000:]
