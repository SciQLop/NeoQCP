"""spectrogram: a spectrogram over a time series, sharing time (Python twin of main.cpp)."""

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
from NeoQCP import QCP
import sys

import numpy as np
from numpy.lib.stride_tricks import sliding_window_view
from PySide6.QtWidgets import QApplication

from NeoQCP import QCPColorGradient, QCPScale, QCustomPlot


def spectrogram(signal, nfft, rate, overlap):
    """What matplotlib's specgram computes, as main.cpp does: Hann windows of nfft samples, overlap samples
    shared, a one-sided power spectral density per window. The 0 Hz row is left out for the log axis."""
    window = np.hanning(nfft)
    energy = np.sum(window ** 2)
    step = nfft - overlap
    frames = sliding_window_view(signal, nfft)[::step] * window
    time = (np.arange(0, len(signal) - nfft + 1, step) + nfft / 2.0) / rate
    frequency = np.arange(1, nfft // 2 + 1) * rate / nfft
    doubled = np.full(nfft // 2, 2.0)
    doubled[-1] = 1.0
    power = doubled * np.abs(np.fft.rfft(frames)[:, 1:]) ** 2 / (rate * energy)
    return time, frequency, power


def cpp_uniform(seed, count):
    """The numbers std::uniform_real_distribution<double>(0, 1) draws from std::mt19937(seed): two 32-bit
    words per number, the first word the low half, as libstdc++ combines them."""
    words = np.random.RandomState(seed).randint(0, 2**32, size=2 * count, dtype=np.uint32).astype(np.float64)
    return (words[0::2] + words[1::2] * 2.0**32) / 2.0**64


def make() -> QCustomPlot:
    plot = QCustomPlot()
    plot.resize(720, 560)

    dt = 0.0005
    t = np.arange(41000) * dt
    chirp = (t > 10) & (t < 12)
    x = (np.sin(2 * np.pi * 100 * t)
         + np.where(chirp, 2 * np.sin(2 * np.pi * 400 * t), 0.0)
         + 0.01 * cpp_uniform(19680801, len(t)))
    time, frequency, power = spectrogram(x, 1024, 1 / dt, 128)

    plot.setAxisRectGrid(2, 1, shareX=True)
    spectrum = plot.axisRect(0, 0)
    signal = plot.axisRect(1, 0)

    spectrum.colorMap(time, frequency, power, gradient=QCPColorGradient.gpViridis, dataScale=QCPScale.log())
    spectrum.yAxis().setScale(QCPScale.log())
    spectrum.yAxis().setLabel("Frequency (Hz)")
    spectrum.colorScale().setLabel("power (1/Hz)")

    signal.line(t, x)
    signal.xAxis().setLabel("Time (s)")
    signal.yAxis().setLabel("Signal")

    plot.rescaleAxes()
    signal.xAxis().setRange(0, 20)
    return plot


if __name__ == "__main__":
    app = QApplication(sys.argv)
    plot = make()
    if "--png" in sys.argv:
        index = sys.argv.index("--png")
        if index + 1 >= len(sys.argv):
            print("--png needs a file", file=sys.stderr)
            sys.exit(2)
        plot.replot()
        png = sys.argv[index + 1]
        sys.exit(0 if plot.savePng(png, QCPExportOptions(size=QSize(plot.width(), plot.height()))) else 1)
    plot.show()
    app.exec()
