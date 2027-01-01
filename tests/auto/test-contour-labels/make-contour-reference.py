"""Writes contour-reference.h: the lines and the areas contourpy, matplotlib's tracer, finds in a few small grids, and
the automatic levels of matplotlib.

Usage: python make-contour-reference.py > contour-reference.h   (needs numpy, contourpy and matplotlib)
"""
import contourpy
import matplotlib.pyplot as plt
import numpy as np


def hills(x, y):
    return np.sin(1.3 * x) * np.cos(0.9 * y) + 0.1 * x * y


def grids():
    x, y = np.linspace(0, 4, 20), np.linspace(-1, 3, 15)
    smooth = hills(*np.meshgrid(x, y))
    yield "smooth", x, y, smooth, [-0.5, -0.1, 0.3, 0.7, 1.1]
    uneven = np.array([0, 0.1, 0.5, 0.6, 1.5, 2, 2.2, 3.5, 4])
    yield "uneven", uneven, y, hills(*np.meshgrid(uneven, y)), [-0.3, 0.2, 0.9]
    holes = smooth.copy()
    holes[3, 5] = holes[3, 6] = holes[9, 12] = holes[0, 0] = np.nan
    yield "holes", x, y, holes, [-0.1, 0.3, 0.7]
    small = np.arange(6.0)
    chess = np.add.outer(np.arange(6), np.arange(6)) % 2 + 0.1 * np.outer(np.arange(6), np.arange(6) % 3)
    yield "saddles", small, small, chess, [0.45, 0.8, 1.05]
    steps = np.clip(np.add.outer(np.arange(6), np.arange(6)) // 3, 0, 2).astype(float)
    yield "plateaus", small, small, steps, [0.5, 1.0, 1.5]


def numbers(values):
    return ", ".join("qQNaN()" if np.isnan(v) else repr(float(v)) for v in values)


def moments(polygons, offsets):
    """The area of polygons with holes, and the integrals of x and y over it."""
    total = np.zeros(3)
    for points, ends in zip(polygons, offsets):
        for a, b in zip(ends[:-1], ends[1:]):
            x, y = points[a:b].T
            x1, y1 = np.roll(x, -1), np.roll(y, -1)
            turn = x * y1 - x1 * y
            total += np.array([turn.sum() / 2, ((x + x1) * turn).sum() / 6, ((y + y1) * turn).sum() / 6])
    return total


def automatic_levels():
    for low, high, count in [(-1.3, 2.2, 7), (0, 1, 7), (0, 1, 4), (3.2, 1e5, 10), (1000.01, 1000.09, 7), (-5e-9, 2e-9, 5)]:
        levels = plt.contourf(np.array([[low, high], [low, high]]), count).levels
        yield low, high, count, levels


print("// Made by make-contour-reference.py with contourpy " + contourpy.__version__ + ": do not edit.")
print("#pragma once\n#include <QtNumeric>\n#include <vector>\n")
print("//! z holds the rows of one x after the other. A line is x, y, x, y, ...")
print("struct ContourReference\n{\n    const char* name;\n    std::vector<double> x, y, z, levels;")
print("    std::vector<std::vector<std::vector<double>>> lines; //!< of each level")
print("    //! Between each level and the next: the area, then the integrals of x and of y over it.")
print("    std::vector<std::vector<double>> areas;\n};\n")
print("struct LevelsReference\n{\n    double lower, upper;\n    int count;\n    std::vector<double> levels;\n};\n")
print("inline const std::vector<LevelsReference> kLevelsReferences {")
for low, high, count, levels in automatic_levels():
    print(f"    {{ {low!r}, {high!r}, {count}, {{ {numbers(levels)} }} }},")
print("};\n")
print("inline const std::vector<ContourReference> kContourReferences {")
for name, x, y, z, levels in grids():
    generator = contourpy.contour_generator(x, y, np.ma.masked_invalid(z), name="serial",
                                            corner_mask=True, line_type="Separate")
    print(f'    {{ "{name}",\n      {{ {numbers(x)} }},\n      {{ {numbers(y)} }},\n'
          f"      {{ {numbers(z.T.ravel())} }},\n      {{ {numbers(levels)} }},\n      {{")
    for level in levels:
        lines = ", ".join("{ " + numbers(line.ravel()) + " }" for line in generator.lines(level))
        print(f"        {{ {lines} }},")
    print("      },\n      {")
    filler = contourpy.contour_generator(x, y, np.ma.masked_invalid(z), name="serial", corner_mask=True,
                                         fill_type="OuterOffset")
    for lower, upper in zip(levels[:-1], levels[1:]):
        print(f"        {{ {numbers(moments(*filler.filled(lower, upper)))} }},")
    print("      } },")
print("};")
