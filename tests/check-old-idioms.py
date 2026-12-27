"""Keep the 2.x idioms out of the examples and the snippets, and review labels out of the comments.

The patterns are the calls the 3.0 API replaced. The exceptions are layout-owned elements the migration
keeps on purpose: each one is (file, the exact line, reason), one entry per allowed line, so the list reads
as data and a new occurrence of the same call on another line is still reported.

Run from the repository root: python3 tests/check-old-idioms.py [root]
"""

import re
import sys
from collections import Counter
from pathlib import Path

ROOTS = ("examples", "docs/snippets")
SKIPPED = ("docs/snippets/migrating.cpp",)
SUFFIXES = (".cpp", ".h", ".hpp")

PLOT = r"(?:\bcustomPlot|(?<![\w.])plot\b|ui->customPlot)"

PATTERNS = (
    r"\baddGraph\b",
    r"->graph\(",
    rf"{PLOT}(?:->|\.)addPlottable\(",
    rf"{PLOT}(?:->|\.)addItem\(",
    rf"{PLOT}(?:->|\.)(?:xAxis|yAxis)2?\b",
    r"\bnew (?:QCPAxisRect|QCPColorScale|QCPTextElement|QCPGraph|QCPLegendItem|QCPLayout\w+|QCPItem\w+)\b",
    r"\bsetupFullAxesBox\b",
    # The raw-pointer spellings of take() and takeAt() that 3.0 replaced: an element leaves with its
    # ownership, so the call takes a handle, returns a unique_ptr, and is no longer invokable. A bare
    # `take(name)` is not one of them: that is how a handle is spelled now.
    r"\bdelete\s+[^;]*\btakeAt\(",
    r"QCPLayoutElement\s*\*\s*\w+\s*=\s*[^;]*\btake(?:At)?\(",
    # The getters that hand out part handles or references now: holding their result in a raw
    # pointer variable is the 2.x spelling. A handle chains (`positions()[0].setCoords(...)`) and a
    # renderer is shared.
    r"\bQCP(?:ItemPosition|ItemAnchor|SelectionDecorator|PlottableInterface1D|ColorMapData)\s*\*\s*\w+\s*=",
    r"\bQCP(?:MultiDataSource|DataSource2D|DataSource)\s*\*\s*\w+\s*=\s*[^;]*\bdataSource\(",
    r"\bQCP(?:MultiDataSource|DataSource2D|DataSource)\s*\*\s*\w+\s*=",
    r"\b(?:const\s+)?qcp::algo::Histogram1D\s*\*\s*\w+\s*=\s*[^;]*\bhistogram\(",
    r"\bQCP(?:Latex)?LabelRenderer\s*\*\s*\w+\s*=\s*[^;]*(?:defaultRenderer|instance|labelRenderer)\(",
    r"\bset(?:Label|Default)Renderer\(\s*(?:&|new\b)",
    # A list whose element type has an ops class holds fluent handles: declaring it as a list of
    # plain handles no longer compiles. A plain list of a type without one (allAxes(), elements())
    # stays the 3.0 spelling.
    r"\bQList<QCPHandle<(?:QCPLayerable|QCPPlottable|QCPItem)>>\s+\w+\s*=\s*[^;]*\b(?:plottables|selectedPlottables|items|selectedItems|children|members)\(\)",
    # A part handle has no implicit conversion to its part: a dereference or a pass to a raw setter
    # is the 2.x spelling. The 3.0 spelling goes through get(), which both patterns let by; the
    # dereference is only one at the start of a statement, after `return`, or as an operand, so a
    # product of two values (`k * samples.data()[0]`) stays a product.
    r"(?:^|[=(,]|\breturn)\s*\*\s*[\w.>\-]*\b(?:data|dataSource|histogram|selectionDecorator|interface1D)\(\)(?!\s*\.get\(\))",
    r"\bset(?:Data|DataSource)\(\s*[\w.>\-]*\b(?:data|dataSource)\(\)(?!\s*\.get\(\))",
    # Handing an element to a layout moves it: unique_ptr<Element>(x.get()) wraps a pointer the plot
    # already owns, and the layout may delete it twice. The handle form takes the element over.
    r"\baddElement\((?:[^;()]|\([^;()]*\)){0,80}\bstd::unique_ptr<[^;()]*>\s*\([^;()]*\.get\(\)",
    r"\baddItem\((?:[^;()]|\([^;()]*\)){0,80}\bstd::unique_ptr<[^;()]*>\s*\([^;()]*\.get\(\)",
    # A theme is made for an owner that keeps it: the ownerless spelling (a factory call with no
    # argument, or an explicit nullptr) is the 2.x one, where the theme leaked unless you deleted it.
    r"\bQCPTheme::(?:light|dark)\(\s*(?:nullptr\s*)?\)",
    # The names 3.0 replaced: the old component name, the test suites that lost "Multi", and the
    # scoped enumerators whose enums became enum class.
    r"\bQCPGraphComponent\b",
    r"\bTestMulti(?:Graph|DataSource)\b",
    r"\btest-(?:multigraph|multi-datasource)\b",
    r"\b(?:hpNone|hpEmpty|hpBody|hpLeftEdge|hpRightEdge|hpFill|hpLowerEdge|hpUpperEdge|hpLeft|hpRight|hpTop|hpBottom)\b",
    r"\b(?:emMove|emResize|emChangeLane|emCreate|emDelete)\b",
    r"\b(?:snNone|snEdges|snStep|snTimes)\b",
    r"\b(?:stBars|stWave|skNone|skTime|skCategory)\b",
    r"\b(?:sBars|sStep|plStrip|plLanes|omUniform|omCustom)\b",
    r"\bQCPOverlay::(?:Info|Warning|Error|Compact|FitContent|FullWidget|Top|Bottom|Left|Right)\b",
    r"\bQCPPipelineScheduler::(?:Fast|Heavy)\b",
    r"\bQCPItemCreationState::(?:Idle|Drawing)\b",
    # Pixel distances are QCP::PixelLength: the bare-number setters and the deleted pair overloads are 2.x.
    r"\bset(?:Sub)?TickLength\(", 
    r"\bsetIconSize\(\s*[^,()]+?\s*,",
    r"\bset(?:Minimum|Maximum)Size\(\s*[^,()]+?\s*,\s*[^,()]+?\s*\)",
    r"\bset(?:TickLabelPadding|LabelPadding|Padding|Offset|TickLengthIn|TickLengthOut|SubTickLengthIn|SubTickLengthOut|SelectionTolerance|RowSpacing|ColumnSpacing|IconTextPadding|BarWidth|WhiskerWidth|SymbolGap|StackingGap|CornerRadius|BracketWidth|BracketHeight|TooltipCornerRadius|Length|Size)\(\s*-?\d[\d.]*\s*[,)]",
    r"\bQCPLineEnding\([^;()]*,\s*-?[\d.]+\s*[,)]",
    r"\bQCPScatterStyle\(\s*[^;()]*,\s*-?\d+(?:\.\d+)?\s*\)",
    r"\bsetComponentErrorBars\(\s*[^;{,\)]+\s*,",
    # Step 8: the removed Ms delays, string number formats, scalar fills/rows and export arguments are 2.x.
    r"\b\w*(?:BusyShowDelayMs|BusyHideDelayMs|DataSwapDebounceMs|DataSwapMaxWaitMs)\b",
    r"\bsetNumberFormat\(\s*(?:QStringLiteral\()?\"",
    r"\bsetComponentFill\(\s*[^;{,\n]+,\s*[^;{,\n]+",
    r"(?:->|\.)(?:toPixmap|save(?:Png|Jpg|Bmp|Pdf))\(\s*(?!QCPExportOptions\b)(?!\")\s*-?\d",
    r"\baddData\(\s*\d[\d.]*\s*,\s*\d[\d.]*\s*,\s*\d[\d.]*\s*,\s*\d[\d.]*\s*,",
    # Angles are QCP::Degrees and widths are QCP::Length: the removed enum setters and the rotationDegrees field are 2.x.
    r"\bsetWidthType\(", 
    r"\bsetSpacingType\(", 
    r"\b(?:wtAbsolute|wtAxisRectRatio|wtPlotCoords|stAbsolute|stAxisRectRatio|stPlotCoords)\b", 
    r"\brotationDegrees\b", 
    # Item positions are set with QCP::Position: the coordinate and pixel write methods are 2.x.
    r"\bsetCoords\(", 
    r"\bsetPixelPosition\(\s*(?!QCP::Pixels\b)",
    # Cells, extents and drag axes are typed: the bare index, range and axis-pair calls are 2.x.
    r"\bQCPColorMapData\s*(?:\w+\s*)?\(\s*[^,{}()]+\s*,\s*[^,{}()]+\s*,\s*QCPRange",
    r"(?:->|\.)setCell\(\s*[^,{}()]+\s*,\s*[^,{}()]+\s*,",
    r"(?:->|\.)setAlpha\(\s*[^,{}()]+\s*,\s*[^,{}()]+\s*,",
    r"(?:->|\.)cell\(\s*[^,{}()]+\s*,\s*[^,{}()]+\s*\)",
    r"(?:->|\.)alpha\(\s*[^,{}()]+\s*,\s*[^,{}()]+\s*\)",
    r"\bcoordToCell\([^;]*&",
    r"\bcellToCoord\([^;]*&",
    r"\bsetBins\(\s*[^,{}()]+\s*,\s*[^,{}()]+\s*\)",
    r"\bsetRangeZoomFactor\(\s*(?!Qt::)[^,{}()]+\s*,\s*[^,{}()]+\s*\)",
    r"\bsetRange(?:Drag|Zoom)Axes\(\s*[^,{}()]*(?:QCPHandle|QCPAxis|\baxis\b|->xAxis|->yAxis)[^,{}()]*,\s*[^,{}()]+\)",
    # A replot takes no priority, and a fit takes named options instead of flags.
    r"\brp(?:ImmediateRefresh|QueuedRefresh|RefreshHint|QueuedReplot)\b|\bRefreshPriority\b",
    r"\brequestRepaint\(",
    r"\brescale(?:Axes|KeyAxis|ValueAxis|DataRange)?\(\s*(?:true|false|True|False|[\d.])",
    # Row indices are qsizetype: the old int spellings in click slots and signal names.
    r"\bplottableClick\s*\(\s*QCPPlottable\s*\*\s*,\s*int\b",
    r"\(\s*QCPPlottable\s*\*\s*,\s*int\s+\w+\s*,\s*QMouseEvent\s*\*",
    # 3.0 takes a handle where 2.x took a plot object: an argument unwrapped with get() is the 2.x
    # call spelled by hand, and one that still passes a raw pointer variable no longer compiles.
    # The argument of the named call, not a later .get() in a chain: at most one paren level.
    r"\b(?:setTheme|setSelectionRect|setCurrentLayer|setKeyAxis|setValueAxis|setSystem|removeLayer|removeAxis|removePlottable|removePlottableGroup|removeGraph|removeItem|hasPlottable|hasItem|linkTo|setScaleRatio|setAxisRect|setAxes|addGraph|addLayer|moveLayer|setRangeDragAxes|setRangeZoomAxes|addToLegend|removeFromLegend|addDependent|removeDependent|setPipelineScheduler|setArea|setClipArea|setClipAxisRect|follow|setPlottable|locateAtKey|append|insert|remove|contains|setBarsGroup|moveAbove|moveBelow|setColorScale|setDataPlottable|addMember|removeMember|addRadialAxis|removeRadialAxis|setRadialAxis|addItem|removeItem)\(\s*(?:[^;()]|\([^;()]*\)){0,80}\.get\(\)",
)

