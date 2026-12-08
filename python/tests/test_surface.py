import inspect
import re

import pytest

from __feature__ import true_property  # noqa: F401  (the feature is per module: test_true_property_* needs it)

import NeoQCP

RAW = re.compile(r"Raw$")


def bound_names(cls):
    return {n for n in dir(cls) if not n.startswith("__")}


@pytest.mark.parametrize("cls", [NeoQCP.QCustomPlot, NeoQCP.QCPAxisRect, NeoQCP.QCPAxis,
                                 NeoQCP.QCPGraph, NeoQCP.QCPLayer])
def test_no_raw_getters_or_protected_fields(cls):
    names = bound_names(cls)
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


def test_true_property_setters_are_public(qapp):
    layer = NeoQCP.QCustomPlot().layer(0)
    layer.visible = False
    assert layer.visible is False
    assert "setLayerRaw" not in dir(layer)
