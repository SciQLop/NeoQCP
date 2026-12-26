"""Streamlines: lines integrated over a grid field, reused across pan and zoom."""

import numpy as np
import pytest

import NeoQCP
from NeoQCP import QCPStreamlines, QCustomPlot


@pytest.fixture
def rect(qapp):
    plot = QCustomPlot()
    return plot.axisRect()


def vortex(n=12):
    x = np.linspace(-2.0, 2.0, n)
    y = np.linspace(-2.0, 2.0, n)
    px, py = np.meshgrid(x, y, indexing="ij")
    return x, y, -py.ravel(), px.ravel()


def test_streamlines_shortcut_takes_a_grid(rect):
    x, y, u, v = vortex()
    lines = rect.streamlines(x, y, u, v, density=1.0, name="flow")
    assert isinstance(lines, QCPStreamlines)
    assert lines.density() == 1.0
    assert lines.name() == "flow"
    assert lines.lineCount() > 0


def test_streamlines_density_adds_lines(rect):
    x, y, u, v = vortex(8)
    sparse = rect.streamlines(x, y, u, v, density=0.5)
    dense = rect.streamlines(x, y, u, v, density=2.0)
    assert dense.lineCount() > sparse.lineCount()


def test_streamlines_set_data_replaces_the_field(rect):
    x, y, u, v = vortex(8)
    lines = rect.streamlines(x, y, u, v)
    count = lines.lineCount()
    lines.setData(x, y, np.ones_like(u), np.zeros_like(v))
    assert lines.lineCount() > 0
    assert lines.lineCount() != count


def test_streamlines_bad_grid_raises(rect):
    x, y, u, v = vortex(5)
    with pytest.raises(ValueError):
        rect.streamlines(x, y, u[:-1], v)
