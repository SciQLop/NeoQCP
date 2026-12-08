"""Compares a Python twin's picture with its C++ example's picture."""

import os
import subprocess
from pathlib import Path

import numpy as np
from PySide6.QtGui import QImage

# The rule of tests/auto/reference-image.h (Tolerance, default {20, 32}): at most 20 pixels may differ
# by more than 32 in any channel. Its outer row and column are not compared either.
MAX_PIXELS = 20
MAX_CHANNEL = 32
RGBA = QImage.Format.Format_RGBA8888


def cpp_build_dir() -> Path:
    try:
        return Path(os.environ["NEOQCP_CPP_BUILD"])
    except KeyError:
        raise RuntimeError("NEOQCP_CPP_BUILD must name the C++ build dir, with the examples built") from None


def cpp_picture(target: str, tmp_path: Path) -> QImage:
    exe = cpp_build_dir() / "examples" / "user-code" / f"user-code-{target}"
    out = tmp_path / f"cpp-{target}.png"
    subprocess.run([str(exe), "--png", str(out)], check=True, timeout=60)
    return QImage(str(out))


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
    diff = pixels(a).copy()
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