# The 3.0 spellings the two dereference patterns above must let by, and the 2.x ones they must catch.
SELF_TEST = (
    ("cm2->setData(cm1->data().get(), true);", False),
    ("graph->setData(other->dataSource().get());", False),
    ("QCPColorMapData copy = *map->data().get();", False),
    ("const double scaled = k * samples.data()[0];", False),
    ("const double drawn = graph->drawnDataSource().keyAt(0);", False),
    ("graph->setTheme(theme.get());", True),
    ("graph->setKeyAxis(axis).setPen(pen.get());", False),
    ("cm2->setData(cm1->data(), true);", True),
    ("graph->setData(other->dataSource());", True),
    ("QCPColorMapData copy = *map->data();", True),
    ("return *map->data();", True),
    ("return *map->data().get();", False),
    ("auto* row = new QCPLegendItem(legend);", True),
    ("legend->addItem(new QCPLegendItem(legend));", True),
    ("auto* sub = new QCPLayoutGrid;", True),
    ("*plot->graph(0)->data();", True),
    ("QCPItemPosition* spot = item->positions().first();", True),
    ("const QCPDataSource* source = line.dataSource();", True),
    ("QCPColorMapData* cells = map->data();", True),
    ("QList<QCPHandle<QCPItem>> picked = plot.selectedItems();", True),
    ("QList<QCPHandle<QCPAxisBase>> axes = rect.allAxes();", False),
    ("customPlot->setTheme(QCPTheme::dark());", True),
    ("customPlot->setTheme(QCPTheme::light(nullptr));", True),
    ("customPlot->setTheme(QCPTheme::dark(customPlot));", False),
    ("customPlot->setTheme(dark.get());", True),
    ("customPlot->setTheme(dark);", False),
    ("linked->linkTo(source.get());", True),
    ("linked->linkTo(source);", False),
    ("graph->setKeyAxis(axis.get());", True),
    ("graph->setKeyAxis(axis);", False),
    ("customPlot->addGraph(customPlot->xAxis.get(), customPlot->yAxis.get());", True),
    ('customPlot->addLayer("overlay", layer.get());', True),
    ("customPlot->moveLayer(moved.get(), other.get());", True),
    ("customPlot->removePlottableGroup(group.get());", True),
    ("customPlot->hasPlottable(graph.get());", True),
    ("rect->setRangeDragAxes(rect->xAxis().get(), rect->yAxis().get());", True),
    ("graph->addToLegend(legend.get());", True),
    ("graph->removeFromLegend(legend.get());", True),
    ("graph->addDependent(tracer.get());", True),
    ("graph->setPipelineScheduler(scheduler.get());", True),
    ("customPlot->hasPlottable(graph);", False),
    ("graph->addToLegend();", False),
    ("bar->setColorScale(scale.get());", True),
    ("bar->setColorScale(scale);", False),
    ("bars->setBarsGroup(group.get());", True),
    ("group->append(bars.get());", True),
    ("group->addMember(graph.get());", True),
    ("legend->addItem(item.get());", True),
    ("legend->removeItem(row.get());", True),
    ("line.start->setClipArea(area.get());", True),
    ("line.start->setSystem(system.get());", True),
    ("tracer->follow(graph.get());", True),
    ("tracer->follow(graph);", False),
    ("polar->addRadialAxis(axis.get());", True),
    ("grid->setRadialAxis(axis.get());", True),
    ("locator.setPlottable(graph.get());", True),
    ("layout->addElement(0, 0, std::unique_ptr<QCPLayoutElement>(cell.get()));", True),
    (
        "layout->addElement(0, 0, std::unique_ptr<QCPLegend>(customPlot->legend.get()));",
        True,
    ),
    ("legendRow->addElement(0, 0, customPlot->legend);", False),
    ("legend->addItem(std::unique_ptr<QCPLegendItem>(row.get()));", True),
    (
        'layout->addElement(0, 0, std::make_unique<QCPTextElement>(customPlot, "a"));',
        False,
    ),
    ("layout->remove(cell.get());", True),
    (
        "customPlot->plotLayout()->addElement(\n"
        "    0, 0, std::unique_ptr<QCPTextElement>(title.get()));",
        True,
    ),
    (
        "legend->addItem(\n    std::unique_ptr<QCPLegendItem>(row.get()));",
        True,
    ),
    (
        "customPlot->plotLayout()->addElement(0, 0, std::make_unique<QCPTextElement>(plot));",
        False,
    ),
    (
        "customPlot->plotLayout()->addElement(0, 0, std::make_unique<QCPTextElement>(plot));",
        False,
    ),
    ("const QCPLineComponent& component = graph->component(0);", False),
    ("const QCPGraphComponent& component = graph->component(0);", True),
    ("int ok = QCPIntervals::HitPart::Body;", False),
    ("int old = QCPIntervals::hpBody;", True),
    ("auto mode = QCPIntervals::Style::Wave;", False),
    ("auto mode = QCPIntervals::stWave;", True),
    ("plot.setDataSwapDebounceMs(50);", True),
    ("plot.setDataSwapDebounce(50ms);", False),
    ("graph.setBusyShowDelayMs(10);", True),
    ("graph.effectiveBusyShowDelayMs();", True),
    ("graph.effectiveBusyShowDelay();", False),
    ("axis.setNumberFormat(\"eb\");", True),
    ("axis.setNumberFormat(QCP::NumberFormat { 'e', true, false });", False),
    ("graph->setComponentFill(0, 0.0, brush);", True),
    ("graph->setComponentFill({ .owner = 0, .target = 0.0, .brush = brush });", False),
    ("plot.toPixmap(300, 200);", True),
    ("plot.toPixmap(QCPExportOptions { .size = QSize(300, 200) });", False),
    ("plot.replot(QCustomPlot::rpQueuedReplot);", True),
    ("plot.replot();", False),
    ("plot.requestRepaint();", True),
    ("axis->setLabelRenderer(&renderer);", True),
    ("axis->setLabelRenderer(std::make_shared<Renderer>());", False),
    ("plot.requestReplot();", False),
    ("graph.rescaleValueAxis(false, true);", True),
    ("graph.rescaleValueAxis({ .inKeyRange = true });", False),
    ("plot.rescaleAxes();", False),
    ("bars.setWidthType(QCPBars::wtPlotCoords);", True),
    ("bars.setWidth(QCP::PixelLength { 8 });", False),
    ("bars.setWidth(0.75);", False),
    ("group.setSpacingType(QCPBarsGroup::stPlotCoords);", True),
    ("layout->setRowSpacing(6);", True),
    ("layout->setRowSpacing(6_px);", False),
    ("auto mode = QCPBars::wtAbsolute;", True),
    ("style.rotationDegrees = 30;", True),
    ("style.rotation = QCP::Degrees { 30 };", False),
    ("axis.setTickLength(0, 5);", True),
    ("axis.setTickLengthIn(5_px);", False),
    ("axis.setTickLengthOut(QCP::PixelLength { 5 });", False),
    ("axis.setTickLengthIn(5);", True),
    ("legend.setIconSize(24, 10);", True),
    ("legend.setIconSize(QSize(24, 10));", False),
    ("layout.setMinimumSize(100, 50);", True),
    ("layout.setMinimumSize(QSize(100, 50));", False),
    ("bars.setStackingGap(2);", True),
    ("bars.setStackingGap(2_px);", False),
    ("legend.setIconTextPadding(QCP::PixelLength { 7 });", False),
    ("item.setPadding(QMargins(1, 2, 3, 4));", False),
    ("line.setHead(QCPLineEnding(QCPLineEnding::esDisc, 14));", True),
    ("line.setHead(QCPLineEnding(QCPLineEnding::esDisc, QCP::PixelLength { 14 }));", False),
    ("line.setHead(QCPLineEnding(QCPLineEnding::esDisc, 12_px, 14_px));", False),
    ("graph.setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, 6));", True),
    ("graph.setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssDisc, 6_px));", False),
    ("graph.setComponentErrorBars(0, 1, 2, 6.0);", True),
    ("graph.setComponentErrorBars({ .value = 0, .lower = 1, .upper = 2, .capWidth = 6_px });", False),
    ("bracket.setLength(12);", True),
    ("bracket.setLength(12_px);", False),
    ("tracer.setSize(9);", True),
    ("tracer.setSize(9_px);", False),
    ("position->setCoords(1, 2);", True),
    ("position->setPixelPosition(p);", True),
    ("position->setPixelPosition(QCP::Pixels { 1, 2 });", False),
    ("position->set(QCP::ViewportRatio { 0.5, 0.5 });", False),
    ("position->set(QCP::AxisRatio { 0.5, 0.5 } + QCP::PixelOffset { 3, 4 });", False),
    ("position->set(QCP::Data { 1, 2 });", False),
    ("cells.setCell(1, 2, 3.0);", True),
    ("cells.setCell(QCP::CellIndex { 1, 2 }, 3.0);", False),
    ("QCOMPARE(cells.cell(1, 2), 3.0);", True),
    ("QCOMPARE(cells.cell(QCP::CellIndex { 1, 2 }), 3.0);", False),
    ("cells.setAlpha(1, 2, 9);", True),
    ("cells.setAlpha(QCP::CellIndex { 1, 2 }, 9);", False),
    ("QCOMPARE(cells.alpha(1, 2), 9);", True),
    ("cells.coordToCell(1, 2, &keyIndex, &valueIndex);", True),
    ("const auto cell = cells.coordToCell(QCP::Data { 1, 2 });", False),
    ("cells.cellToCoord(1, 2, &key, &value);", True),
    ("const auto at = cells.cellToCoord(QCP::CellIndex { 1, 2 });", False),
    ("hist->setBins(4, 2);", True),
    ("hist->setBins(QCP::GridSize { 4, 2 });", False),
    ("QCPColorMapData cells(3, 2, QCPRange(0, 2), QCPRange(0, 1));", True),
    ("QCPColorMapData cells(QCP::GridSize { 3, 2 }, QCP::Extent { QCPRange(0, 2), QCPRange(0, 1) });", False),
    ("rect->setRangeZoomFactor(1.0, 2.0);", True),
    ("rect->setRangeZoomFactor(Qt::Horizontal, 2.0);", False),
    ("rect->setRangeDragAxes(plot.xAxis, plot.yAxis);", True),
    ("rect->setRangeDragAxes(horizontal, vertical);", False),
    ("rect->setRangeDragAxes(QList<QCPHandle<QCPAxis>> { horizontal, vertical });", False),
    ("layout.setPlacement(QCPLaneLayout::Placement::Lanes);", False),
    ("layout.setPlacement(QCPLaneLayout::plLanes);", True),
    ("ov->showMessage(\"x\", QCPOverlay::Level::Info);", False),
    ("ov->showMessage(\"x\", QCPOverlay::Info);", True),
    ("scheduler.submit(QCPPipelineScheduler::Priority::Heavy, work);", False),
    ("scheduler.submit(QCPPipelineScheduler::Heavy, work);", True),
    ("connect(plot, SIGNAL(plottableClick(QCPPlottable*,qsizetype,QMouseEvent*)), plot, slot);", False),
    ("connect(plot, SIGNAL(plottableClick(QCPPlottable*,int,QMouseEvent*)), plot, slot);", True),
    ("connect(plot, &QCustomPlot::plottableClick, [](QCPPlottable*, qsizetype row, QMouseEvent*) {});", False),
    ("connect(plot, &QCustomPlot::plottableClick, [](QCPPlottable*, int row, QMouseEvent*) {});", True),
)

# How many statements the joiner must find in a text: a parenthesis inside a literal or a comment
# does not keep a statement open, so a call after it stays a statement of its own.
JOIN_TEST = (
    ('const QString open = QStringLiteral("(");\nconst int depth = 4;', 2),
    ("const QChar close = ')'; // )\nconst int depth = 4;", 2),
    ("/* ( */\nconst int depth = 4;", 2),
    ("// ( )\nconst int depth = 4;", 2),
    ("const int depth = f(\n    1);\nconst int other = 2;", 2),
    ('qDebug() << "a ( b" << 1;\n\nconst int depth = 4;', 3),
)

