"""A Python subclass of QCPPlottable, QCPLine or QCPColorMapped can still pass `required`, the capability set
it declares. Left out (or None) it keeps the C++ default."""

import re
from pathlib import Path

import pytest

import NeoQCP
from NeoQCP import QCP

BASES = {"QCPPlottable": NeoQCP.QCPPlottable, "QCPLine": NeoQCP.QCPLine, "QCPColorMapped": NeoQCP.QCPColorMapped}


def make(base, **kwargs):
    class Sub(base):
        def draw(self, context):
            pass

    return Sub(**kwargs)


@pytest.mark.parametrize("name", BASES)
def test_required_is_kept_by_a_subclass(qapp, name):
    sub = make(BASES[name], required=QCP.capRectangular)
    assert sub.requiredCapabilities() == QCP.Capability.capRectangular


# An OR that differs from the class's own default, so ignoring the argument cannot pass.
NON_DEFAULT_OR = {
    "QCPPlottable": QCP.capRectangular | QCP.capColourScale,
    "QCPLine": QCP.capRectangular | QCP.capStraightKey,
    "QCPColorMapped": QCP.capRectangular | QCP.capStraightKey,
}


@pytest.mark.parametrize("name", BASES)
def test_required_may_be_an_or_of_capabilities(qapp, name):
    assert make(BASES[name], required=NON_DEFAULT_OR[name]).requiredCapabilities() == NON_DEFAULT_OR[name]


@pytest.mark.parametrize("name", BASES)
def test_required_left_out_equals_none(qapp, name):
    assert make(BASES[name]).requiredCapabilities() == make(BASES[name], required=None).requiredCapabilities()


# The fallbacks live in typesystem.xml, as a copy of the C++ default arguments. Two checks pin the copy: the text
# of each C++ default is compared with the fallback, and a plottable C++ makes with its default (error bars,
# colour map) reports the same capabilities as the Python subclass left alone.
ROOT = Path(__file__).resolve().parents[2]
HEADERS = {
    "QCPPlottable": ("plottable.h", r"QCPPlottable\(QCP::Capabilitiesrequired=([^;]*?)\);"),
    "QCPLine": ("plottable-line.h", r"QCPLine\(QCP::Capabilitiesrequired=([^;]*?)\);"),
    "QCPColorMapped": ("plottable-colormapped.h", r"QCPColorMapped\(booltransparentNan=false,QCP::Capabilitiesrequired=([^;]*?)\);"),
}


def squeezed(text):
    return re.sub(r"\s+", "", text)


def cpp_default(name):
    header, pattern = HEADERS[name]
    return re.search(pattern, squeezed((ROOT / "src" / "plottables" / header).read_text())).group(1)


def typesystem_fallbacks():
    text = squeezed((ROOT / "python" / "NeoQCPBindings" / "typesystem.xml").read_text())
    found = re.findall(r'<modify-functionsignature="(QCP\w+)\([^"]*QCP::Capabilities\)">.*?capabilitiesArgument\(%PYARG_\d,(.*?),%out\)', text)
    return dict(found)


@pytest.mark.parametrize("name", BASES)
def test_the_fallback_is_the_text_of_the_cpp_default_argument(name):
    assert typesystem_fallbacks()[name] == cpp_default(name)


def test_the_fallback_is_what_cpp_makes_with_its_default(qapp):
    plot = NeoQCP.QCustomPlot()
    rect = plot.axisRect()
    graph = rect.line([0.0, 1.0], [0.0, 1.0])
    error_bars = NeoQCP.QCPErrorBars.attachTo(graph)
    color_map = rect.colorMap([0.0, 1.0], [0.0, 1.0], [1.0, 2.0, 3.0, 4.0])
    assert make(NeoQCP.QCPPlottable).requiredCapabilities() == error_bars.requiredCapabilities()
    assert make(NeoQCP.QCPColorMapped).requiredCapabilities() == color_map.requiredCapabilities()


def test_a_wrong_required_is_a_type_error(qapp):
    with pytest.raises(TypeError):
        make(NeoQCP.QCPPlottable, required="x")
