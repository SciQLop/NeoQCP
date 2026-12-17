"""Python custom coordinate mappings: a QCPCustomMapping subclass maps keys and values
through numpy arrays and drives a QCPTransform.custom()."""

import contextlib
import gc
import sys

import numpy as np
import pytest
from PySide6.QtCore import QPointF

import NeoQCP
from NeoQCP import QCP, QCPTransform


@contextlib.contextmanager
def _unraisable_reports():
    reports = []
    previous = sys.unraisablehook
    sys.unraisablehook = lambda unraisable: reports.append(unraisable.exc_value)
    try:
        yield reports
    finally:
        sys.unraisablehook = previous


class ShearMapping(NeoQCP.QCPCustomMapping):
    def __init__(self):
        super().__init__()
        self.calls = 0

    def map(self, keys, values, out):
        self.calls += 1
        out[:, 0] = keys + 0.5 * values
        out[:, 1] = 2.0 * values

    def inverse(self, pixel):
        y = pixel.y() / 2.0
        x = pixel.x() - 0.25 * pixel.y()
        return QCP.Data(x, y)


def _shear_expected(keys, values):
    keys = np.asarray(keys, dtype=float)
    values = np.asarray(values, dtype=float)
    return np.column_stack((keys + 0.5 * values, 2.0 * values))


def test_transform_custom_maps_keys_and_values_once_from_python():
    mapping = ShearMapping()
    transform = QCPTransform.custom(mapping, 1)
    assert isinstance(transform, QCPTransform)
    assert transform.valid()
    assert transform.kind() == QCPTransform.Kind.Custom

    keys = np.array([0.0, 1.0, 2.0, 3.0, 4.0])
    values = np.array([1.0, 2.0, 3.0, 4.0, 5.0])
    pixels = transform.map(keys, values)
    assert mapping.calls == 1
    assert isinstance(pixels, np.ndarray)
    assert pixels.dtype == np.float64
    assert pixels.shape == (5, 2)
    assert np.allclose(pixels, _shear_expected(keys, values))


def test_inverse_round_trips_through_the_python_mapping():
    mapping = ShearMapping()
    transform = QCPTransform.custom(mapping, 1)
    for x, y in [(0.0, 0.0), (2.5, 4.0), (-3.0, 8.5)]:
        pixel = transform.map(QCP.Data(x, y))
        assert isinstance(pixel, QCP.Pixels)
        assert pixel.x == pytest.approx(x + 0.5 * y)
        assert pixel.y == pytest.approx(2.0 * y)
        data = transform.inverse(QPointF(pixel.x, pixel.y))
        assert isinstance(data, QCP.Data)
        assert data.x == pytest.approx(x)
        assert data.y == pytest.approx(y)


def test_map_point_default_goes_through_the_batch_map_once():
    mapping = ShearMapping()
    transform = QCPTransform.custom(mapping, 1)
    pixel = transform.map(QCP.Data(2.0, 4.0))
    assert mapping.calls == 1
    assert isinstance(pixel, QCP.Pixels)
    assert pixel.x == pytest.approx(4.0)
    assert pixel.y == pytest.approx(8.0)


def test_map_arrays_have_the_documented_shapes_dtypes_and_writeability():
    class WatchingMapping(ShearMapping):
        def __init__(self):
            super().__init__()
            self.seen = None
            self.kept = None

        def map(self, keys, values, out):
            self.seen = {
                "key_dtype": keys.dtype,
                "key_shape": keys.shape,
                "key_writable": keys.flags.writeable,
                "value_dtype": values.dtype,
                "value_shape": values.shape,
                "value_writable": values.flags.writeable,
                "out_dtype": out.dtype,
                "out_shape": out.shape,
                "out_writable": out.flags.writeable,
            }
            self.kept = (keys, values, out)
            super().map(keys, values, out)

    mapping = WatchingMapping()
    transform = QCPTransform.custom(mapping, 1)
    keys = np.array([0.0, 1.0, 2.0])
    values = np.array([1.0, 2.0, 3.0])
    pixels = transform.map(keys, values)
    seen = mapping.seen
    assert seen["key_dtype"] == np.float64 and seen["value_dtype"] == np.float64
    assert seen["out_dtype"] == np.float64
    assert seen["key_shape"] == (3,) and seen["value_shape"] == (3,)
    assert seen["out_shape"] == (3, 2)
    assert seen["key_writable"] is False
    assert seen["value_writable"] is False
    assert seen["out_writable"] is True
    assert np.allclose(pixels, _shear_expected(keys, values))


def test_raising_map_reports_once_and_leaves_nan_output():
    class RaisingMapping(ShearMapping):
        def map(self, keys, values, out):
            raise RuntimeError("map boom")

    mapping = RaisingMapping()
    transform = QCPTransform.custom(mapping, 1)
    keys = np.array([1.0, 2.0, 3.0])
    values = np.array([4.0, 5.0, 6.0])
    with _unraisable_reports() as reports:
        pixels = transform.map(keys, values)
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert "map boom" in str(reports[0])
    assert pixels.shape == (3, 2)
    assert np.all(np.isnan(pixels))


