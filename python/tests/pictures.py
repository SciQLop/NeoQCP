"""Compares a Python twin's picture with its C++ example's picture."""

import os
import subprocess
from pathlib import Path

import numpy as np
import pytest
from PySide6.QtGui import QImage

# The rule of tests/auto/reference-image.h (Tolerance, default {20, 32}): at most 20 pixels may differ
# by more than 32 in any channel. Its outer row and column are not compared either.
MAX_PIXELS = 20
MAX_CHANNEL = 32
RGBA = QImage.Format.Format_RGBA8888
TIMEOUT_S = 60


def require_cpp_build() -> Path:
    """The C++ build dir from NEOQCP_CPP_BUILD; skips the test when it is unset (no examples built here)."""
    build = os.environ.get("NEOQCP_CPP_BUILD")
    if not build:
        pytest.skip("NEOQCP_CPP_BUILD is unset: no C++ examples to compare with")
    return Path(build)


def _text(output: bytes | str | None) -> str:
    return output.decode() if isinstance(output, bytes) else output or ""


def cpp_picture(target: str, tmp_path: Path) -> QImage:
    exe = require_cpp_build() / "examples" / "user-code" / f"user-code-{target}"
    if not exe.exists():
        raise FileNotFoundError(f"no C++ example {exe}: build examples/user-code")
    out = tmp_path / f"cpp-{target}.png"
    try:
        run = subprocess.run([str(exe), "--png", str(out)], capture_output=True, text=True, timeout=TIMEOUT_S)
    except subprocess.TimeoutExpired as hung:
        # TimeoutExpired carries bytes even with text=True; decode so the message does not print b'...'.
        raise AssertionError(f"{exe} timed out after {TIMEOUT_S} s\nstdout: {_text(hung.stdout)}\nstderr: {_text(hung.stderr)}") from None
    if run.returncode != 0:
        raise AssertionError(f"{exe} exited {run.returncode}\nstdout: {run.stdout}\nstderr: {run.stderr}")
    image = QImage(str(out))
    if image.isNull():
        raise AssertionError(f"could not read the C++ picture {out}")
    return image


def doc_picture(name: str, tmp_path: Path) -> QImage:
    """Runs docs/snippets/doc-shots for one DOC_SNIPPET and reads the 2x picture it writes."""
    exe = require_cpp_build() / "docs" / "snippets" / "doc-shots"
    if not exe.exists():
        raise FileNotFoundError(f"no doc-shots program {exe}: build docs/snippets/doc-shots")
    out_dir = tmp_path / f"doc-{name}"
    out_dir.mkdir()
    try:
        run = subprocess.run([str(exe), str(out_dir), name], capture_output=True, text=True, timeout=TIMEOUT_S)
    except subprocess.TimeoutExpired as hung:
        raise AssertionError(
            f"{exe} timed out after {TIMEOUT_S} s\nstdout: {_text(hung.stdout)}\nstderr: {_text(hung.stderr)}"
        ) from None
    if run.returncode != 0:
        raise AssertionError(f"{exe} exited {run.returncode}\nstdout: {run.stdout}\nstderr: {run.stderr}")
    image_path = out_dir / (name.replace("_", "-") + ".png")
    image = QImage(str(image_path))
    if image.isNull():
        raise AssertionError(f"could not read the doc picture {image_path}")
    return image


def pixels(image: QImage) -> np.ndarray:
    image = image.convertToFormat(RGBA)
    return np.frombuffer(image.constBits(), np.uint8).reshape(image.height(), image.width(), 4).copy()


def differing(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    return np.any(np.abs(a.astype(np.int16) - b.astype(np.int16)) > MAX_CHANNEL, axis=-1)


def _write_failure(a: QImage, b: QImage, out_dir: Path, bad: np.ndarray | None) -> str:
    a.save(str(out_dir / "a.png"))
    b.save(str(out_dir / "b.png"))
    if bad is None:
        return f"{out_dir}/a.png and b.png"
    diff = pixels(a)
    diff[bad] = (255, 0, 0, 255)
    QImage(diff.tobytes(), diff.shape[1], diff.shape[0], diff.shape[1] * 4, RGBA).save(str(out_dir / "diff.png"))
    return f"{out_dir}/a.png, b.png and diff.png"


def assert_same_picture(a: QImage, b: QImage, out_dir: Path) -> None:
    """Raises AssertionError unless a and b match; on failure writes a.png, b.png and diff.png to out_dir."""
    if a.size() != b.size():
        files = _write_failure(a, b, out_dir, None)
        raise AssertionError(f"sizes differ: {a.width()}x{a.height()} and {b.width()}x{b.height()}; {files}")
    bad = differing(pixels(a), pixels(b))[1:-1, 1:-1]
    if np.count_nonzero(bad) > MAX_PIXELS:
        files = _write_failure(a, b, out_dir, np.pad(bad, 1))
        raise AssertionError(f"{np.count_nonzero(bad)} pixels differ (at most {MAX_PIXELS}); {files}")
