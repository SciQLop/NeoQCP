"""The theme, the legend and the exports: a theme switch changes what the plot shows, a legend keeps its
rows until they are removed, and each export writes a picture that is not blank."""
from __feature__ import true_property  # the legend and the theme read as Q_PROPERTY attributes

from NeoQCP import QCPExportOptions
from PySide6.QtCore import QSize
from NeoQCP import QCP

import gc
import weakref

import pytest
from PySide6.QtGui import QColor, QImage, QPen

from NeoQCP import QCPBarsGroup, QCPItemLine, QCPSelectionRect, QCPTheme, QCustomPlot


@pytest.fixture
def plot(qapp):
    plot = QCustomPlot()
    axis_rect = plot.axisRect()
    axis_rect.line([0.0, 1.0, 2.0], [0.0, 1.0, 0.5])
    plot.resize(240, 160)
    plot.show()
    plot.replot()
    return plot


def test_plot_theme_is_readable(plot):
    assert isinstance(plot.theme, QCPTheme)


def test_switching_to_the_dark_theme_changes_the_background(plot):
    light_background = plot.themeBackground
    plot.setTheme(QCPTheme.dark(plot))
    assert plot.themeBackground != light_background
    assert plot.themeBackground == QColor(0x1e, 0x1e, 0x1e)


class RedLine(QCPItemLine):
    def __init__(self):
        super().__init__()
        self.pen = QPen(QColor(255, 0, 0))


# Each part, made before and after setTheme(), with the pen that says whether it follows.
FOLLOWING_PENS = {
    "axis": lambda plot: plot.xAxis.basePen,
    "twin axis": lambda plot: plot.axisRect().twinY().basePen,
    "polar axis": lambda plot: plot.polarArea(1, 0).angularAxis().basePen,
    "line": lambda plot: plot.add(QCPItemLine()).pen,
}


@pytest.mark.parametrize("pen_of", FOLLOWING_PENS.values(), ids=FOLLOWING_PENS.keys())
def test_a_part_added_after_the_theme_follows_it(plot, pen_of):
    dark = QCPTheme.dark(plot)
    plot.setTheme(dark)
    assert pen_of(plot).color() == dark.foreground


def test_a_part_there_before_the_theme_follows_it(plot):
    line = plot.add(QCPItemLine())
    dark = QCPTheme.dark(plot)
    plot.setTheme(dark)
    assert line.pen.color() == dark.foreground
    assert plot.xAxis.labelColor == dark.foreground
    assert plot.legend().textColor == dark.foreground


def test_a_colour_set_stays_whatever_the_theme(plot):
    red = QColor(255, 0, 0)  # made here: a Qt value made at import leaves true_property on for the next module
    plot.xAxis.setColor(red)
    plot.yAxis.labelColor = red
    line = plot.add(RedLine())
    for theme in (QCPTheme.dark(plot), None, QCPTheme.dark(plot)):
        plot.setTheme(theme)
        assert plot.xAxis.basePen.color() == red
        assert plot.xAxis.tickLabelColor == red
        assert plot.yAxis.labelColor == red
        assert line.pen.color() == red


def test_writing_none_resets_the_theme_to_the_plots_own(plot):
    light_background = plot.themeBackground
    plot.setTheme(QCPTheme.dark(plot))
    plot.setTheme(None)
    assert plot.themeBackground == light_background


def test_writing_a_non_theme_is_a_type_error(plot):
    with pytest.raises(TypeError):
        plot.setTheme(3)


def test_legend_keeps_the_graph_until_it_is_removed(plot):
    graph = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
    legend = plot.legend()
    assert legend.hasItemWithPlottable(graph)
    graph.removeFromLegend()
    assert not legend.hasItemWithPlottable(graph)
    graph.addToLegend(legend)
    assert legend.hasItemWithPlottable(graph)


def test_legend_visibility_toggles(plot):
    legend = plot.legend()
    legend.visible = False
    assert not legend.visible
    legend.visible = True
    assert legend.visible


@pytest.mark.parametrize("save", ["savePng", "saveJpg", "savePdf", "saveSvg"])
def test_export_writes_a_file(plot, tmp_path, save):
    path = tmp_path / f"plot.{save[4:].lower()}"
    assert getattr(plot, save)(str(path))
    assert path.stat().st_size > 0


@pytest.mark.parametrize("save", ["savePng", "saveJpg"])
def test_raster_export_is_not_blank(plot, tmp_path, save):
    path = tmp_path / f"plot.{save[4:].lower()}"
    assert getattr(plot, save)(str(path))
    assert colours_in(QImage(str(path))) > 1


def test_pdf_starts_with_the_header_and_grows_with_content(plot, tmp_path):
    path = tmp_path / "plot.pdf"
    assert plot.savePdf(str(path))
    assert path.read_bytes()[:4] == b"%PDF"
    empty = QCustomPlot()
    empty_path = tmp_path / "empty.pdf"
    assert empty.savePdf(str(empty_path))
    assert empty_path.stat().st_size < path.stat().st_size


def test_to_pixmap_is_not_blank(plot):
    pixmap = plot.toPixmap(QCPExportOptions(size=QSize(240, 160)))
    assert (pixmap.width(), pixmap.height()) == (240, 160)
    assert colours_in(pixmap.toImage()) > 1


def colours_in(image) -> int:
    """How many colours a sample of the picture holds: a blank picture holds one."""
    return len({image.pixel(x, y) for x in range(0, image.width(), 5) for y in range(0, image.height(), 5)})


# The Q_PROPERTYs that hand over a part have no Python setter (only the methods, which take ownership
# right): theme, selectionRect and the bars group alike. A group made with the plot is the plot's from birth,
# so it outlives its Python name whichever way it was handed over.
def test_parts_go_to_the_plot_only_through_paths_that_keep_them(plot):
    with pytest.raises(AttributeError):
        plot.theme = QCPTheme(plot)
    with pytest.raises(AttributeError):
        plot.selectionRect = QCPSelectionRect(plot)
    bars = plot.axisRect().bar([0.0, 1.0], [1.0, 2.0])
    group = QCPBarsGroup(plot)
    group.spacing = 7
    with pytest.raises(AttributeError):
        bars.barsGroup = group
    bars.setBarsGroup(group)
    group_ref = weakref.ref(group)
    del group
    gc.collect()
    assert group_ref() is not None and group_ref().spacing == 7
    plot.replot()


def test_export_options_and_millisecond_durations(plot):
    options = QCPExportOptions(size=QSize(240, 160), scale=2.0, quality=80, resolution=300,
                              resolutionUnit=QCP.ResolutionUnit.ruDotsPerInch,
                              exportPen=QCP.ExportPen.epNoCosmetic, pdfCreator="app", pdfTitle="title")
    assert options.size == QSize(240, 160)
    assert options.scale == 2.0
    assert options.quality == 80
    assert options.resolution == 300
    assert options.resolutionUnit == QCP.ResolutionUnit.ruDotsPerInch
    assert options.exportPen == QCP.ExportPen.epNoCosmetic
    assert options.pdfCreator == "app"
    assert options.pdfTitle == "title"
    assert plot.dataSwapDebounce == 200
    plot.dataSwapDebounce = 7
    assert plot.dataSwapDebounce == 7
