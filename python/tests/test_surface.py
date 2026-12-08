import inspect
import json
import re
import subprocess
import sys

import pytest

import NeoQCP

RAW = re.compile(r"Raw$")


def bound_names(cls):
    return {n for n in dir(cls) if not n.startswith("__")}


# Every class the module exports, found from the module itself: a class bound later is covered
# without a list to update.
BOUND_CLASSES = sorted(name for name, obj in vars(NeoQCP).items() if isinstance(obj, type))


@pytest.mark.parametrize("name", BOUND_CLASSES)
def test_no_raw_getters_or_protected_fields(name):
    names = bound_names(getattr(NeoQCP, name))
    assert not {n for n in names if RAW.search(n)}
    assert not {n for n in names if re.match(r"m[A-Z]", n)}


@pytest.mark.parametrize("make", [lambda p: NeoQCP.QCPAxisRect(p), lambda p: NeoQCP.QCPLayer(p, "x"),
                                  lambda p: NeoQCP.QCPAxis(p.axisRect(), NeoQCP.QCPAxis.atLeft),
                                  lambda p: NeoQCP.QCPGraph()])
def test_parts_have_no_python_constructor(qapp, make):
    # shiboken raises NotImplementedError for a class with no constructor, not TypeError
    with pytest.raises((TypeError, NotImplementedError)):
        make(NeoQCP.QCustomPlot())


def test_graph_signature_names_no_unknown_type():
    inspect.signature(NeoQCP.QCPGraph.__init__)   # NameError today (QCPDataSelection)


# Runs in a fresh interpreter under `from __feature__ import true_property`: a Q_PROPERTY WRITE that
# crashes would take the test process with it. Each outcome is the name of the value's type, "ok" for
# a write that returned, or the name of the exception it raised.
TRUE_PROPERTY_PROBE = """
import json
import NeoQCP  # first: it loads the __feature__ support that the next line needs
from __feature__ import true_property
from PySide6.QtWidgets import QApplication

app = QApplication([])
plot = NeoQCP.QCustomPlot()
graph = plot.axisRect().line([1.0, 2.0], [3.0, 4.0])


def read(get):
    try:
        return type(get()).__name__
    except Exception as error:
        return type(error).__name__


def write(set_value):
    try:
        set_value()
        return "ok"
    except Exception as error:
        return type(error).__name__


outcomes = {
    "graph.layer read": read(lambda: graph.layer),
    "graph.layer write": write(lambda: setattr(graph, "layer", plot.layer(0))),
    "plot.theme read": read(lambda: plot.theme),
    "plot.theme write None": write(lambda: setattr(plot, "theme", None)),
    "plot.selectionRect read": read(lambda: plot.selectionRect),
    "plot.selectionRect write None": write(lambda: setattr(plot, "selectionRect", None)),
    "plot.currentLayer read": read(lambda: plot.currentLayer),
    "plot.currentLayer write": write(lambda: setattr(plot, "currentLayer", plot.layer(0))),
}
plot.replot()
print(json.dumps(outcomes))
"""

# The Python-side outcome of each Q_PROPERTY access, as observed. The theme is read-only as a property:
# its setter takes a handle shiboken cannot convert, so writes go through setTheme(). selectionRect reads
# the rubber band; its write setter (setSelectionRectRaw) is private, so writing None is refused.
TRUE_PROPERTY_OUTCOMES = {
    "graph.layer read": "QCPLayer",
    "graph.layer write": "AttributeError",
    "plot.theme read": "QCPTheme",
    "plot.theme write None": "AttributeError",
    "plot.selectionRect read": "QCPSelectionRect",
    "plot.selectionRect write None": "AttributeError",
    "plot.currentLayer read": "QCPLayer",
    "plot.currentLayer write": "AttributeError",
}


def test_true_property_outcomes_never_crash():
    result = subprocess.run([sys.executable, "-c", TRUE_PROPERTY_PROBE],
                            capture_output=True, text=True, timeout=300)
    assert result.returncode == 0, result.stderr
    assert json.loads(result.stdout.splitlines()[-1]) == TRUE_PROPERTY_OUTCOMES
