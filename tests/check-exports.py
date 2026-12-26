#!/usr/bin/env python3
"""A class users can reach must be exported: a shared build on Windows hides everything else.

Usage: check-exports.py <source root>

Lists each class of a header that has a part in a .cpp file, or a Q_OBJECT, and no QCP_LIB_DECL. The headers of
INTERNAL are not for users: nothing in them is exported.

Lists also each friend declaration without the QCP_LIB_DECL its function has: MSVC refuses the exported
declaration when it comes after the friend one. A qualified friend (qcp::detail::f) was declared before.
"""
import pathlib
import re
import sys

INTERNAL = {
    'axis/axis.h': {'QCPAxisPainterPrivate'},
    'axis/labelpainter.h': {'QCPLabelPainterPrivate'},
    'coords.h': {'Snapshot', 'Axis', 'Cartesian', 'Polar'},  # of QCPTransform
    'datasource/numeric-ranges.h': {'QCPRawColumn'},
    'layoutelements/axisrect-grid.h': None,
    'layoutelements/layoutelement-colorscale.h': {'QCPColorScaleAxisRectPrivate'},
    'painting/colormap-renderer.h': None,
    'painting/command-replay-rhi.h': None,
    'painting/contour-overlay.h': {'QCPContourOverlay'},
    'painting/draw-commands.h': None,
    'painting/grid-rhi-layer.h': None,
    'painting/plottable-rhi-layer.h': None,
    'painting/raster-fallback.h': None,
    'painting/scatter-rhi-layer.h': None,
    'plottables/graph-fill.h': None,
    'plottables/plottable-color-mapper.h': None,
    'signal-delivery.h': None,
    'spatial-index.h': None,
}
CLASS = re.compile(r'^(template\s*<[^;{]*>\s*)?(?:class|struct)\s+(QCP_LIB_DECL\s+)?(\w+)(?:\s+final)?\s*(?::[^;{]*)?\{', re.M)
EXPORTED_FUNCTION = re.compile(r'^(?:\[\[nodiscard\]\]\s*)?QCP_LIB_DECL\s+[\w:<>*& ]+?\b(\w+)\(', re.M)
FRIEND = re.compile(r'\bfriend\s+(?!QCP_LIB_DECL)[\w:<>]+[*&]?\s+(\w+)\(')
COMMENT = re.compile(r'//[^\n]*|/\*.*?\*/', re.S)


def body_of(text, start):
    depth, end = 1, start
    while depth and end < len(text):
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[start:end]


def is_internal(header, name):
    names = INTERNAL.get(header, set())
    return names is None or name in names


def unexported(src):
    sources = '\n'.join(COMMENT.sub('', path.read_text()) for path in src.rglob('*.cpp'))
    for path in sorted(src.rglob('*.h')):
        text = COMMENT.sub('', path.read_text())
        header = path.relative_to(src).as_posix()
        for found in CLASS.finditer(text):
            template, exported, name = found.groups()
            if template or exported or is_internal(header, name):
                continue
            if 'Q_OBJECT' in body_of(text, found.end()) or re.search(rf'\b{name}::~?\w+[^;]*?\(', sources):
                yield f'src/{header}: {name}'


def mismatched_friends(src):
    headers = {path: COMMENT.sub('', path.read_text()) for path in sorted(src.rglob('*.h'))}
    exported = {name for text in headers.values() for name in EXPORTED_FUNCTION.findall(text)}
    for path, text in headers.items():
        for name in FRIEND.findall(text):
            if name in exported:
                yield f'src/{path.relative_to(src).as_posix()}: friend {name}()'


if __name__ == '__main__':
    src = pathlib.Path(sys.argv[1]) / 'src'
    missing = [*unexported(src), *mismatched_friends(src)]
    print('\n'.join(missing))
    print(f'{len(missing)} declaration(s) without the QCP_LIB_DECL they need')
    sys.exit(bool(missing))
