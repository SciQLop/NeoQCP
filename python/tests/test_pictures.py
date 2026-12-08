"""A twin's picture is compared with its C++ program's picture, with the reference-image tolerance."""

import importlib
import os
import subprocess
import sys

import numpy as np
import pytest
from PySide6.QtGui import QColor, QImage

import pictures
import shared_x

TWINS = ["shared-x", "symlog", "fill-between", "spectrogram", "inset-zoom", "annotations"]          # later tasks append their target


def solid(width: int, height: int, color=(255, 255, 255)) -> QImage:
    image = QImage(width, height, QImage.Format.Format_RGBA8888)
    image.fill(QColor(*color))
    return image


def paint(image: QImage, pixels: int, color=(0, 0, 0)) -> QImage:
    """Paints the first `pixels` interior pixels (not the outer rim) in `color`."""
    for i in range(pixels):
        image.setPixelColor(1 + i % (image.width() - 2), 1 + i // (image.width() - 2), QColor(*color))
    return image


@pytest.mark.skipif(sys.platform != "linux", reason="fonts differ; the twins still run elsewhere")
@pytest.mark.parametrize("target", TWINS)
def test_twin_draws_the_cpp_picture(qapp, tmp_path, target):
    pictures.require_cpp_build()
    twin = importlib.import_module(target.replace("-", "_"))
    plot = twin.make()
    plot.replot()
    py = tmp_path / "py.png"
    assert plot.savePng(str(py), plot.width(), plot.height())
    pictures.assert_same_picture(QImage(str(py)), pictures.cpp_picture(target, tmp_path), tmp_path)


def test_unset_build_dir_skips(monkeypatch):
    monkeypatch.delenv("NEOQCP_CPP_BUILD", raising=False)
    with pytest.raises(pytest.skip.Exception, match="NEOQCP_CPP_BUILD is unset"):
        pictures.require_cpp_build()


def test_missing_cpp_example_names_the_target(monkeypatch, tmp_path):
    monkeypatch.setenv("NEOQCP_CPP_BUILD", str(tmp_path))
    with pytest.raises(FileNotFoundError, match="user-code-bogus"):
        pictures.cpp_picture("bogus", tmp_path)


def test_shared_x_main_saves_a_png(tmp_path):
    png = tmp_path / "twin.png"
    env = {**os.environ, "QT_QPA_PLATFORM": "offscreen"}
    run = subprocess.run([sys.executable, shared_x.__file__, "--png", str(png)], env=env,
                         capture_output=True, text=True, timeout=30)
    assert run.returncode == 0, run.stderr
    assert png.stat().st_size > 0


def test_twenty_pixels_off_by_32_pass(tmp_path):
    pictures.assert_same_picture(paint(solid(30, 30), 20, (32, 255, 255)), solid(30, 30), tmp_path)


def test_twenty_one_pixels_fail(tmp_path):
    with pytest.raises(AssertionError, match="21 pixels differ"):
        pictures.assert_same_picture(paint(solid(30, 30), 21), solid(30, 30), tmp_path)
    assert (tmp_path / "diff.png").exists()


def test_a_channel_off_by_33_counts(tmp_path):
    with pytest.raises(AssertionError, match="21 pixels differ"):
        pictures.assert_same_picture(paint(solid(30, 30), 21, (33, 255, 255)), solid(30, 30), tmp_path)


def test_the_outer_rim_is_not_compared(tmp_path):
    rim = solid(30, 30)
    for i in range(30):
        rim.setPixelColor(i, 0, QColor(0, 0, 0))
        rim.setPixelColor(0, i, QColor(0, 0, 0))
    pictures.assert_same_picture(rim, solid(30, 30), tmp_path)


def test_different_sizes_fail(tmp_path):
    with pytest.raises(AssertionError, match="sizes differ"):
        pictures.assert_same_picture(solid(30, 30), solid(31, 30), tmp_path)