EXCEPTIONS = (
    (
        "examples/plots/mainwindow.cpp",
        "QCPAxisRect *wideAxisRect = new QCPAxisRect(customPlot);",
        "AdvancedAxes is about nesting rects in a layout by hand: one wide rect over two sub-rects.",
    ),
    (
        "examples/plots/mainwindow.cpp",
        "QCPAxisRect *subRectLeft = new QCPAxisRect(customPlot, false); // false means to not setup default axes",
        "same snippet: the left cell of the nested bottom row.",
    ),
    (
        "examples/plots/mainwindow.cpp",
        "QCPLayoutGrid *subLayout = new QCPLayoutGrid;",
        "same snippet: the sub-layout is built before the plot takes it over.",
    ),
    (
        "examples/plots/mainwindow.cpp",
        "QCPAxisRect *subRectRight = new QCPAxisRect(customPlot, false);",
        "same snippet: the right cell of the nested bottom row.",
    ),
    (
        "docs/snippets/concepts.cpp",
        "customPlot->plotLayout()->addElement(0, 0, new QCPTextElement(customPlot,",
        "the anatomy snippet teaches layout elements, so the title is written as one.",
    ),
    (
        "docs/snippets/layout.cpp",
        'auto* legendTitle = new QCPTextElement(customPlot, "Signals", QFont("sans", 9, QFont::Bold));',
        "a legend title has no call of its own yet (examples-findings row 23).",
    ),
    (
        "docs/snippets/layout.cpp",
        "auto* bottomLeft = new QCPAxisRect(customPlot);",
        "the two rects sit in a nested QCPLayoutGrid, which the plot's cell API cannot address.",
    ),
    (
        "docs/snippets/layout.cpp",
        "auto* bottomRight = new QCPAxisRect(customPlot);",
        "same nested row, second cell.",
    ),
    (
        "docs/snippets/layout.cpp",
        "auto* colorScale = new QCPColorScale(customPlot);",
        "the snippet shows a scale in a cell of its own; the rect's scale keeps the bar in its margin.",
    ),
)


# -------------------------------------------------------------------------------------------
# The teardown rule
#
# A class deriving, directly or not, from QCPTeardown runs user slots while it is destroyed: every
# one of its destructors starts with beginTeardown(), once, or carries a comment saying it runs
# nothing. And every concrete type the user can make has a row in the teardown table, so the table
# keeps reaching the windows it claims.

# Rooted at the base itself, not at the classes that happen to derive from it today: a new class
# that derives from QCPTeardown directly is reached too.
TEARDOWN_ROOTS = ("QCPTeardown",)
TEARDOWN_MARKER = "runs no user code"
TEARDOWN_TABLE = "tests/auto/test-teardown/test-teardown.cpp"

# Types no row can build on its own, each with the reason the table still reaches it (or does not
# need to). A type missing from both the table and this list is a finding.
TEARDOWN_EXCLUDED = (
    ("QCPTeardown", "the base every window derives from: declared, never built on its own"),
    ("QCPLayerable", "an abstract base: never built on its own"),
    ("QCPLayoutElement", "an abstract base: its concrete layouts have rows"),
    ("QCPPlottable", "an abstract base: every concrete plottable has a row"),
    ("QCPPlottable1D", "the template base of the 1D plottables: each concrete type has a row"),
    (
        "QCPColorMapped",
        "an abstract base: its destructor reaches no slot, and the colour-mapped rows prove that",
    ),
    ("QCPAxisBase", "an abstract base: the QCPAxis row covers the family"),
    ("QCPArea", "an abstract base: the QCPPolarArea row covers it"),
    ("QCPLine", "abstract, draw() stays pure: no type to build"),
    (
        "QCPSpanItem",
        "the base of the span items: the QCPItemSpan and QCPItemRSpan rows cover it",
    ),
    ("QCPItem", "the base of every item: each concrete item has a row"),
    ("QCPLayout", "the base of the layout parts: the concrete layouts have rows"),
    (
        "QCPGrid",
        "its axis makes and deletes it: the QCPAxis row's slot runs in that deletion",
    ),
    ("QCPOverlay", "the plot makes and deletes it: no public removal of its own"),
    ("QCPSelectionRect", "the plot makes and deletes it (setSelectionRect)"),
    (
        "QCPItemCreationState",
        "the plot's creation-mode helper: never built by the user",
    ),
    (
        "QCPColorScaleAxisRectPrivate",
        "the colour scale's private bar: deleted with the scale",
    ),
    (
        "QCPPolarAxisAngular",
        "no public removal: it dies with its area, and the polar test deletes it by hand",
    ),
    (
        "QCPCoordinateSystem",
        "its area makes and deletes it: the polar axis rows' slots run in that deletion",
    ),
    ("QCPCartesianSystem", "the concrete system an axis rect makes: the base's rule covers it"),
    ("QCPPolarSystem", "the concrete system a polar area makes: the base's rule covers it"),
    (
        "LabelLayer",
        "QCPIntervals::LabelLayer, the intervals' lane layer: its destructor runs no user code",
    ),
    ("QCPPolarGrid", "its angular axis deletes it"),
    (
        "QCPAlignmentGroup",
        "its destructor runs no user code: create() frees an empty group at once, and leave() "
        "deletes it at once only when its plot is already dying",
    ),
    (
        "QCPPipelineScheduler",
        "the worker queue behind every pipeline: it runs no user slot while it dies, and the "
        "graph rows' deletion reaches it through the plot",
    ),
    ("QCPLegendItem", "the base of the legend rows: the QCPLegend row clears them"),
    ("QCPPlottableLegendItem", "made and cleared by the QCPLegend row"),
    (
        "QCPGroupLegendItem",
        "the row QCPGraph joins a legend with: the legend clears it like any other",
    ),
    ("QCPIntervalsLegendItem", "the row QCPIntervals joins a legend with, cleared like any other"),
    (
        "QCPStackedAreasLegendItem",
        "the row QCPStackedAreas joins a legend with, cleared like any other",
    ),
    (
        "QCPBubbleSizeLegendItem",
        "the size row QCPLegend::addSizes makes: the legend clears it like any other",
    ),
    (
        "QCPPlottableGroupLegendItem",
        "the row QCPPlottableGroup makes and removes: the QCPPlottableGroup row's slot runs there",
    ),
)

TEARDOWN_SELF_TEST = (
    ("X::~X()\n{\n    beginTeardown(this);\n    leave();\n}", True),
    ("X::~X()\n{\n    beginTeardown();\n    leave();\n}", False),
    ("X::~X()\n{\n    // Runs no user code.\n    delete mData;\n}", True),
    ("X::~X()\n{\n    delete mData;\n}", False),
    ("X::~X() { }", True),
    ("X::~X() = default;", True),
    ("X::~X()\n{\n    beginTeardown(this);\n    beginTeardown(this);\n}", False),
    (
        "X::~X()\n{\n    // the group's membersChanged reaches a slot\n    beginTeardown(this);\n}",
        True,
    ),
    ("X::~X()\n{\n    // the table covers this one\n    delete mData;\n}", False),
)

# The rule as a whole on a class whose base is a template: the family reaches QCPBars through
# QCPPlottable1D's default argument, and the destructor it finds is the one QCPBars declares. A
# missing beginTeardown() is a finding, a present one is not.
TEARDOWN_FAMILY_SELF_TEST = (
    (
        "class QCPPlottable : public QCPTeardown\n"
        "{\n"
        "};\n"
        "template <class DataType, class Base = QCPPlottable>\n"
        "class QCPPlottable1D : public Base\n"
        "{\n"
        "};\n"
        "class QCPBars : public QCPPlottable1D<QCPBarsData>\n"
        "{\n"
        "};\n",
        "QCPBars::~QCPBars()\n{\n    delete mData;\n}",
        True,
    ),
    (
        "class QCPPlottable : public QCPTeardown\n"
        "{\n"
        "};\n"
        "template <class DataType, class Base = QCPPlottable>\n"
        "class QCPPlottable1D : public Base\n"
        "{\n"
        "};\n"
        "class QCPBars : public QCPPlottable1D<QCPBarsData>\n"
        "{\n"
        "};\n",
        "QCPBars::~QCPBars()\n{\n    beginTeardown(this);\n    delete mData;\n}",
        False,
    ),
    # The out-of-line destructor of a class template: its name before ::~ ends with `>`.
    (
        "class QCPPlottable : public QCPTeardown\n"
        "{\n"
        "};\n"
        "template <class DataType, class Base = QCPPlottable>\n"
        "class QCPPlottable1D : public Base\n"
        "{\n"
        "};\n"
        "class QCPBars : public QCPPlottable1D<QCPBarsData>\n"
        "{\n"
        "};\n",
        "template <class DataType, class Base>\n"
        "QCPPlottable1D<DataType, Base>::~QCPPlottable1D()\n{\n    delete mData;\n}",
        True,
    ),
    # A destructor written inside the class body.
    (
        "class QCPPlottable : public QCPTeardown\n"
        "{\n"
        "};\n",
        "class QCPBars : public QCPPlottable\n"
        "{\n"
        "    ~QCPBars() { delete mData; }\n"
        "};\n",
        True,
    ),
    # A class written in a .cpp, with a qualified name.
    (
        "class QCPLayerable : public QCPTeardown\n"
        "{\n"
        "};\n",
        "class QCPIntervals::LabelLayer : public QCPLayerable\n"
        "{\n"
        "    ~LabelLayer() { delete mData; }\n"
        "};\n",
        True,
    ),
)


# The dying check has one spelling: goingAway, eitherDying and goingAwayWithArea, in
# src/teardown.h. Outside that file and a destructor body -- where asking one's own flag is the
# point -- a check written by hand is a finding.
DYING_HELPER = "src/teardown.h"

# Each entry is (pattern, the finding, whether it spells a class's own flag). Only a class's own
# flag is the point inside a destructor; asking another object from one is still a finding.
DYING_PATTERNS = (
    (
        r"(?:->|\.)\s*(?:template\s+)?(?:::)?(?:\w+::)*isBeingDestroyed\s*\(",
        "a dying check on another object, spelled by hand",
        False,
    ),
    (
        r"\bm\w*(?:BeingDestroyed|BeingDeleted|Detaching|GoingAway|Dying|Released|Teardown"
        r"|TearingDown|Destructing|Destroying|InDestructor|PartsFreed)\w*\b",
        "a class's own teardown flag",
        True,
    ),
    # The past-tense spellings, with the prefixes that keep the name a teardown flag: mFirstDestroyed
    # and mDestroyGuard are neither, and stay clean.
    (
        r"\bm(?:Is|Was|Are|AboutToBe)?(?:Destroyed|Deleted|Deleting|ShuttingDown)\b",
        "a class's own teardown flag",
        True,
    ),
    (
        r"(?:->|\.)\s*(?:template\s+)?(?:::)?(?:\w+::)*(?:template\s+)?"
        r"partsFreed\s*[<(]",
        "a parts-freed check spelled by hand",
        False,
    ),
)

# The two lines the one answer cannot spell for itself: the plot's flag and its accessor. The flag's
# one write sits in ~QCustomPlot, which the destructor rule already exempts. Each entry is (file,
# the exact statement, reason): a line that moves takes its entry with it, and a second copy is
# still a finding.
DYING_ALLOWED = (
    (
        "src/core.h",
        "[[nodiscard]] bool isBeingDestroyed() const { return mBeingDestroyed; }",
        "the accessor every helper asks",
    ),
    ("src/core.h", "bool mBeingDestroyed = false;", "the plot's one flag, declared"),
    (
        "src/handle.h",
        "return object->isBeingDestroyed();",
        "the handle's own teardown question, read for the object it names",
    ),
)

