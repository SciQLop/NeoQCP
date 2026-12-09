"""QCPRange, and the axis range setters that take it or its two bounds."""

import NeoQCP


def test_qcp_range_has_lower_and_upper():
    r = NeoQCP.QCPRange(2.0, 7.0)
    assert (r.lower, r.upper) == (2.0, 7.0)


def test_set_range_takes_two_bounds(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    axis.setRange(1.0, 3.0)
    assert (axis.range().lower, axis.range().upper) == (1.0, 3.0)


def test_set_range_takes_a_qcp_range(qapp):
    axis = NeoQCP.QCustomPlot().axisRect().xAxis()
    axis.setRange(NeoQCP.QCPRange(4.0, 5.0))
    assert (axis.range().lower, axis.range().upper) == (4.0, 5.0)


def test_line_width_none_is_the_default(qapp):
    rect = NeoQCP.QCustomPlot().axisRect()
    assert isinstance(rect.line([0.0, 1.0], [1.0, 2.0], width=None), NeoQCP.QCPGraph)
    assert isinstance(rect.line([0.0, 1.0], [1.0, 2.0], width=2), NeoQCP.QCPGraph)


def test_line_width_must_be_a_number(qapp):
    import pytest
    rect = NeoQCP.QCustomPlot().axisRect()
    with pytest.raises(TypeError):
        rect.line([0.0], [1.0], width="thick")


def test_scale_factory_defaults_match_the_cpp_constants():
    # the typesystem spells the defaults as literals; glue.h static_asserts they equal QCPScale::kDefault*
    assert NeoQCP.QCPScale.symlog() == NeoQCP.QCPScale.symlog(2.0, 10.0, 1.0)
    assert NeoQCP.QCPScale.log() == NeoQCP.QCPScale.log(10.0)
