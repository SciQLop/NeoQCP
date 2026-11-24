"""Keep the 2.x idioms out of the examples and the snippets.

The patterns are the calls the 3.0 API replaced. The exceptions are layout-owned elements the migration
keeps on purpose: each one is (file, the exact line, reason), one entry per allowed line, so the list reads
as data and a new occurrence of the same call on another line is still reported.

Run from the repository root: python3 tests/check-old-idioms.py [root]
"""

import re
import sys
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
    # renderer is used through a reference.
    r"\bQCP(?:ItemPosition|ItemAnchor|SelectionDecorator|PlottableInterface1D|ColorMapData)\s*\*\s*\w+\s*=",
    r"\bQCP(?:MultiDataSource|DataSource2D|DataSource)\s*\*\s*\w+\s*=\s*[^;]*\bdataSource\(",
    r"\bQCP(?:MultiDataSource|DataSource2D|DataSource)\s*\*\s*\w+\s*=",
    r"\b(?:const\s+)?qcp::algo::Histogram1D\s*\*\s*\w+\s*=\s*[^;]*\bhistogram\(",
    r"\bQCP(?:Latex)?LabelRenderer\s*\*\s*\w+\s*=\s*[^;]*(?:defaultRenderer|instance|labelRenderer)\(",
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
    # 3.0 takes a handle where 2.x took a plot object: an argument unwrapped with get() is the 2.x
    # call spelled by hand, and one that still passes a raw pointer variable no longer compiles.
    # The argument of the named call, not a later .get() in a chain: at most one paren level.
    r"\b(?:setTheme|setSelectionRect|setCurrentLayer|setKeyAxis|setValueAxis|setSystem|removeLayer|removeAxis|removePlottable|removePlottableGroup|removeGraph|removeItem|hasPlottable|hasItem|linkTo|setScaleRatio|setAxisRect|setAxes|addGraph|addLayer|moveLayer|setRangeDragAxes|setRangeZoomAxes|addToLegend|removeFromLegend|addDependent|removeDependent|setPipelineScheduler|setArea|setClipArea|setClipAxisRect|setGraph|setPlottable|locateAtKey|append|insert|remove|contains|setBarsGroup|moveAbove|moveBelow|setColorScale|setDataPlottable|addMember|removeMember|addRadialAxis|removeRadialAxis|setRadialAxis|addItem|removeItem)\(\s*(?:[^;()]|\([^;()]*\)){0,80}\.get\(\)",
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
    ("const QCPMultiDataSource* source = line.dataSource();", True),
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
    ("customPlot->addLayer(\"overlay\", layer.get());", True),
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
    ("tracer->setGraph(graph.get());", True),
    ("tracer->setGraph(graph);", False),
    ("polar->addRadialAxis(axis.get());", True),
    ("grid->setRadialAxis(axis.get());", True),
    ("locator.setPlottable(graph.get());", True),
    ("layout->addElement(0, 0, std::unique_ptr<QCPLayoutElement>(cell.get()));", True),
    ("layout->addElement(0, 0, std::unique_ptr<QCPLegend>(customPlot->legend.get()));", True),
    ("legendRow->addElement(0, 0, customPlot->legend);", False),
    ("legend->addItem(std::unique_ptr<QCPLegendItem>(row.get()));", True),
    ("layout->addElement(0, 0, std::make_unique<QCPTextElement>(customPlot, \"a\"));", False),
    ("layout->remove(cell.get());", True),
    (
        "customPlot->plotLayout()->addElement(\n"
        "    0, 0, std::unique_ptr<QCPTextElement>(title.get()));",
        True,
    ),
    (
        "legend->addItem(\n" "    std::unique_ptr<QCPLegendItem>(row.get()));",
        True,
    ),
    (
        "customPlot->plotLayout()->addElement(0, 0, std::make_unique<QCPTextElement>(plot));",
        False,
    ),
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


def statements(text):
    """Each statement as (first line number, its text on one line).

    A call the formatter split over several lines is one statement: a pattern that expects its
    argument in one piece still sees it, and the report names the line the call starts on.
    """
    state = {"block": False}
    buffer = []
    depth = 0
    number = 0
    for index, line in enumerate(text.splitlines()):
        if not buffer:
            number = index + 1
        buffer.append(line.strip())
        code = code_of(line, state)
        depth = max(depth + code.count("(") - code.count(")"), 0)
        if depth > 0:
            continue
        yield number, " ".join(buffer)
        buffer = []
    if buffer:
        yield number, " ".join(buffer)


def hits(root):
    for path in sources(root):
        relative = path.relative_to(root).as_posix()
        if relative in SKIPPED:
            continue
        for number, text in statements(path.read_text()):
            if any(re.search(pattern, text) for pattern in PATTERNS):
                if not allowed(relative, text):
                    yield f"{relative}:{number}: {text}"


def matched(text):
    return any(
        re.search(pattern, statement)
        for _, statement in statements(text)
        for pattern in PATTERNS
    )


def self_test():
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
    print("\n".join(failed))
    print(f"{len(failed)} of {len(SELF_TEST) + len(JOIN_TEST)} self-test line(s) wrong")
    return 1 if failed else 0


def main(argv):
    if len(argv) > 1 and argv[1] == "--self-test":
        return self_test()
    root = Path(argv[1] if len(argv) > 1 else ".")
    found = list(hits(root))
    print("\n".join(found))
    print(f"{len(found)} 2.x idiom(s) in {', '.join(ROOTS)}")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