# Each snippet is checked as if it sat in the named file, outside any destructor: a hand-written
# check is a finding, a helper call is not.
DYING_SELF_TEST = (
    ("src/a.cpp", "if (axis->isBeingDestroyed()) return;", True),
    ("src/a.cpp", "if (eitherDying(this, axis)) return;", False),
    ("src/a.cpp", "if (qcp::detail::goingAway(axis)) return;", False),
    ("src/a.cpp", "if (isBeingDestroyed()) return;", False),
    ("src/a.cpp", "if (mBeingDestroyed) return;", True),
    ("src/a.cpp", "if (mDetachingAnchors) return;", True),
    ("src/a.cpp", "if (mGoingAway) return;", True),
    ("src/a.cpp", "if (mTearingDown) return;", True),
    ("src/a.cpp", "if (mDestroying) return;", True),
    ("src/a.cpp", "if (mBeingDeleted) return;", True),
    ("src/a.cpp", "if (mInDestructor) return;", True),
    ("src/a.cpp", "if (axis->QCPTeardown::isBeingDestroyed()) return;", True),
    ("src/a.cpp", "if (mInTeardown) return;", True),
    ("src/a.cpp", "if (mIsDying) return;", True),
    ("src/a.cpp", "if (axis->::QCPTeardown::isBeingDestroyed()) return;", True),
    ("src/a.cpp", "if (item.mPartsFreed) return;", True),
    ("src/a.cpp", "if (mDestroyGuard) return;", False),
    ("src/a.cpp", "if (mFirstDestroyed) return;", False),
    ("src/a.cpp", "if (mDestroyed) return;", True),
    ("src/a.cpp", "if (mDeleted) return;", True),
    ("src/a.cpp", "if (mDeleting) return;", True),
    ("src/a.cpp", "if (mAboutToBeDestroyed) return;", True),
    ("src/a.cpp", "if (mShuttingDown) return;", True),
    ("src/a.cpp", "if (axis->partsFreed<QCPAxis>()) return;", True),
    ("src/a.cpp", "if (axis->template partsFreed<QCPAxis>()) return;", True),
    ("src/a.cpp", "if (axis->QCPTeardown::template partsFreed<QCPAxis>()) return;", True),
    ("src/a.cpp", "if (axis->template QCPTeardown::partsFreed<QCPAxis>()) return;", True),
    ("src/a.cpp", "if (owner.template partsFreed<QCPOwner>()) return;", True),
    ("src/a.cpp", "if (axis->template isBeingDestroyed()) return;", True),
    ("src/a.cpp", "// if (axis->isBeingDestroyed()) return;", False),
    ("src/a.cpp", 'qDebug() << "x->isBeingDestroyed()";', False),
    ("src/teardown.h", "return object->isBeingDestroyed();", False),
)

# What one snippet cannot state: an allowance holds for one statement, and a destructor exempts
# only its own flag. Counted with DYING_SELF_TEST for the printed total.
DYING_STRUCTURE_CHECKS = 12


def mask(text):
    """\a text with comments and literal contents blanked, same length: braces in a literal or a
    comment no longer count, and an offset in the mask is the same offset in the text."""
    out = list(text)
    index = 0
    size = len(text)
    while index < size:
        if text.startswith("//", index):
            end = text.find("\n", index)
            end = size if end < 0 else end
            out[index:end] = [" "] * (end - index)
            index = end
        elif text.startswith("/*", index):
            end = text.find("*/", index + 2)
            end = size if end < 0 else end + 2
            for i in range(index, end):
                if out[i] != "\n":
                    out[i] = " "
            index = end
        elif text[index] in "\"'":
            quote = text[index]
            index += 1
            while index < size and text[index] != quote:
                if text[index] == "\\":
                    index += 1
                if index < size and text[index] != "\n":
                    out[index] = " "
                index += 1
            index += 1
        else:
            index += 1
    return "".join(out)


def teardown_problem(snippet):
    """None when the destructor in \a snippet follows the rule, else what is wrong."""
    opening = snippet.find("{")
    if opening < 0:
        return None  # = default, = delete, or a declaration
    masked = mask(snippet)
    depth = 0
    closing = None
    for index in range(opening, len(masked)):
        if masked[index] == "{":
            depth += 1
        elif masked[index] == "}":
            depth -= 1
            if depth == 0:
                closing = index
                break
    if closing is None:
        return "the destructor body does not close"
    body = snippet[opening + 1 : closing]
    code = masked[opening + 1 : closing]
    statements = [line.strip() for line in code.splitlines() if line.strip()]
    calls = code.count("beginTeardown")
    if not statements:
        return None  # an empty destructor runs nothing
    if statements[0].startswith("beginTeardown("):
        if calls != 1:
            return "beginTeardown() is called more than once"
        if statements[0] != "beginTeardown(this);":
            return "beginTeardown() does not leave the QObject parent: beginTeardown(this)"
        return None
    if calls:
        return "beginTeardown() is not the first statement"
    first = next(index for index, line in enumerate(code.splitlines()) if line.strip())
    prefix = "\n".join(body.splitlines()[:first])
    if TEARDOWN_MARKER in prefix.lower():
        return None
    return "its first statement is not beginTeardown(this)"


def declared_defaults(text, start):
    """{parameter: default} for the template header that declares the class at \a start.

    A class whose base is a template parameter derives from that parameter's default:
    QCPPlottable1D<DataType, Base = QCPPlottable> is a QCPPlottable, so the family below reaches
    QCPBars, QCPCurve, QCPFinancial, QCPStatisticalBox and QCPPolarGraph through it.
    """
    head = text[:start]
    keyword = head.rfind("template")
    if keyword < 0:
        return {}
    opening = head.find("<", keyword)
    if opening < 0:
        return {}
    depth = 0
    closing = None
    for index in range(opening, len(head)):
        if head[index] == "<":
            depth += 1
        elif head[index] == ">":
            depth -= 1
            if depth == 0:
                closing = index
                break
    if closing is None:
        return {}
    between = re.sub(r"//[^\n]*|/\*.*?\*/", "", head[closing + 1 :], flags=re.S)
    if between.strip():
        return {}  # that template header belongs to something else
    return dict(re.findall(r"(\w+)\s*=\s*(QCP\w+)", head[opening:closing]))


def base_names(declared):
    """The names a base clause names, one per base: the access specifier is optional, and a
    template argument is not a base of its own."""
    names = []
    depth = 0
    part = ""
    for char in declared + ",":
        if char == "<":
            depth += 1
        elif char == ">":
            depth -= 1
        if char == "," and depth == 0:
            head = part.split("<", 1)[0]
            words = re.findall(r"\w+", head)
            if words:
                names.append(words[-1])
            part = ""
        else:
            part += char
    return names


def bases_in(text):
    """{class: bases} for the classes \a text declares, struct or class: a template parameter
    counts as the base it defaults to."""
    bases = {}
    # A base clause ends at the brace, never past a semicolon: a forward declaration is not a
    # class with a base, and the next declaration's brace is not its own.
    for match in re.finditer(
        r"(?:class|struct)\s+(?:QCP_LIB_DECL\s+)?((?:\w+::)*\w+)\s*(?:final\s*)?:\s*([^;{}]*?)\{",
        text,
        re.S,
    ):
        if match.group(1).split("::")[-1] in ("public", "protected", "private"):
            continue
        declared = match.group(2)
        defaults = declared_defaults(text, match.start())
        found = [
            defaults.get(name, name)
            for name in base_names(declared)
            if name in defaults or name.startswith("QCP")
        ]
        if found:
            bases[match.group(1).split("::")[-1]] = found
    return bases


def class_bases(root):
    """The headers say what a class derives from; a class that only a .cpp declares is added
    too, and a .cpp definition never replaces a header's answer."""
    bases = {}
    for path in sorted((root / "src").rglob("*.h")):
        bases.update(bases_in(path.read_text()))
    for path in sorted((root / "src").rglob("*.cpp")):
        for name, parents in bases_in(path.read_text()).items():
            bases.setdefault(name, parents)
    return bases


def family_of(bases):
    """Every class that derives, directly or not, from a root, given {class: bases}."""
    family = set(TEARDOWN_ROOTS)
    grew = True
    while grew:
        grew = False
        for cls, parents in bases.items():
            if cls not in family and any(parent in family for parent in parents):
                family.add(cls)
                grew = True
    return family


def teardown_family(root):
    return family_of(class_bases(root))


def body_end(masked, opening):
    """The offset of the brace that closes the body \a opening starts, or None."""
    depth = 0
    for index in range(opening, len(masked)):
        if masked[index] == "{":
            depth += 1
        elif masked[index] == "}":
            depth -= 1
            if depth == 0:
                return index
    return None


def class_bodies(masked):
    """(name, body start) for every class \a masked declares, a qualified name allowed.

    A class written in a .cpp counts too: QCPIntervals::LabelLayer is a layerable like any other.
    """
    for match in re.finditer(
        r"\b(?:class|struct)\s+(?:QCP_LIB_DECL\s+)?((?:\w+::)*\w+)\s*(?:final\s*)?"
        r"(?:\s*:[^{]*?)?\{",
        masked,
    ):
        name = match.group(1).split("::")[-1]
        opening = match.end() - 1
        closing = body_end(masked, opening)
        if closing is not None:
            yield name, opening, closing


def destructors_in(text, family):
    """(line, class, its body) for every destructor \a text defines, of a class in \a family.

    Out-of-line (a template's name included), and written inside the class body: both are as much
    of a window as a plain out-of-line one.
    """
    masked = mask(text)
    found = []
    for match in re.finditer(r"::~(\w+)\s*\(", masked):
        cls = match.group(1)
        if cls not in family:
            continue
        # The name before ::~ may be qualified and a template (QCPPlottable1D<DataType, Base>). It
        # starts after the last newline: a template header on the line above is not part of it.
        head = masked[max(0, match.start() - 300) : match.start()]
        head = head[head.rfind("\n") + 1 :]
        plain = head
        while True:
            stripped = re.sub(r"<[^<>]*>", "", plain)
            if stripped == plain:
                break
            plain = stripped
        names = re.findall(r"\w+", plain)
        if not names or names[-1] != cls:
            continue
        opening = masked.find("{", match.end())
        semicolon = masked.find(";", match.end())
        if opening < 0 or (0 <= semicolon < opening):
            continue  # a declaration, = default or = delete
        closing = body_end(masked, opening)
        if closing is None:
            continue
        start = match.start() - len(head.lstrip())
        found.append((start, cls, closing))
    for cls, opening, closing in class_bodies(masked):
        if cls not in family:
            continue
        for match in re.compile(r"~" + re.escape(cls) + r"\s*\(\s*\)").finditer(
            masked, opening, closing
        ):
            start = match.start()
            body = masked.find("{", start, closing)
            semicolon = masked.find(";", start, closing)
            if body < 0 or (0 <= semicolon < body):
                continue  # a declaration, = default or = delete
            end = body_end(masked, body)
            if end is not None and end <= closing:
                found.append((start, cls, end))
    seen = set()
    for start, cls, closing in sorted(found):
        if start in seen:
            continue
        seen.add(start)
        yield text.count("\n", 0, start) + 1, cls, text[start : closing + 1]


def destructors(root, family):
    # Headers too: a destructor defined in one is as much of a window as a destructor in a .cpp.
    for pattern in ("*.h", "*.cpp"):
        for path in sorted((root / "src").rglob(pattern)):
            for line, cls, snippet in destructors_in(path.read_text(), family):
                yield path.relative_to(root).as_posix(), line, cls, snippet


def teardown_findings(root):
    family = teardown_family(root)
    found = []
    for relative, line, cls, snippet in destructors(root, family):
        problem = teardown_problem(snippet)
        if problem:
            found.append(f"{relative}:{line}: ~{cls}(): {problem}")
    table = (root / TEARDOWN_TABLE).read_text()
    named = set()
    for name in re.findall(r"\{\s*QStringLiteral\(\"([^\"]+)\"\),", table):
        if "::" not in name:  # a row name, not a path name
            named.update(re.findall(r"QCP\w+", name))
    excluded = dict(TEARDOWN_EXCLUDED)
    for cls in sorted(family - named - set(excluded)):
        found.append(f"{TEARDOWN_TABLE}: {cls} has no row in the teardown table")
    return found


