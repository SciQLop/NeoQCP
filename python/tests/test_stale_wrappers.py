"""A QMetaObject wrapper registered at a NeoQCP object's address is left over from freed memory.

PySide 6.12 leaks the original class dict of a Python QObject subclass once its feature machinery (true_property,
snake_case) has touched the class. The dict's staticMetaObject wrapper outlives the class and the heap QMetaObject
the class freed, and stays registered at that address. A NeoQCP object later made there must neither go to Python as
that wrapper nor be released through it. shiboken6.wrapInstance builds the same state on purpose."""

import gc
import os
import subprocess
import sys
import textwrap

import pytest
import shiboken6
from PySide6.QtCore import QMetaObject

import NeoQCP


def _address_with_no_wrapper(get):
    part = get()
    address = shiboken6.getCppPointer(part)[0]
    del part
    gc.collect()
    return address


# A part converter and an owned getter, the two ways the bindings hand out a plot's object.
GETTERS = {
    "axisRect": (lambda plot: plot.axisRect(), NeoQCP.QCPAxisRect),
    "legend": (lambda plot: plot.legend(), NeoQCP.QCPLegend),
}


@pytest.mark.parametrize("name", GETTERS)
def test_a_part_never_comes_back_as_a_leftover_wrapper_at_its_address(qapp, name):
    get, expected = GETTERS[name]
    plot = NeoQCP.QCustomPlot()
    leftover = shiboken6.wrapInstance(_address_with_no_wrapper(lambda: get(plot)), QMetaObject)
    # Only the type's name reaches the assert: pytest's repr of a wrong wrapper reads the part as a QMetaObject and
    # crashes, which is how the Windows CI run died.
    kind = type(get(plot)).__name__
    assert kind == expected.__name__
    assert not shiboken6.isValid(leftover)


# A Python-made object C++ takes over: shiboken's destroy() drops the wrapper's last reference when C++ deletes the
# object, then releases the wrapper again if any wrapper is still registered at the address. PYTHONMALLOC=debug makes
# that second release read freed memory and crash every time. The leftover goes where the first object was freed, and
# the allocator hands the same block to the second one.
HANDOVERS = {
    "decorator": ("NeoQCP.QCPSelectionDecoratorBracket()", "line.setSelectionDecorator(obj)"),
    "layout element": ('NeoQCP.QCPTextElement(None, "t")', "plot.plotLayout().addElement(1, 0, obj)"),
}


@pytest.mark.parametrize("name", HANDOVERS)
def test_a_python_made_object_dies_with_its_plot_despite_a_leftover_wrapper_at_its_address(name):
    make, hand_over = HANDOVERS[name]
    script = textwrap.dedent(f"""
        import gc
        import shiboken6
        from PySide6.QtCore import QMetaObject
        import NeoQCP

        def leftover_then_same_address():
            first = {make}
            address = shiboken6.getCppPointer(first)[0]
            del first
            leftover = shiboken6.wrapInstance(address, QMetaObject)
            second = {make}
            return leftover, second, shiboken6.getCppPointer(second)[0] == address

        plot = NeoQCP.QCustomPlot()
        line = plot.axisRect().line([0.0, 1.0], [0.0, 1.0])
        leftover, obj, reused = leftover_then_same_address()
        if not reused:
            print("not reused")
            raise SystemExit
        {hand_over}
        del obj, line
        gc.collect()
        del plot
        gc.collect()
        print("ok", shiboken6.isValid(leftover))
    """)
    r = subprocess.run([sys.executable, "-X", "faulthandler", "-c", script], capture_output=True, text=True,
                       env={**os.environ, "QT_QPA_PLATFORM": "offscreen", "PYTHONMALLOC": "debug"}, timeout=120)
    if r.stdout.strip() == "not reused":
        pytest.skip("this allocator did not reuse the freed block")
    assert (r.returncode, r.stdout.strip()) == (0, "ok False"), r.stderr[-2000:]
