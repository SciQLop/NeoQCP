"""A Python subclass of QCPPlottable, QCPLine or QCPColorMapped can still pass `required`, the capability set
it declares. Left out (or None) it keeps the C++ default."""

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


@pytest.mark.parametrize("name", BASES)
def test_required_left_out_or_none_is_the_cpp_default(qapp, name):
    left_out = make(BASES[name]).requiredCapabilities()
    assert make(BASES[name], required=None).requiredCapabilities() == left_out
    assert left_out & QCP.Capability.capRectangular


def test_a_wrong_required_is_a_type_error(qapp):
    with pytest.raises(TypeError):
        make(NeoQCP.QCPPlottable, required="x")
