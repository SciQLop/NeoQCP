"""Writes triangle-reference.h: the triangles, contour lines and areas that matplotlib finds between a few points.

Usage: python make-triangle-reference.py > triangle-reference.h   (needs numpy and matplotlib)
"""
import matplotlib
import numpy as np
from matplotlib import _tri
from matplotlib.tri import Triangulation


def hills(x, y):
    return np.sin(1.3 * x) * np.cos(0.9 * y) + 0.1 * x * y


def cases():
    random = np.random.default_rng(1)
    x, y = random.uniform(0, 4, 90), random.uniform(-1, 3, 90)
    yield "scattered", x, y, hills(x, y), None, [-0.5, -0.1, 0.3, 0.7, 1.1]
    y = 1e-3 * y + 1e6
    yield "flat and far", x, y, hills(x, 1e3 * (y - 1e6)), None, [-0.3, 0.2, 0.9]
    turns = np.linspace(0, 2 * np.pi, 13)[:-1]
    ring = np.concatenate([np.outer(r, np.cos(turns)).ravel() for r in (1.0, 2.0)])
    rise = np.concatenate([np.outer(r, np.sin(turns)).ravel() for r in (1.0, 2.0)])
    triangles = [t for i in range(12) for t in ((i, 12 + i, 12 + (i + 1) % 12), (i, 12 + (i + 1) % 12, (i + 1) % 12))]
    yield "ring", ring, rise, hills(ring, rise), np.array(triangles), [-0.4, 0.0, 0.25]


def numbers(values):
    return ", ".join(repr(float(v)) for v in values)


def line_moments(lines):
    """The length of the lines, and the integrals of x and y along them."""
    total = np.zeros(3)
    for line in lines:
        step = np.hypot(*np.diff(line, axis=0).T)
        middle = (line[1:] + line[:-1]) / 2
        total += [step.sum(), (middle[:, 0] * step).sum(), (middle[:, 1] * step).sum()]
    return total


def area_moments(points, kinds):
    """The area of polygons with holes, and the integrals of x and y over it."""
    total = np.zeros(3)
    starts = [*np.flatnonzero(kinds == 1), len(kinds)]
    for a, b in zip(starts[:-1], starts[1:]):
        x, y = points[a:b].T
        x1, y1 = np.roll(x, -1), np.roll(y, -1)
        # From the first point: far from the origin the products would lose the area.
        u, v, u1, v1 = x - x[0], y - y[0], x1 - x[0], y1 - y[0]
        turn = u * v1 - u1 * v
        area = turn.sum() / 2
        total += [area, ((u + u1) * turn).sum() / 6 + area * x[0], ((v + v1) * turn).sum() / 6 + area * y[0]]
    return total


print("// Made by make-triangle-reference.py with matplotlib " + matplotlib.__version__ + ": do not edit.")
print("#pragma once\n#include <array>\n#include <vector>\n")
print("struct TriangleReference\n{\n    const char* name;\n    std::vector<double> x, y, z;\n    bool given; //!< not the Delaunay ones")
print("    std::vector<std::array<int, 3>> triangles;\n    std::vector<double> levels;")
print("    std::vector<std::vector<double>> lines; //!< of each level: the length, the integrals of x and of y along it")
print("    std::vector<std::vector<double>> areas; //!< between each level and the next: the area, the integrals over it\n};\n")
print("inline const std::vector<TriangleReference> kTriangleReferences {")
for name, x, y, z, triangles, levels in cases():
    mesh = Triangulation(x, y, triangles)
    tracer = _tri.TriContourGenerator(mesh.get_cpp_triangulation(), z)
    print(f'    {{ "{name}",\n      {{ {numbers(x)} }},\n      {{ {numbers(y)} }},\n      {{ {numbers(z)} }},')
    corners = ", ".join("{ %d, %d, %d }" % tuple(t) for t in mesh.triangles)
    print(f"      {str(triangles is not None).lower()},\n      {{ {{ {corners} }} }},\n      {{ {numbers(levels)} }},\n      {{")
    for level in levels:
        print(f"        {{ {numbers(line_moments(tracer.create_contour(level)[0]))} }},")
    print("      },\n      {")
    for lower, upper in zip(levels[:-1], levels[1:]):
        points, kinds = tracer.create_filled_contour(lower, upper)
        points, kinds = (points[0], kinds[0]) if isinstance(points, list) else (points, kinds)
        print(f"        {{ {numbers(area_moments(points, kinds))} }},")
    print("      } },")
print("};")