def teardown_self_test():
    failed = [
        f"{snippet!r}: expected {expected}, got {teardown_problem(snippet) is None}"
        for snippet, expected in TEARDOWN_SELF_TEST
        if (teardown_problem(snippet) is None) is not expected
    ]
    for header, cpp, expected in TEARDOWN_FAMILY_SELF_TEST:
        found = [
            problem
            for _, _, snippet in destructors_in(cpp, family_of(bases_in(header + "\n" + cpp)))
            if (problem := teardown_problem(snippet))
        ]
        if bool(found) is not expected:
            failed.append(f"{cpp!r}: expected a finding: {expected}, got {found}")
    return failed


def destructor_lines(text):
    """The line numbers inside every destructor body of \a text, declaration or definition."""
    masked = mask(text)
    inside = set()
    for match in re.finditer(
        r"~\w+\s*\([^;{}]*\)\s*(?:(?:override|noexcept|final)\s*)*\{", masked
    ):
        closing = body_end(masked, match.end() - 1)
        if closing is None:
            continue
        first = text.count("\n", 0, match.start()) + 1
        last = text.count("\n", 0, closing) + 1
        inside.update(range(first, last + 1))
    return inside


def is_own_flag(spelled, match):
    """Whether the flag \a match reached in \a spelled is the asking object's own.

    A flag reached through -> or . is another object's. this-> is the one spelling that still
    names its own.
    """
    before = spelled[: match.start()]
    if re.search(r"\bthis\s*->\s*$", before):
        return True
    # A qualifier after the access operator does not make the flag one's own:
    # plot->QCPTeardown::mBeingDestroyed asks the plot's.
    return not re.search(r"(?:->|\.)\s*(?:::)?(?:\w+::)*$", before)


def dying_findings_of_text(relative, text, allowed=DYING_ALLOWED):
    """The dying findings in one file's \a text, as (line, problem, statement).

    An allowance holds for one statement: the same allowed line twice in the same file leaves the
    second one a finding, because its reason names one place rather than a pattern. Patterns run on
    the masked statement, so a commented-out check or a literal that spells one is no finding.
    Inside a destructor a flag is exempt only when it is that destructor's own: reached through
    -> or ., it is another object's, and stays a finding.
    """
    if relative == DYING_HELPER:
        return []
    remaining = Counter(line for file, line, _reason in allowed if file == relative)
    inside = destructor_lines(text)
    found = []
    for number, statement in statements(text):
        spelled = mask(statement).strip()
        problems = []
        for pattern, problem, own_flag in DYING_PATTERNS:
            if any(
                not (own_flag and number in inside and is_own_flag(spelled, match))
                for match in re.finditer(pattern, spelled)
            ):
                problems.append(problem)
        if not problems:
            continue
        if remaining[spelled] > 0:
            remaining[spelled] -= 1
            continue
        found.append((number, problems[0], statement))
    return found


def dying_findings(root):
    found = []
    for pattern in ("*.h", "*.cpp", "*.hpp"):
        for path in sorted((root / "src").rglob(pattern)):
            relative = path.relative_to(root).as_posix()
            for number, problem, statement in dying_findings_of_text(
                relative, path.read_text()
            ):
                found.append(f"{relative}:{number}: {problem}: {statement}")
    return found


def parts_freed_window_missing(owner, source):
    """Whether \a source lacks a destructor of \a owner that opens its parts-freed window.

    A QCPPartHandle answers \"no part\" only inside the window beginPartsFreed opens, so an
    owner whose destructor does not call it hands a dangling part out for the rest of its
    teardown. The body is searched masked: a commented-out or quoted call is no window.
    """
    bodies = [snippet for _, _, snippet in destructors_in(source, {owner})]
    return not bodies or not any(
        re.search(rf"beginPartsFreed<\s*{owner}\s*>", mask(body)) for body in bodies
    )


# The part handles whose owner is a template parameter: each use names the owner instead.
PART_HANDLES = r"(?:QCPPartHandle|QCPDataSourceOps)"
PART_HANDLE_TEMPLATES = ("src/handle.h", "src/datasource/datasource-ops.h")


def part_handle_owner_names(text):
    """The owner names \a text spells in a part handle, qualified ones included."""
    return [
        match.group(1)
        for match in re.finditer(PART_HANDLES + r"<\s*(?:::)?((?:\w+::)*\w+)", mask(text))
    ]


def owner_kind(spelled, relative, declared):
    """What a part-handle owner name is: "owner", "unresolved", or None for a template's parameter."""
    owner = spelled.split("::")[-1]
    if owner in declared:
        return "owner"
    if owner == "Owner" and relative in PART_HANDLE_TEMPLATES:
        return None  # the documented template parameter, no class
    return "unresolved"


def partition_owners(spelled_and_files, declared):
    """({"owner": header}, {"unresolved name": header}) for (spelled name, header) pairs."""
    owners = {}
    unresolved = {}
    for spelled, relative in spelled_and_files:
        kind = owner_kind(spelled, relative, declared)
        if kind == "owner":
            owners.setdefault(spelled.split("::")[-1], relative)
        elif kind == "unresolved":
            unresolved.setdefault(spelled, relative)
    return owners, unresolved


def part_handle_owners(root):
    """({owner: the header naming it}, {unresolved name: the header naming it}) for src.

    Only a class src declares counts, and the templates' documented parameter (\a Owner)
    is the one name that is no class: any other name that resolves to no declared class is
    returned as unresolved, so a new owner is never dropped without a word.
    """
    declared = {
        name
        for path in sorted((root / "src").rglob("*.h"))
        for name, _, _ in class_bodies(mask(path.read_text()))
    }
    spelled = [
        (name, path.relative_to(root).as_posix())
        for path in sorted((root / "src").rglob("*.h"))
        for name in part_handle_owner_names(path.read_text())
    ]
    return partition_owners(spelled, declared)


def part_handle_findings(root):
    """One finding per part-handle owner whose destructor opens no parts-freed window."""
    text = "\n".join(
        path.read_text()
        for pattern in ("*.h", "*.cpp")
        for path in sorted((root / "src").rglob(pattern))
    )
    owners, unresolved = part_handle_owners(root)
    return [
        f"{header}: {owner} is a part-handle owner whose destructor does not call "
        f"beginPartsFreed<{owner}>()"
        for owner, header in sorted(owners.items())
        if parts_freed_window_missing(owner, text)
    ] + [
        f"{header}: the part-handle owner {name} names no class src declares, so its "
        f"destructor's window cannot be checked"
        for name, header in sorted(unresolved.items())
    ]


# The one gate a setter asks is QCPHandle::read(): a liveness check written by hand, followed by a
# typed read of the same handle, is the shape that crashed in round 19 -- a dying object answered
# "exists" to the check and null to the read, and the setter dereferenced the null. Each snippet is
# (text, the number of findings it holds).
HANDLE_SELF_TEST = (
    (
        "void f()\n{\n    QCP_CHECK_OR_RETURN(!x.isUnset(), \"no x given\");\n"
        "    QCP_CHECK_OR_RETURN(x, \"the x handle is dead\");\n"
        "    T* const object = x.get();\n}\n",
        1,
    ),
    (
        "void f()\n{\n    QCP_CHECK_OR_RETURN(x.isUnset() || x, \"the x handle is dead\");\n"
        "    move(x.get());\n}\n",
        1,
    ),
    (
        "void f()\n{\n    const auto read = x.read(\"no x\", \"dead\");\n"
        "    if (read.refused())\n        return;\n    T* const object = read.live();\n}\n",
        0,
    ),
    (
        "void f()\n{\n    QCPHandle<QCPAxis> x;\n    if (!x)\n        return;\n"
        "    x->setVisible(true);\n}\n",
        1,
    ),
    (
        "void f()\n{\n    QCP_CHECK_OR_RETURN(first && second, \"a handle is dead\");\n"
        "    use(*first);\n}\n",
        1,
    ),
    (
        "void f()\n{\n    QCP_CHECK_OR_RETURN(x, \"the x handle is dead\");\n"
        "    T* const object = x;\n}\n",
        1,
    ),
    (
        "void f()\n{\n    QCP_CHECK_OR_RETURN(x, \"the x handle is dead\");\n}\n"
        "void g()\n{\n    T* const object = x.get();\n}\n",
        0,
    ),
    (
        "void f()\n{\n    QCP_CHECK_OR_RETURN(holder, \"the pointer is empty\", {});\n"
        "    T* const object = holder.get();\n}\n",
        0,
    ),
    (
        "T* f() const\n{\n    return mBar.get();\n}\n",
        0,
    ),
    (
        # A check the formatter split over lines: the whole statement is read, message included.
        "void f()\n{\n    QCP_CHECK_OR_RETURN(\n        x, \"the x handle is dead\");\n"
        "    x->setVisible(true);\n}\n",
        1,
    ),
    (
        # A handle parameter: declared by the signature, read inside the body it opens.
        "void f(const QCPHandle<QCPAxis>& x)\n{\n    if (!x)\n        return;\n"
        "    x->setVisible(true);\n}\n",
        1,
    ),
    (
        # A handle member: declared by the class, read inside a method.
        "class A\n{\n    QCPHandle<QCPAxis> mAxis;\n\n    void f()\n    {\n"
        "        if (!mAxis)\n            return;\n        mAxis->setVisible(true);\n    }\n};\n",
        1,
    ),
    (
        # The positive `if (x)`: the same answer as `if (!x)`, and the same misuse after it.
        "void f()\n{\n    QCPHandle<QCPAxis> x;\n    if (x)\n        x->setVisible(true);\n}\n",
        1,
    ),
    (
        # A fluent handle variable: an `auto` made by a call, read through .get().
        "void f()\n{\n    auto h = plot.addGraph();\n    if (h)\n"
        "        h.get()->setVisible(true);\n}\n",
        1,
    ),
    (
        # A comparison with nullptr, inside QCP_CHECK.
        "void f()\n{\n    QCPHandle<QCPAxis> x;\n"
        "    QCP_CHECK_OR_RETURN(x != nullptr, \"the x handle is dead\");\n"
        "    x->setVisible(true);\n}\n",
        1,
    ),
)


def handle_names_checked_by_hand(statement, declared=frozenset()):
    """The handle names \a statement tests by hand: '!x.isUnset()', 'x.isUnset() || x', 'x'.

    A bare identifier is how a std::unique_ptr is tested too: through QCP_CHECK it only counts when
    the message says "handle", and through `if (x)`, `if (!x)` or `x != nullptr` only when the same
    text declares x as a handle.
    """
    names = {
        match.group(1)
        for match in re.finditer(r"\b([A-Za-z_]\w*)\s*\.\s*isUnset\s*\(\s*\)", statement)
    }
    bare = re.match(
        r"(?:QCP_CHECK_OR_RETURN|QCP_CHECK)\(\s*!?\s*([A-Za-z_]\w*)\s*(?=[,)&|])", statement
    )
    if bare and "handle" in statement:
        names.add(bare.group(1))
    compared = re.match(
        r"(?:QCP_CHECK_OR_RETURN|QCP_CHECK)\(\s*([A-Za-z_]\w*)\s*!=\s*nullptr\s*(?=[,)&|])",
        statement,
    )
    if compared and ("handle" in statement or compared.group(1) in declared):
        names.add(compared.group(1))
    tested = re.match(r"if\s*\(\s*(!?\s*[A-Za-z_]\w*)\s*(?:!=\s*nullptr\s*)?\)", statement)
    if tested:
        name = tested.group(1).lstrip("!").strip()
        if name in declared:
            names.add(name)
    return names


def handle_names_declared(text):
    """({name: only a .get() read counts} for the handles \a text declares).

    A parameter or a member is declared in the block its class or function signature opens, so the
    caller asks every enclosing block. An `auto` variable is taken as a handle when a call
    initialises it, and then only its `.get()` read counts: a raw pointer has no such read, and a
    `->` cannot tell the two apart.
    """
    typed = {
        name: False
        for name in set(re.findall(r"QCPHandle<[^<>;]*>\s*(?:const\s*)?&?\s*(\w+)\b", text))
        | set(re.findall(r"\b(?:auto|\w+::Handle)\s+(\w+)\s*=\s*[^;]*\bread\(", text))
    }
    for match in re.finditer(r"\bauto\s+(\w+)\s*=\s*([^;]*);", text):
        initialiser = match.group(2)
        if any(word in initialiser for word in ("make_unique", "make_shared", "new ")):
            continue
        if "(" in initialiser:
            typed.setdefault(match.group(1), True)
    return typed


