"""Vector fields: arrows (u, v) at (x, y) with a pixel scale and optional colour by length."""

import numpy as np
import pytest

import NeoQCP
from NeoQCP import QCPColorGradient, QCPVectorField, QCPVectorFieldData, QCustomPlot


@pytest.fixture
def rect(qapp):
    plot = QCustomPlot()
    return plot.axisRect()


def test_quiver_shortcut_takes_arrays(rect):
    x = np.array([0.0, 1.0])
    y = np.array([0.0, 1.0])
    u = np.array([1.0, 0.0])
    v = np.array([0.0, 1.0])
    field = rect.quiver(x, y, u, v, unitsPerPixel=0.1,
                        pivot=QCPVectorField.Pivot.Middle, colorByLength=True, name="wind")
    assert isinstance(field, QCPVectorField)
    assert field.dataCount() == 2
    assert isinstance(field.at(0), QCPVectorFieldData)
    assert field.at(1).v == 1.0
    assert field.unitsPerPixel() == 0.1
    assert field.pivot() == QCPVectorField.Pivot.Middle
    assert field.colorByLength() is True
    assert field.name() == "wind"


def test_quiver_key_arrow(rect):
    field = rect.quiver([0.0], [0.0], [1.0], [1.0], name="wind")
    field.setKeyArrow(5.0, "5 m/s")
    assert field.keyArrowLength() == 5.0
    assert field.keyArrowText() == "5 m/s"
    assert field.name() == "wind"
    assert field.legendText() == "5 m/s"
    assert field.unitsPerPixel() is None


def test_vector_field_data_calls_and_feed(rect, qapp):
    field = QCPVectorField()
    field.setData([0.0, 1.0], [0.0, 1.0], [1.0, 0.0], [0.0, 1.0])
    assert field.dataCount() == 2
    field.addData([2.0], [2.0], [1.0], [1.0])
    assert field.dataCount() == 3
    field.removeDataBefore(1.0)
    assert field.dataCount() == 2
    feed = field.feed()
    feed.setData([0.0], [0.0], [1.0], [2.0])
    for _ in range(20):
        qapp.processEvents()
    assert field.dataCount() == 1
    assert field.at(0).v == 2.0


def test_vector_field_bad_lengths_raise(rect):
    with pytest.raises(ValueError):
        rect.quiver([0.0, 1.0], [0.0], [1.0, 1.0], [1.0, 1.0])


def test_quiver_takes_a_gradient(rect):
    field = rect.quiver([0, 1], [0, 1], [1, 1], [0, 1], colorByLength=True, gradient=QCPColorGradient.gpViridis)
    assert field.gradient() == QCPColorGradient(QCPColorGradient.gpViridis)
