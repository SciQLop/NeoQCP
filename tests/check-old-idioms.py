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
    r"\bnew (?:QCPAxisRect|QCPColorScale|QCPTextElement|QCPGraph|QCPItem\w+)\b",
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
    # A part handle has no implicit conversion to its part: a dereference or a pass to a raw setter
    # is the 2.x spelling.
    r"\*\s*[\w.>\-]*\b(?:data|dataSource|histogram|selectionDecorator|interface1D)\(\)",
    r"\bset(?:Data|DataSource)\(\s*[\w.>\-]*\b(?:data|dataSource)\(\)",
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


def hits(root):
    for path in sources(root):
        relative = path.relative_to(root).as_posix()
        if relative in SKIPPED:
            continue
        for number, line in enumerate(path.read_text().splitlines(), start=1):
            stripped = line.strip()
            if any(re.search(pattern, stripped) for pattern in PATTERNS):
                if not allowed(relative, stripped):
                    yield f"{relative}:{number}: {stripped}"


def main(argv):
    root = Path(argv[1] if len(argv) > 1 else ".")
    found = list(hits(root))
    print("\n".join(found))
    print(f"{len(found)} 2.x idiom(s) in {', '.join(ROOTS)}")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