def block_ids(lines):
    """(the block each line sits in, each block's parent, the block each line opens).

    A statement's block ends where the brace that opened it closes, and a line that opens a block
    names the block it opens, so a signature's parameters can be placed in the body it introduces.
    """
    ids = []
    parents = {0: 0}
    opens = []
    stack = [0]
    next_id = 1
    for line in lines:
        ids.append(stack[-1])
        opened = None
        for character in line:
            if character == "{":
                parents[next_id] = stack[-1]
                stack.append(next_id)
                opened = next_id
                next_id += 1
            elif character == "}" and len(stack) > 1:
                stack.pop()
        opens.append(opened)
    return ids, parents, opens


def hand_written_handle_reads(text):
    """(line, name) for each hand-written liveness check whose block then reads the handle.

    A read is get(), a call through ->, a dereference, or the handle assigned to a pointer: the
    four spellings that hand out an object a check cannot vouch for while it is dying.
    """
    masked = mask(text)
    raw = text.splitlines()
    masked_lines = masked.splitlines()
    ids, parents, opens = block_ids(masked_lines)

    def body_after(line):
        """The block a signature's parameters belong to: the first block opened from \a line on."""
        for index in range(line - 1, min(line + 3, len(opens))):
            if opens[index]:
                return opens[index]
        return None

    def in_block(inner, outer):
        while inner:
            if inner == outer:
                return True
            inner = parents[inner]
        return False

    def enclosing(block):
        while True:
            yield block
            if block == 0:
                return
            block = parents[block]

    found = set()
    spans = list(statement_spans(masked))
    listed = [(number, statement) for number, _, statement in spans]
    declared = {}
    for number, last, statement in spans:
        names = handle_names_declared(statement)
        owner = ids[number - 1]
        # The names a statement introduces belong to one block: a parameter belongs to the body its
        # signature opens, and is never left in the class or file scope around it, where every
        # other function would read them as its own. File scope declares no object a body reads.
        # A declaration that ends with `;` introduces no body: its names belong to its block.
        body = None if raw[last - 1].strip().endswith(";") else body_after(last)
        if body is not None:
            declared.setdefault(body, {}).update(names)
        elif owner != 0:
            # A function declaration's parameters are its body's, never this block's: a name left
            # in a class would be read as its own by every method of the class.
            head = statement.split("(", 1)[0]
            if "(" not in statement or "=" in head:
                declared.setdefault(owner, {}).update(names)
    for position, (number, statement) in enumerate(listed):
        here = ids[number - 1] if 0 < number <= len(ids) else 0
        if here == 0:
            continue  # outside a body: no block to end
        # The raw text, over the whole span: a check the formatter split over lines is one check,
        # and its message (blanked in the mask) is what says the name is a handle.
        raw_statement = " ".join(
            line.strip() for line in raw[spans[position][0] - 1 : spans[position][1]]
        )
        known = {}
        for block in enclosing(here):
            known.update(declared.get(block, {}))
        for name in handle_names_checked_by_hand(raw_statement, frozenset(known)):
            get_only = known.get(name, False)
            for later_number, later in listed[position + 1 :]:
                if not in_block(ids[later_number - 1], here):
                    break
                if re.search(rf"\b{re.escape(name)}\s*\.\s*get\s*\(", later) or (
                    not get_only
                    and (
                        re.search(rf"\b{re.escape(name)}\s*->", later)
                        or re.search(rf"\*\s*{re.escape(name)}\b", later)
                        or re.search(
                            rf"\*\s*(?:const\s+)?\w+\s*=\s*{re.escape(name)}\b", later
                        )
                    )
                ):
                    found.add((later_number, name))  # one finding per read, not per check
                    break
    return sorted(found)


def hand_written_handle_findings(root):
    found = []
    for pattern in ("*.h", "*.cpp", "*.hpp"):
        for path in sorted((root / "src").rglob(pattern)):
            relative = path.relative_to(root).as_posix()
            for number, name in hand_written_handle_reads(path.read_text()):
                found.append(
                    f"{relative}:{number}: {name} is read by hand after a liveness check: ask "
                    f"QCPHandle::read() for the live object"
                )
    return found


def handle_self_test():
    failed = []
    for snippet, expected in HANDLE_SELF_TEST:
        got = len(hand_written_handle_reads(snippet))
        if got != expected:
            failed.append(f"{snippet!r}: expected {expected} finding(s), got {got}")
    names = part_handle_owner_names("QCPPartHandle<::qcp::Foo, int> h;")
    if names != ["qcp::Foo"]:
        failed.append(f"a globally qualified part-handle owner: expected ['qcp::Foo'], got {names}")
    kinds = (
        owner_kind("QCPFoo", "src/a.h", {"QCPFoo"}),
        owner_kind("QCPFoo", "src/a.h", set()),
        owner_kind("Owner", "src/handle.h", set()),
    )
    if kinds != ("owner", "unresolved", None):
        failed.append(f"part-handle owner kinds: expected ('owner', 'unresolved', None), got {kinds}")
    partitioned = partition_owners([("QCPFoo", "src/a.h"), ("Owner", "src/handle.h")], set())
    if partitioned != ({}, {"QCPFoo": "src/a.h"}):
        failed.append(f"an unresolved owner was dropped: expected {{'QCPFoo': 'src/a.h'}}, got {partitioned[1]}")
    return failed


def dying_structure_checks():
    failed = []
    twice = (
        "[[nodiscard]] bool isBeingDestroyed() const { return mBeingDestroyed; }\n"
        "[[nodiscard]] bool isBeingDestroyed() const { return mBeingDestroyed; }\n"
    )
    count = len(dying_findings_of_text("src/core.h", twice))
    if count != 1:
        failed.append(f"an allowed line twice in one file: expected 1 finding, got {count}")
    body = (
        "X::~X()\n{\n    if (mDetachingAnchors)\n        return;\n"
        "    if (plot->isBeingDestroyed())\n        return;\n}\n"
    )
    count = len(dying_findings_of_text("src/a.cpp", body))
    if count != 1:
        failed.append(f"a destructor asking another object: expected 1 finding, got {count}")
    if not {3, 4, 5} <= destructor_lines(body):
        failed.append(f"{body!r}: its body lines are not inside the destructor")
    foreign = (
        "X::~X()\n{\n    beginTeardown(this);\n    if (plot->mBeingDestroyed)\n"
        "        return;\n}\n"
    )
    count = len(dying_findings_of_text("src/a.cpp", foreign))
    if count != 1:
        failed.append(f"a destructor asking another object's flag: expected 1 finding, got {count}")
    own = (
        "X::~X()\n{\n    beginTeardown(this);\n    if (this->mBeingDestroyed)\n"
        "        return;\n}\n"
    )
    count = len(dying_findings_of_text("src/a.cpp", own))
    if count != 0:
        failed.append(f"a destructor asking its own flag through this: expected none, got {count}")
    qualified = (
        "X::~X()\n{\n    beginTeardown(this);\n    if (plot->QCPTeardown::mBeingDestroyed)\n"
        "        return;\n}\n"
    )
    count = len(dying_findings_of_text("src/a.cpp", qualified))
    if count != 1:
        failed.append(
            f"a destructor asking a qualified foreign flag: expected 1 finding, got {count}"
        )
    plain = "void f()\n{\n    if (mGoingAway)\n        return;\n}"
    if destructor_lines(plain):
        failed.append(f"{plain!r}: a plain function's body was taken for a destructor")
    window = "QCPThing::~QCPThing()\n{\n    beginPartsFreed<QCPThing>();\n}\n"
    if parts_freed_window_missing("QCPThing", window):
        failed.append(f"{window!r}: an owner that opens its window was called missing")
    no_window = "QCPThing::~QCPThing()\n{\n    beginTeardown(this);\n}\n"
    if not parts_freed_window_missing("QCPThing", no_window):
        failed.append(f"{no_window!r}: an owner that never opens its window was called whole")
    commented = "QCPThing::~QCPThing()\n{\n    // beginPartsFreed<QCPThing>();\n}\n"
    if not parts_freed_window_missing("QCPThing", commented):
        failed.append(f"{commented!r}: a commented-out window was called whole")
    quoted = (
        "QCPThing::~QCPThing()\n{\n"
        '    qDebug() << "beginPartsFreed<QCPThing>";\n}\n'
    )
    if not parts_freed_window_missing("QCPThing", quoted):
        failed.append(f"{quoted!r}: a quoted window was called whole")
    names = part_handle_owner_names("QCPPartHandle<qcp::Foo, int> h;")
    if names != ["qcp::Foo"]:
        failed.append(f"a qualified part-handle owner: expected ['qcp::Foo'], got {names}")
    return failed


def dying_self_test():
    failed = []
    for relative, statement, expected in DYING_SELF_TEST:
        got = bool(dying_findings_of_text(relative, statement + "\n"))
        if got is not expected:
            failed.append(
                f"{relative}: {statement!r}: expected a finding: {expected}, got {got}"
            )
    return failed + dying_structure_checks()


EMISSION_SELF_TEST = (
    (
        "void QCPFoo::setBar(int bar)\n{\n"
        "    const QCPEmissionScope scope;\n"
        "    mBar = bar;\n"
        "    qcpEmit(this, mParentPlot, &QCPFoo::barChanged, mBar);\n}\n",
        0,
    ),
    (
        "void QCPFoo::setBar(int bar)\n{\n"
        "    mBar = bar;\n"
        "    qcpEmit(this, mParentPlot, &QCPFoo::barChanged, mBar);\n}\n",
        1,
    ),
    (
        "void QCPFoo::setBar(int bar)\n{\n"
        "    mBar = bar;\n"
        "    Q_EMIT barChanged(mBar);\n}\n",
        1,
    ),
    (
        # update() only invalidates the paint buffer: it delivers no signal and runs no user code.
        "void QCPFoo::setBar(int bar)\n{\n    mBar = bar;\n    update();\n}\n",
        0,
    ),
    (
        "void QCPFoo::barChangedLater()\n{\n    qcpEmit(this, mParentPlot, &QCPFoo::x);\n}\n",
        0,
    ),
    (
        "void QCPFoo::setBar(int bar)\n{\n    if (bar == mBar)\n        return;\n"
        "    mBar = bar;\n    qcpEmit(this, mParentPlot, &QCPFoo::barChanged, mBar);\n}\n",
        1,
    ),
)

EMISSION_ROOTS = ("src/items", "src/plottables", "src/datasource")
EMISSION_ALLOWED = {
    ("src/datasource/async-pipeline.cpp", "startJob"): "busyChanged is its last statement, and "
    "every call site returns at once",
}


def functions_defining(text):
    """(name, first line, body text) of every function defined at file scope in \a text."""
    lines = text.splitlines()
    before = []
    after = []
    depth = 0
    for line in lines:
        before.append(depth)
        if not line.lstrip().startswith(("//", "*", "/*", "#")):
            depth += line.count("{") - line.count("}")
        after.append(depth)
    index = 0
    while index < len(lines):
        line = lines[index]
        match = re.match(r"^[A-Za-z_][\w:<>,&\* ]*?([A-Za-z_]\w*(?:::~?[A-Za-z_]\w*)?)\s*\(", line)
        if (
            before[index] == 0
            and match
            and ";" not in line
            and not line.startswith((" ", "\t", "}", "//", "#"))
        ):
            brace = index
            while brace < len(lines) and after[brace] == 0 and "{" not in lines[brace]:
                brace += 1
            if brace < len(lines) and "{" in lines[brace] and after[brace] > 0:
                end = brace
                while end < len(lines) and after[end] > 0:
                    end += 1
                yield match.group(1).split("::")[-1], index + 1, "\n".join(lines[index : end + 1])
                index = end + 1
                continue
        index += 1


