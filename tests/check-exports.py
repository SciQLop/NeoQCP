#!/usr/bin/env python3
"""A class users can reach must be exported: a shared build on Windows hides everything else.

Usage: check-exports.py <source root>

Lists each class of a header that has a part in a .cpp file, or a Q_OBJECT, and no QCP_LIB_DECL. The headers of
INTERNAL are not for users: nothing in them is exported.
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


if __name__ == '__main__':
    missing = list(unexported(pathlib.Path(sys.argv[1]) / 'src'))
    print('\n'.join(missing))
    print(f'{len(missing)} class(es) users can reach without QCP_LIB_DECL')
    sys.exit(bool(missing))
