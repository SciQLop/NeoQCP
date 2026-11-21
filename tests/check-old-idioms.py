"""Keep the 2.x idioms out of the examples and the snippets.

The patterns are the calls the 3.0 API replaced. The exceptions are layout-owned elements the migration
keeps on purpose: each one is (file, pattern on the line, reason), so the list reads as data.

Run from the repository root: python3 tests/check-old-idioms.py [root]
"""

import re
import sys
from pathlib import Path

ROOTS = ("examples", "docs/snippets")
SKIPPED = ("docs/snippets/migrating.cpp",)
SUFFIXES = (".cpp", ".h", ".hpp")

PATTERNS = (
    r"\baddGraph\b",
    r"->graph\(",
    r"\baddPlottable\(",
    r"\baddItem\(",
    r"\bnew (?:QCPAxisRect|QCPColorScale|QCPTextElement|QCPGraph|QCPItem\w+)\b",
)

EXCEPTIONS = (
    (
        "examples/plots/mainwindow.cpp",
        r"\bnew QCPAxisRect\b",
        "AdvancedAxes is about nesting rects in a layout by hand: one wide rect over two sub-rects.",
    ),
    (
        "docs/snippets/concepts.cpp",
        r"\bnew QCPTextElement\b",
        "the anatomy snippet teaches layout elements, so the title is written as one.",
    ),
    (
        "docs/snippets/layout.cpp",
        r"\bnew QCPTextElement\b",
        "a legend title has no call of its own yet (examples-findings row 23).",
    ),
    (
        "docs/snippets/layout.cpp",
        r"\bnew QCPAxisRect\b",
        "the two rects sit in a nested QCPLayoutGrid, which the plot's cell API cannot address.",
    ),
    (
        "docs/snippets/layout.cpp",
        r"\bnew QCPColorScale\b",
        "the snippet shows a scale in a cell of its own; the rect's scale keeps the bar in its margin.",
    ),
)


def sources(root):
    for name in ROOTS:
        for path in sorted((root / name).rglob("*")):
            if path.suffix in SUFFIXES and path.is_file():
                yield path


def allowed(path, line, root):
    relative = Path(path).relative_to(root).as_posix()
    return any(
        relative == file and re.search(pattern, line)
        for file, pattern, _reason in EXCEPTIONS
    )


def hits(root):
    for path in sources(root):
        relative = path.relative_to(root).as_posix()
        if relative in SKIPPED:
            continue
        for number, line in enumerate(path.read_text().splitlines(), start=1):
            if any(re.search(pattern, line) for pattern in PATTERNS):
                if not allowed(path, line, root):
                    yield f"{relative}:{number}: {line.strip()}"


def main(argv):
    root = Path(argv[1] if len(argv) > 1 else ".")
    found = list(hits(root))
    print("\n".join(found))
    print(f"{len(found)} 2.x idiom(s) in {', '.join(ROOTS)}")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