def emission_findings_of_text(relative, text):
    found = []
    for name, number, body in functions_defining(text):
        if not re.match(r"set[A-Z_]", name) or "QCPEmissionScope" in body:
            continue
        if not re.search(r"\b(qcpEmit\w*\s*\(|Q_EMIT\b)", body):
            continue
        if (relative, name) in EMISSION_ALLOWED:
            continue
        found.append(
            f"{relative}:{number}: {name} delivers a signal without opening a QCPEmissionScope "
            f"first: the slot runs before the setter is done with this object"
        )
    return found


def emission_findings(root):
    found = []
    for directory in EMISSION_ROOTS:
        for path in sorted((root / directory).rglob("*.cpp")):
            found += emission_findings_of_text(path.relative_to(root).as_posix(), path.read_text())
    return found


def emission_self_test():
    failed = []
    for snippet, expected in EMISSION_SELF_TEST:
        got = len(emission_findings_of_text("src/plottables/a.cpp", snippet))
        if got != expected:
            failed.append(
                f"{snippet.splitlines()[0]!r}: expected {expected} finding(s), got {got}"
            )
    return failed


LEAVE_FUNNEL = "src/layout.cpp"
# Allowed by enclosing function, never by line text: a second call in the same file does not slip
# through, and the funnel is the only insertion door that leaves another layout.
LEAVE_ALLOWED = {
    ("src/layout.cpp", "leaveLayoutOf", "its own definition"),
    ("src/layout.cpp", "leavePreviousLayout", "the one door"),
    ("src/layout.cpp", "~QCPLayoutElement", "a destructor leaving its parent"),
    ("src/layoutelements/layoutelement-axisrect.cpp", "~QCPAxisRect", "a destructor leaving its parent"),
}
LEAVE_SELF_TEST = (
    ("src/layout.cpp", "    leaveLayoutOf(element);", 1),
    ("src/layout.cpp",
     "void QCPLayout::leavePreviousLayout(QCPLayoutElement* element)\n"
     "{\n"
     "    leaveLayoutOf(element);\n"
     "}\n", 0),
    ("src/layout.cpp",
     "void QCPLayout::leavePreviousLayout(QCPLayoutElement* element)\n"
     "{\n"
     "    leaveLayoutOf(element);\n"
     "}\n"
     "\n"
     "void QCPLayout::anotherDoor(QCPLayoutElement* element)\n"
     "{\n"
     "    leaveLayoutOf(element);\n"
     "}\n", 1),
    ("src/layout.cpp", "void QCPLayoutElement::leaveLayoutOf(QCPLayoutElement* element)", 0),
    ("src/layoutelements/layoutelement-axisrect.cpp",
     "void QCPAxisRect::~QCPAxisRect()\n{\n    leaveLayoutOf(this);\n}\n", 0),
    ("src/plottables/a.cpp", "    leaveLayoutOf(added);", 1),
    ("src/layout.cpp", "void anotherDoor(QCPLayoutElement* element)\n"
                       "{\n"
                       "    leaveLayoutOf(element);\n"
                       "}\n", 1),
    # A qualified call is a call: only a return type before the name makes a declaration.
    ("src/plottables/a.cpp", "    QCPLayoutElement::leaveLayoutOf(element);", 1),
    ("src/layout.cpp",
     "void anotherDoor(QCPLayoutElement* element)\n"
     "{\n"
     "    QCPLayoutElement::leaveLayoutOf(element);\n"
     "}\n", 1),
    # A whole definition on one line is not a call, and its body neither.
    ("src/plottables/a.cpp",
     "void QCPLayoutElement::leaveLayoutOf(QCPLayoutElement* element) { leaveLayoutOf(element); }",
     0),
    # A statement in front of the call does not make it a declaration: only a return type does.
    ("src/plottables/a.cpp", "    if (e) leaveLayoutOf(e);", 1),
    ("src/plottables/a.cpp", "    else leaveLayoutOf(e);", 1),
    ("src/plottables/a.cpp", "    return leaveLayoutOf(e);", 1),
    ("src/plottables/a.cpp", "    co_return leaveLayoutOf(e);", 1),
    ("src/plottables/a.cpp", "    co_await leaveLayoutOf(e);", 1),
    ("src/plottables/a.cpp", "    co_yield leaveLayoutOf(e);", 1),
    # A whole definition on one line whose body calls the funnel is a call, not a declaration.
    ("src/plottables/a.cpp", "void QCPFoo::bar(QCPLayoutElement* x) { leaveLayoutOf(x); }", 1),
)

# A line declares or defines the funnel when a return type, and the space that separates it from the
# name, come first: "void QCPLayoutElement::leaveLayoutOf(...)" does, "QCPLayoutElement::leaveLayoutOf(x)"
# and every statement in front of a call do not.
LEAVE_DECLARATION = re.compile(
    r"^(?:static\s+)?(?P<type>[A-Za-z_]\w*(?:::\w+)*)(?:\s*<[^(){};]*>)?[\s*&]+"
    r"(?:[A-Za-z_]\w*::)*leaveLayoutOf\s*\("
)
LEAVE_STATEMENT_KEYWORDS = {
    "if", "else", "for", "while", "do", "switch", "case", "default", "return", "throw",
    "co_return", "co_await", "co_yield", "new", "delete", "sizeof", "and", "or", "not",
}


def declares_leave_layout_of(code):
    match = LEAVE_DECLARATION.match(code)
    return match is not None and match.group("type") not in LEAVE_STATEMENT_KEYWORDS


def leave_findings_of_text(relative, text):
    allowed = { (file, name) for file, name, _why in LEAVE_ALLOWED }
    owner = {}
    for name, first_line, body in functions_defining(text):
        for offset in range(len(body.splitlines())):
            owner[first_line + offset] = name
    found = []
    for number, line in enumerate(text.splitlines(), 1):
        code = line.strip()
        if "leaveLayoutOf(" not in code or code.startswith(("//", "*", "/*", "#")):
            continue
        if declares_leave_layout_of(code):
            continue
        if owner.get(number) is not None and (relative, owner[number]) in allowed:
            continue
        found.append(
            f"{relative}:{number}: leaveLayoutOf() outside QCPLayout::leavePreviousLayout: "
            f"an insertion path takes an element in through that one door, which leaves the "
            f"layout it came from before the caller writes anything"
        )
    return found


def leave_findings(root):
    return [
        finding
        for suffix in ("*.cpp", "*.h")
        for path in sorted((root / "src").rglob(suffix))
        for finding in leave_findings_of_text(path.relative_to(root).as_posix(), path.read_text())
    ]


def leave_self_test():
    failed = []
    for relative, snippet, expected in LEAVE_SELF_TEST:
        got = len(leave_findings_of_text(relative, snippet))
        if got != expected:
            failed.append(f"{relative}: {snippet!r}: expected {expected} finding(s), got {got}")
    return failed


# A part the plot owns leaves through remove() or retire(): a plain `delete` of one unlists it with
# nothing announced and, inside an operation, frees it under the pass still reading it. The rule reads
# the class hierarchy, so it knows a part by what it derives from rather than by a list of names.
PLAIN_DELETE_PARTS = (
    "QCPLayerable",
    "QCPPlottable",
    "QCPItem",
    "QCPAxisBase",
    "QCPLayer",
    "QCPPlottableGroup",
    "QCPLayoutElement",
)
PLAIN_DELETE_SKIPPED = ("src/retire.cpp",)
CLASS_DECLARATION = re.compile(
    r"\b(?:class|struct)\s+(?:QCP_LIB_DECL\s+)?(\w+)\s*(?::([^;{]*))?\{"
)
DELETE_STATEMENT = re.compile(r"\bdelete(?!Later)\s+([^;]+);")
DECLARED_POINTER = re.compile(r"\b(QCP\w+)\s*(?:const\s*)?\*\s*(?:const\s+)?(\w+)\b")
ASSIGNED_PART = re.compile(r"\b(\w+)\s*=\s*new\s+(QCP\w+)\b")
# A part held through a smart pointer: QPointer<QCPLayoutElement> element, qcp::HandleFor<QCPAxis>
# axis, QCPHandle<QCPLayer> layer. `delete element.data()` is a plain delete like any other.
WRAPPED_POINTER = re.compile(
    r"\b(?:QPointer|(?:qcp::)?QCPHandle|(?:qcp::)?HandleFor)\s*<\s*(QCP\w+)\s*>\s*(\w+)"
)
# Allowed by enclosing function, never by line: a second delete in the same function is still
# reported. Both are a destructor's own teardown, which frees what it owns together with itself.
PLAIN_DELETE_ALLOWED = {
    ("src/layoutelements/area.cpp", "destroyInsetLayout"): "the destructors' helper: an area's inset "
    "layout is freed with the area, not removed from it",
    ("src/polar/polar-area.cpp", "freeRadialAxisOnTeardown"): "the destructor's own free: only "
    "removeRadialAxisRaw's teardown branch reaches it, and goingAway() is read before the free",
    ("src/core.cpp", "drainRetired"): "the plot's last drain: it frees what it retired and Qt has not, "
    "and skips an object whose own deferred delete already started",
    ("src/core.cpp", "deleteLooseElements"): "~QCustomPlot's pass over elements no layout holds: the "
    "plot is dying, so nothing is announceable and no pass can still read them",
    ("src/layoutelements/layoutelement-colorscale.cpp", "QCPColorScale"): "the "
    "constructor's own free: the scale's private axis rect could not be built on a dying plot, and "
    "the scale owns it the way an area owns its inset layout",
}
PLAIN_DELETE_SELF_TEST = (
    (
        "src/plottables/a.cpp",
        "void QCPGraph::drop()\n{\n    QCPLayer* band = layer();\n    delete band;\n}\n",
        1,
    ),
    (
        "src/plottables/a.cpp",
        "void QCPGraph::drop()\n{\n    QCPLayer* band = layer();\n    deleteLater(band);\n}\n",
        0,
    ),
    (
        "src/plottables/a.cpp",
        "void QCPGraph::drop()\n{\n    QCPPainter* painter = new QCPPainter;\n    delete painter;\n}\n",
        0,
    ),
    (
        "src/plottables/a.cpp",
        "QCPGraph::~QCPGraph()\n{\n    QCPLayoutInset* mInsetLayout = insetLayout();\n"
        "    delete mInsetLayout;\n}\n",
        0,
    ),
    (
        "src/plottables/a.cpp",
        "void QCPGraph::drop()\n{\n    QCPLayoutInset* inset = insetLayout();\n"
        "    delete inset;\n}\n",
        1,
    ),
    (
        "src/plottables/a.cpp",
        "void QCPGraph::drop()\n{\n    QCPGraph* other = sibling();\n"
        "    delete other; // a graph is a plottable\n}\n",
        1,
    ),
    (
        "src/plottables/a.cpp",
        "void QCPGraph::drop()\n{\n    QPointer<QCPLayoutElement> element = loose();\n"
        "    delete element.data();\n}\n",
        1,
    ),
    (
        "src/plottables/a.cpp",
        "void QCPGraph::drop()\n{\n    qcp::HandleFor<QCPLayer> layer = ownLayer();\n"
        "    delete layer.data();\n}\n",
        1,
    ),
)


def part_classes(root):
    """Every class in the library that is a plot part: a layerable, or a layout element."""
    parents = {}
    code = header_code(root)
    for match in CLASS_DECLARATION.finditer(code):
        parents.setdefault(match.group(1), set()).update(
            re.findall(r"QCP\w+", match.group(2) or "")
        )
    parts = set(PLAIN_DELETE_PARTS)
    while True:
        grown = {name for name, bases in parents.items() if bases & parts} - parts
        if not grown:
            return parts
        parts |= grown


def header_code(root):
    state = {"block": False}
    lines = []
    for path in sorted((root / "src").rglob("*.h")):
        for line in path.read_text(errors="replace").splitlines():
            lines.append(code_of(line, state))
    return "\n".join(lines)