def test_rebinding_out_or_returning_an_array_does_not_escape_the_call():
    class RebindingMapping(ShearMapping):
        def map(self, keys, values, out):
            self.calls += 1
            out = np.zeros_like(out)
            out[:] = 99.0
            return np.full_like(out, 99.0)

    mapping = RebindingMapping()
    transform = QCPTransform.custom(mapping, 1)
    with _unraisable_reports() as reports:
        pixels = transform.map(np.array([1.0, 2.0]), np.array([3.0, 4.0]))
    assert not reports
    assert mapping.calls == 1
    assert np.all(np.isnan(pixels))


def test_mismatched_shape_write_reports_once_and_leaves_nan_output():
    class MismatchMapping(ShearMapping):
        def map(self, keys, values, out):
            out[:] = np.zeros((out.shape[0] + 1, out.shape[1]))

    transform = QCPTransform.custom(MismatchMapping(), 1)
    with _unraisable_reports() as reports:
        pixels = transform.map(np.array([1.0, 2.0]), np.array([3.0, 4.0]))
    assert len(reports) == 1
    assert isinstance(reports[0], ValueError)
    assert np.all(np.isnan(pixels))


def test_read_only_out_reports_once_and_leaves_nan_output():
    class ReadOnlyOutMapping(ShearMapping):
        def map(self, keys, values, out):
            out.setflags(write=False)

    transform = QCPTransform.custom(ReadOnlyOutMapping(), 1)
    with _unraisable_reports() as reports:
        pixels = transform.map(np.array([1.0, 2.0]), np.array([3.0, 4.0]))
    assert len(reports) == 1
    assert np.all(np.isnan(pixels))


def test_resized_out_reports_once_and_leaves_nan_output():
    class ResizedOutMapping(ShearMapping):
        def map(self, keys, values, out):
            out.resize((out.shape[0] + 1, 2), refcheck=False)

    transform = QCPTransform.custom(ResizedOutMapping(), 1)
    with _unraisable_reports() as reports:
        pixels = transform.map(np.array([1.0, 2.0]), np.array([3.0, 4.0]))
    assert len(reports) == 1
    assert np.all(np.isnan(pixels))


def test_unwritten_rows_stay_nan():
    class PartialMapping(ShearMapping):
        def map(self, keys, values, out):
            self.calls += 1
            out[0, 0] = 7.0
            out[0, 1] = 8.0

    mapping = PartialMapping()
    transform = QCPTransform.custom(mapping, 1)
    pixels = transform.map(np.array([1.0, 2.0, 3.0]), np.array([4.0, 5.0, 6.0]))
    assert np.allclose(pixels[0], [7.0, 8.0])
    assert np.all(np.isnan(pixels[1:]))


def test_kept_input_and_output_views_stay_safe_after_the_call():
    class KeepingMapping(ShearMapping):
        def __init__(self):
            super().__init__()
            self.kept_keys = None
            self.kept_values = None
            self.kept_out = None

        def map(self, keys, values, out):
            super().map(keys, values, out)
            self.kept_keys = keys
            self.kept_values = values
            self.kept_out = out

    mapping = KeepingMapping()
    transform = QCPTransform.custom(mapping, 1)
    keys = np.array([1.0, 2.0])
    values = np.array([3.0, 4.0])
    expected = _shear_expected(keys, values)
    pixels = transform.map(keys, values)
    kept_keys, kept_values, kept_out = mapping.kept_keys, mapping.kept_values, mapping.kept_out
    assert np.allclose(pixels, expected)
    with pytest.raises(ValueError):
        kept_keys[0] = 100.0
    with pytest.raises(ValueError):
        kept_values[0] = 100.0
    assert np.allclose(kept_keys, keys)
    assert np.allclose(kept_values, values)
    assert np.allclose(kept_out, expected)

    kept_out[:] = -1.0
    assert np.all(kept_out == -1.0)
    assert np.allclose(transform.map(keys, values), expected)

    del transform
    gc.collect()
    assert np.allclose(kept_keys, keys)
    assert np.allclose(kept_values, values)
    assert np.all(kept_out == -1.0)


def test_transform_keeps_working_after_the_python_mapping_is_deleted():
    mapping = ShearMapping()
    transform = QCPTransform.custom(mapping, 1)
    del mapping
    gc.collect()
    keys = np.array([0.0, 1.0])
    values = np.array([2.0, 4.0])
    assert np.allclose(transform.map(keys, values), _shear_expected(keys, values))
    data = transform.inverse(QPointF(4.0, 4.0))
    assert data.x == pytest.approx(3.0)
    assert data.y == pytest.approx(2.0)


