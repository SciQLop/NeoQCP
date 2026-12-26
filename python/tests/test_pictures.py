"""A twin's picture is compared with its C++ program's picture, with the reference-image tolerance."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
from NeoQCP import QCP
import importlib
import os
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
import pytest
from PySide6.QtGui import QColor, QImage, QPen

import pictures
import shared_x

TWINS = ["shared-x", "symlog", "fill-between", "spectrogram", "inset-zoom", "annotations",
         "brick-breaker", "asteroids", "lollipop", "callout"]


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
    assert plot.savePng(str(py), QCPExportOptions(size=QSize(plot.width(), plot.height())))
    pictures.assert_same_picture(QImage(str(py)), pictures.cpp_picture(target, tmp_path), tmp_path)


@pytest.mark.skipif(sys.platform != "linux", reason="fonts differ; the twins still run elsewhere")
def test_the_shear_doc_twin_draws_the_cpp_picture(qapp, tmp_path):
    pictures.require_cpp_build()
    twin = importlib.import_module("systems_shear")
    plot = twin.make()
    plot.replot()
    py = tmp_path / "py.png"
    assert plot.savePng(str(py), QCPExportOptions(size=QSize(plot.width(), plot.height()), scale=2.0))
    pictures.assert_same_picture(QImage(str(py)), pictures.doc_picture("systems_shear", tmp_path), tmp_path)


def test_unset_build_dir_skips(monkeypatch):
    monkeypatch.delenv("NEOQCP_CPP_BUILD", raising=False)
    with pytest.raises(pytest.skip.Exception, match="NEOQCP_CPP_BUILD is unset"):
        pictures.require_cpp_build()


def test_missing_cpp_example_names_the_target(monkeypatch, tmp_path):
    monkeypatch.setenv("NEOQCP_CPP_BUILD", str(tmp_path))
    with pytest.raises(FileNotFoundError, match="user-code-bogus"):
        pictures.cpp_picture("bogus", tmp_path)


def test_the_cpp_example_with_a_bare_png_refuses_and_exits_2():
    build = pictures.require_cpp_build()
    exe = build / "examples" / "user-code" / "user-code-shared-x"
    run = subprocess.run([str(exe), "--png"], capture_output=True, text=True, timeout=30)
    assert run.returncode == 2, run.stderr
    assert "--png needs a file" in run.stderr


fake_example_is_a_shell_script = pytest.mark.skipif(
    sys.platform == "win32",
    reason="the fake example is a shell script, and the C++ pictures run on Linux CI only")


def _fake_program(exe: Path, body: str) -> None:
    exe.parent.mkdir(parents=True, exist_ok=True)
    exe.write_text(f"#!/bin/sh\n{body}\n")
    exe.chmod(0o755)


def _fake_example(build_dir: Path, target: str, body: str) -> None:
    _fake_program(build_dir / "examples" / "user-code" / f"user-code-{target}", body)


@fake_example_is_a_shell_script
def test_a_cpp_example_that_exits_nonzero_reports_its_code(monkeypatch, tmp_path):
    monkeypatch.setenv("NEOQCP_CPP_BUILD", str(tmp_path))
    _fake_example(tmp_path, "fails", "exit 3")
    with pytest.raises(AssertionError, match="exited 3"):
        pictures.cpp_picture("fails", tmp_path)


@fake_example_is_a_shell_script
def test_a_hanging_cpp_example_reports_decoded_output(monkeypatch, tmp_path):
    monkeypatch.setenv("NEOQCP_CPP_BUILD", str(tmp_path))
    monkeypatch.setattr(pictures, "TIMEOUT_S", 1)
    _fake_example(tmp_path, "hangs", "echo still-hanging 1>&2; sleep 30")
    with pytest.raises(AssertionError, match="timed out after 1 s") as excinfo:
        pictures.cpp_picture("hangs", tmp_path)
    assert "still-hanging" in str(excinfo.value)
    assert "b'still-hanging" not in str(excinfo.value)


@fake_example_is_a_shell_script
def test_a_cpp_example_that_writes_no_picture_is_reported(monkeypatch, tmp_path):
    monkeypatch.setenv("NEOQCP_CPP_BUILD", str(tmp_path))
    _fake_example(tmp_path, "silent", "exit 0")
    with pytest.raises(AssertionError, match="could not read the C\\+\\+ picture"):
        pictures.cpp_picture("silent", tmp_path)


def test_a_missing_doc_shots_program_names_the_build(monkeypatch, tmp_path):
    monkeypatch.setenv("NEOQCP_CPP_BUILD", str(tmp_path))
    with pytest.raises(FileNotFoundError, match="no doc-shots program"):
        pictures.doc_picture("systems_shear", tmp_path)


@fake_example_is_a_shell_script
def test_a_doc_shots_that_exits_nonzero_reports_its_code(monkeypatch, tmp_path):
    monkeypatch.setenv("NEOQCP_CPP_BUILD", str(tmp_path))
    _fake_program(tmp_path / "docs" / "snippets" / "doc-shots", "exit 3")
    with pytest.raises(AssertionError, match="exited 3"):
        pictures.doc_picture("systems_shear", tmp_path)


def test_shared_x_main_saves_a_png(tmp_path):
    png = tmp_path / "twin.png"
    env = {**os.environ, "QT_QPA_PLATFORM": "offscreen"}
    run = subprocess.run([sys.executable, shared_x.__file__, "--png", str(png)], env=env,
                         capture_output=True, text=True, timeout=30)
    assert run.returncode == 0, run.stderr
    assert png.stat().st_size > 0


@pytest.mark.parametrize("target", TWINS + ["systems_shear"])
def test_a_twin_with_a_bare_png_refuses_and_exits_2(target):
    module = importlib.import_module(target.replace("-", "_"))
    env = {**os.environ, "QT_QPA_PLATFORM": "offscreen"}
    run = subprocess.run([sys.executable, module.__file__, "--png"], env=env,
                         capture_output=True, text=True, timeout=30)
    assert run.returncode == 2, run.stderr
    assert "--png needs a file" in run.stderr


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


def test_the_shear_mapping_clamps_to_the_shortest_input(qapp):
    import NeoQCP
    import systems_shear

    plot = NeoQCP.QCustomPlot()
    plot.resize(640, 480)
    plot.replot()
    rect = plot.axisRect()
    rect.xAxis().setRange(0.0, 10.0)
    rect.yAxis().setRange(-1.0, 1.0)
    mapping = systems_shear.ShearMapping(rect.xAxis(), rect.yAxis(), 0.5, rect.rect().bottom())
    keys = np.array([0.0, 1.0, 2.0, 3.0])
    values = np.array([0.0, 1.0])
    out = np.full((4, 2), np.nan)
    mapping.map(keys, values, out)
    assert np.isfinite(out[:2]).all()
    assert np.isnan(out[2:]).all()


def test_the_shear_twin_maps_100k_points_a_few_times_per_cycle(qapp, monkeypatch):
    import NeoQCP
    import systems_shear

    calls = 0
    original = systems_shear.ShearMapping.map

    def counted(self, keys, values, out):
        nonlocal calls
        calls += 1
        original(self, keys, values, out)

    monkeypatch.setattr(systems_shear.ShearMapping, "map", counted)
    plot = NeoQCP.QCustomPlot()
    plot.resize(640, 480)
    plot.plotLayout().clear()
    rect = systems_shear.ShearRect(plot)
    plot.plotLayout().addElement(0, 0, rect)
    rect.xAxis().setRange(0, 10)
    rect.yAxis().setRange(-1.2, 1.2)
    keys = np.linspace(0.0, 10.0, 100_000)
    rect.line(keys, np.sin(keys), pen=QPen(QColor(31, 119, 180), 1))
    plot.replot()

    # The 5 s bound is a coarse guard; the per-cycle map-call count is the real check.
    # No sanitizer job runs this test today (the picture job is a release/optimized build with no
    # sanitizer environment variable), so the wall-clock bound is not run under a sanitizer.
    per_cycle = []
    start = time.monotonic()
    for i in range(10):
        before = calls
        rect.xAxis().setRange(0.1 * i, 10.0 + 0.1 * i)
        plot.replot()
        per_cycle.append(calls - before)
    elapsed = time.monotonic() - start
    assert all(0 < count <= 4 for count in per_cycle), per_cycle
    assert elapsed < 5.0, elapsed