def declared_parts(text, parts):
    """The part types each name is declared with in \\a text."""
    found = {}
    for pattern in (DECLARED_POINTER, WRAPPED_POINTER):
        for match in pattern.finditer(text):
            if match.group(1) in parts:
                found.setdefault(match.group(2), set()).add(match.group(1))
    for match in ASSIGNED_PART.finditer(text):
        if match.group(2) in parts:
            found.setdefault(match.group(1), set()).add(match.group(2))
    return found


def plain_delete_findings_of_text(relative, text, parts, header_text=""):
    if relative in PLAIN_DELETE_SKIPPED:
        return []
    declared = declared_parts(text + "\n" + header_text, parts)
    found = []
    for name, number, body in functions_defining(text):
        if name.startswith("~") or (relative, name) in PLAIN_DELETE_ALLOWED:
            continue
        state = {"block": False}
        for offset, raw in enumerate(body.splitlines()):
            for match in DELETE_STATEMENT.finditer(code_of(raw, state)):
                operand = re.sub(r"\.(?:get|data)\(\)$", "", match.group(1).strip())
                named = operand.split("(")[0].split(".")[-1].split("->")[-1]
                if not declared.get(named):
                    continue
                found.append(
                    f"{relative}:{number + offset}: delete {operand}: a "
                    f"{', '.join(sorted(declared[named]))} is a plot part, so it leaves through "
                    f"remove() or retire()"
                )
    return found


def plain_delete_findings(root):
    parts = part_classes(root)
    found = []
    for path in sorted((root / "src").rglob("*.cpp")):
        header = path.with_suffix(".h")
        found += plain_delete_findings_of_text(
            path.relative_to(root).as_posix(),
            path.read_text(errors="replace"),
            parts,
            header.read_text(errors="replace") if header.exists() else "",
        )
    return found


def plain_delete_self_test(root):
    parts = part_classes(root)
    failed = []
    for relative, snippet, expected in PLAIN_DELETE_SELF_TEST:
        got = len(plain_delete_findings_of_text(relative, snippet, parts))
        if got != expected:
            failed.append(f"{relative}: {snippet!r}: expected {expected} finding(s), got {got}")
    return failed


def sources(root):
    for name in ROOTS:
        for path in sorted((root / name).rglob("*")):
            if path.suffix in SUFFIXES and path.is_file():
                yield path


def allowed(relative, line):
    return any(relative == file and line == text for file, text, _reason in EXCEPTIONS)


def code_of(line, state):
    """The code of \a line: comments dropped, the inside of a literal blanked.

    Only parentheses in code count, so a "(" a literal or a comment holds does not keep a statement
    open. \a state carries the block comment that spans lines.
    """
    out = []
    index = 0
    while index < len(line):
        if state["block"]:
            end = line.find("*/", index)
            if end < 0:
                return "".join(out)
            state["block"] = False
            index = end + 2
            continue
        if line.startswith("//", index):
            return "".join(out)
        if line.startswith("/*", index):
            state["block"] = True
            index += 2
            continue
        char = line[index]
        if char in "\"'":
            index += 1
            while index < len(line) and line[index] != char:
                index += 2 if line[index] == "\\" else 1
            index += 1
            out.append(char * 2)
            continue
        out.append(char)
        index += 1
    return "".join(out)


def statement_spans(text):
    """Each statement as (first line, last line, its text on one line).

    A call the formatter split over several lines is one statement: a pattern that expects its
    argument in one piece still sees it, the report names the line the call starts on, and the raw
    text can be read over the same span.
    """
    state = {"block": False}
    buffer = []
    depth = 0
    number = 0
    last = 0
    for index, line in enumerate(text.splitlines()):
        if not buffer:
            number = index + 1
        last = index + 1
        buffer.append(line.strip())
        code = code_of(line, state)
        depth = max(depth + code.count("(") - code.count(")"), 0)
        if depth > 0:
            continue
        yield number, last, " ".join(buffer)
        buffer = []
    if buffer:
        yield number, last, " ".join(buffer)


def statements(text):
    """Each statement as (first line number, its text on one line)."""
    for number, _, joined in statement_spans(text):
        yield number, joined


def hits(root):
    for path in sources(root):
        relative = path.relative_to(root).as_posix()
        if relative in SKIPPED:
            continue
        for number, text in statements(path.read_text()):
            if any(re.search(pattern, text) for pattern in PATTERNS):
                if not allowed(relative, text):
                    yield f"{relative}:{number}: {text}"


# A comment gives a reason, not the number of the review finding behind it: nobody can look that up.
# L1 and L2 are the levels of the resampling pipeline, no labels.
LABEL = re.compile(
    r"\b(?:Opus|Sonnet|opencode|[Mm]istral)\b"
    r"|\b(?:decision|ruling|milestone|[Tt]ask|pre-flight) (?:[A-Z]-?)?\d"
    r"|(?<![\w.-])(?!X11)(?:[A-KM-Z]\d{1,2}|[A-Z]-\d{1,2})[a-z]?\b"
    r"|(?<![\w.-])\d[ij]\b"
)
LABEL_COMMENTS = {
    ".h": r"//[^\n]*|/\*.*?\*/",
    ".cpp": r"//[^\n]*|/\*.*?\*/",
    ".py": r"#[^\n]*|\"\"\".*?\"\"\"",
    ".xml": r"<!--.*?-->",
}
LABEL_EXCEPTIONS = (
    ("src/painting/line-extruder.cpp", "K-1", "arithmetic: a segment of K points"),
    ("src/painting/line-extruder.cpp", "K-2", "arithmetic: a segment of K points"),
)
LABEL_SELF_TEST = (
    (".h", "int a; // the raw axes, for the hot paths (K8)", 1),
    (".h", "/* I4/C1: the source refuses\n   a shape (opencode I-2) */", 4),
    (".cpp", "// fitted once per link (decision 13), as 4i R-2 asks", 3),
    (".cpp", "// the L1/L2 cache of the 2.x widget, in C++23 and 2D, on X11", 0),
    (".cpp", 'QKeySequence("F5"); int K8 = 0;', 0),
    (".py", '\"\"\"Task 2: the example runs.\"\"\"\nR1 = 2', 1),
    (".xml", '<a name="K8"/> <!-- keywords (ruling 6) -->', 1),
)


def labels_in(text, suffix):
    """Yield (line, label) for each review label in a comment."""
    for comment in re.finditer(LABEL_COMMENTS[suffix], text, re.S):
        for label in LABEL.finditer(comment[0]):
            yield text.count("\n", 0, comment.start() + label.start()) + 1, label[0]


def label_findings(root):
    allowed = {(file, label) for file, label, _ in LABEL_EXCEPTIONS}
    files = (path for top in ("src", "python") for path in sorted((root / top).rglob("*")))
    return [
        f"{relative}:{line}: review label in a comment: {label}"
        for path in files
        if path.suffix in LABEL_COMMENTS
        for relative in [path.relative_to(root).as_posix()]
        for line, label in labels_in(path.read_text(encoding="utf-8"), path.suffix)
        if (relative, label) not in allowed
    ]


def label_self_test():
    found = ((text, expected, len(list(labels_in(text, suffix)))) for suffix, text, expected in LABEL_SELF_TEST)
    return [f"{text!r}: expected {expected} label(s), got {got}" for text, expected, got in found if got != expected]


def matched(text):
    return any(
        re.search(pattern, statement)
        for _, statement in statements(text)
        for pattern in PATTERNS
    )


def self_test(root):
    failed = [
        f"{line!r}: expected {expected}, got {matched(line)}"
        for line, expected in SELF_TEST
        if matched(line) is not expected
    ]
    failed += [
        f"{text!r}: expected {expected} statement(s), got {len(list(statements(text)))}"
        for text, expected in JOIN_TEST
        if len(list(statements(text))) != expected
    ]
    failed += teardown_self_test()
    failed += dying_self_test()
    failed += handle_self_test()
    failed += emission_self_test()
    failed += leave_self_test()
    failed += plain_delete_self_test(root)
    failed += label_self_test()
    print("\n".join(failed))
    checks = (
        len(SELF_TEST)
        + len(JOIN_TEST)
        + len(TEARDOWN_SELF_TEST)
        + len(TEARDOWN_FAMILY_SELF_TEST)
        + len(DYING_SELF_TEST)
        + DYING_STRUCTURE_CHECKS
        + len(HANDLE_SELF_TEST)
        + len(EMISSION_SELF_TEST)
        + len(LEAVE_SELF_TEST)
        + len(PLAIN_DELETE_SELF_TEST)
        + len(LABEL_SELF_TEST)
        + 2
    )
    print(f"{len(failed)} of {checks} self-test line(s) wrong")
    return 1 if failed else 0


def main(argv):
    if len(argv) > 1 and argv[1] == "--self-test":
        return self_test(Path(argv[2]) if len(argv) > 2 else Path(__file__).resolve().parents[1])
    if len(argv) > 1 and argv[1] == "--dying":
        failures = dying_self_test()
        print("\n".join(failures))
        print(
            f"{len(failures)} of {len(DYING_SELF_TEST) + DYING_STRUCTURE_CHECKS} "
            f"dying self-test line(s) wrong"
        )
        root = Path(argv[2] if len(argv) > 2 else ".")
        found = dying_findings(root)
        print("\n".join(found))
        print(f"{len(found)} hand-written dying check(s) in src")
        parts = part_handle_findings(root)
        print("\n".join(parts))
        print(f"{len(parts)} part-handle owner(s) without a parts-freed window")
        handles = hand_written_handle_findings(root)
        handle_failures = handle_self_test() + emission_self_test()
        print("\n".join(handle_failures))
        print(f"{len(handle_failures)} of {len(HANDLE_SELF_TEST) + 2} handle self-test line(s) wrong")
        print("\n".join(handles))
        print(f"{len(handles)} hand-written handle read(s) in src")
        return 1 if found or failures or parts or handles or handle_failures else 0
    if len(argv) > 1 and argv[1] == "--teardown":
        failures = teardown_self_test()
        print("\n".join(failures))
        print(
            f"{len(failures)} of "
            f"{len(TEARDOWN_SELF_TEST) + len(TEARDOWN_FAMILY_SELF_TEST)} teardown self-test "
            f"line(s) wrong"
        )
        root = Path(argv[2] if len(argv) > 2 else ".")
        found = teardown_findings(root)
        print("\n".join(found))
        print(f"{len(found)} teardown finding(s) in src and the table")
        return 1 if found or failures else 0
    root = Path(argv[1] if len(argv) > 1 else ".")
    wrong_self_tests = self_test(root)  # a rule that no longer matches finds nothing, and looks clean
    found = list(hits(root))
    print("\n".join(found))
    print(f"{len(found)} 2.x idiom(s) in {', '.join(ROOTS)}")
    teardown = teardown_findings(root)
    print("\n".join(teardown))
    print(f"{len(teardown)} teardown finding(s) in src and the table")
    dying = dying_findings(root)
    print("\n".join(dying))
    print(f"{len(dying)} hand-written dying check(s) in src")
    parts = part_handle_findings(root)
    print("\n".join(parts))
    print(f"{len(parts)} part-handle owner(s) without a parts-freed window")
    handles = hand_written_handle_findings(root)
    print("\n".join(handles))
    print(f"{len(handles)} hand-written handle read(s) in src")
    emissions = emission_findings(root)
    print("\n".join(emissions))
    print(f"{len(emissions)} setter(s) that deliver without an emission scope")
    leaves = leave_findings(root)
    print("\n".join(leaves))
    print(f"{len(leaves)} insertion path(s) that release an element outside the one door")
    deletes = plain_delete_findings(root)
    print("\n".join(deletes))
    print(f"{len(deletes)} plain delete(s) of a plot part in src")
    labels = label_findings(root)
    print("\n".join(labels))
    print(f"{len(labels)} review label(s) in the comments of src and python")
    return (
        1
        if wrong_self_tests
        or found
        or teardown
        or dying
        or parts
        or handles
        or emissions
        or leaves
        or deletes
        or labels
        else 0
    )


if __name__ == "__main__":
    sys.exit(main(sys.argv))
