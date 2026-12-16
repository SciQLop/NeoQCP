"""QCPPainter and QCPDrawContext are opaque to Python: a member that takes one would reinterpret
whatever object it is given as the C++ type. Each member below must stay absent."""

import pytest

import NeoQCP


@pytest.mark.parametrize("owner, name", [
    ("QCustomPlot", "draw"),
    ("QCustomPlot", "drawBackground"),
    ("QCustomPlot", "toPainter"),
    ("QCPLayer", "draw"),
    ("QCPLayer", "painterSlice"),
    ("QCPLayer", "closePainterSlice"),
    ("QCPLayerable", "applyAntialiasingHint"),
    ("QCPPlottable", "drawLegendIcon"),
    ("QCPScatterStyle", "applyTo"),
    ("QCPScatterStyle", "drawShape"),
])
def test_member_taking_an_opaque_drawing_type_is_absent(owner, name):
    assert not hasattr(getattr(NeoQCP, owner), name)