def test_same_mapping_can_be_shared_by_two_transforms():
    mapping = ShearMapping()
    first = QCPTransform.custom(mapping, 1)
    second = QCPTransform.custom(mapping, 1)
    assert first == second
    keys = np.array([1.0, 2.0])
    values = np.array([3.0, 4.0])
    expected = _shear_expected(keys, values)
    assert np.allclose(first.map(keys, values), expected)
    assert np.allclose(second.map(keys, values), expected)
    assert mapping.calls == 2


def test_raising_inverse_reports_once_and_returns_nan_data():
    class RaisingInverse(ShearMapping):
        def inverse(self, pixel):
            raise ValueError("inverse boom")

    transform = QCPTransform.custom(RaisingInverse(), 1)
    with _unraisable_reports() as reports:
        data = transform.inverse(QPointF(1.0, 2.0))
    assert len(reports) == 1
    assert isinstance(reports[0], ValueError)
    assert isinstance(data, QCP.Data)
    assert np.isnan(data.x) and np.isnan(data.y)


class ShiftingMapping(ShearMapping):
    def __init__(self, dx, dy):
        super().__init__()
        self.dx = dx
        self.dy = dy

    def equivalentTo(self, other):
        if not isinstance(other, ShiftingMapping):
            return (False, QPointF(0.0, 0.0))
        return (True, QPointF(self.dx - other.dx, self.dy - other.dy))


def test_equivalent_to_returns_a_tuple_used_by_is_translation_of():
    first_mapping = ShiftingMapping(2.0, 3.0)
    second_mapping = ShiftingMapping(7.0, 1.0)
    first = QCPTransform.custom(first_mapping, 1)
    second = QCPTransform.custom(second_mapping, 1)
    translated, delta = first.isTranslationOf(second)
    assert translated is True
    assert isinstance(delta, QPointF)
    assert delta.x() == pytest.approx(-5.0)
    assert delta.y() == pytest.approx(2.0)
    direct = first_mapping.equivalentTo(second_mapping)
    assert direct[0] is True
    assert direct[1].x() == pytest.approx(-5.0)
    assert direct[1].y() == pytest.approx(2.0)


def test_raising_equivalent_to_reports_once_and_is_not_a_translation():
    class RaisingEquivalent(ShearMapping):
        def equivalentTo(self, other):
            raise RuntimeError("equivalent boom")

    first = QCPTransform.custom(RaisingEquivalent(), 1)
    second = QCPTransform.custom(ShearMapping(), 2)
    with _unraisable_reports() as reports:
        translated, delta = first.isTranslationOf(second)
    assert len(reports) == 1
    assert isinstance(reports[0], RuntimeError)
    assert translated is False
    assert delta == QPointF(0.0, 0.0)


def test_default_equivalent_to_says_not_a_translation():
    first = QCPTransform.custom(ShearMapping(), 1)
    second = QCPTransform.custom(ShearMapping(), 2)
    translated, delta = first.isTranslationOf(second)
    assert translated is False
    assert delta == QPointF(0.0, 0.0)


def test_false_equivalent_to_leaves_delta_untouched():
    class NotTranslated(ShearMapping):
        def equivalentTo(self, other):
            return (False, QPointF(9.0, -9.0))

    first = QCPTransform.custom(NotTranslated(), 1)
    second = QCPTransform.custom(ShearMapping(), 1)
    translated, delta = first.isTranslationOf(second)
    assert translated is False
    assert delta == QPointF(0.0, 0.0)


def test_custom_refuses_a_non_mapping_and_none():
    with pytest.raises(TypeError):
        QCPTransform.custom(None, 1)
    with pytest.raises(TypeError):
        QCPTransform.custom(object(), 1)


def test_custom_refuses_a_mapping_without_init():
    class MissingInit(NeoQCP.QCPCustomMapping):
        def __init__(self):
            pass

    mapping = MissingInit()
    with pytest.raises(RuntimeError):
        QCPTransform.custom(mapping, 0)


def test_default_interleaved_map_calls_the_batch_override():
    mapping = ShearMapping()
    data = np.array([[1.0, 2.0], [3.0, 4.0]])
    out = np.full((2, 2), np.nan)
    NeoQCP.QCPCustomMapping.map(mapping, data, out)
    assert mapping.calls == 1
    assert np.allclose(out, _shear_expected(data[:, 0], data[:, 1]))


def test_direct_base_interleaved_map_with_a_bad_out_raises_in_the_caller():
    mapping = ShearMapping()
    data = np.array([[1.0, 2.0], [3.0, 4.0]])
    out = np.zeros((2, 2))
    out.setflags(write=False)
    with pytest.raises((TypeError, BufferError, RuntimeError, ValueError)):
        NeoQCP.QCPCustomMapping.map(mapping, data, out)
    assert mapping.calls == 1

    wrong_shape = np.zeros((2, 3))
    with pytest.raises(TypeError, match=r"expected an \(n, 2\) float64 array"):
        NeoQCP.QCPCustomMapping.map(mapping, data, wrong_shape)
    assert mapping.calls == 1
