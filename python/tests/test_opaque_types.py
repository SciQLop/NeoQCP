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
    ("QCPScatterStyle", "applyTo"),
    ("QCPScatterStyle", "drawShape"),
])
def test_member_taking_an_opaque_drawing_type_is_absent(owner, name):
    assert not hasattr(getattr(NeoQCP, owner), name)


def test_qcppplottable_draw_legend_icon_has_only_the_draw_context_overload():
    from shibokensupport.signature import get_signature

    signatures = get_signature(NeoQCP.QCPPlottable.drawLegendIcon)
    if not isinstance(signatures, list):
        signatures = [signatures]
    assert len(signatures) == 1
    text = str(signatures[0])
    assert "QCPDrawContext" in text
    assert "QCPPainter" not in text
    assert len(list(signatures[0].parameters)) == 2
