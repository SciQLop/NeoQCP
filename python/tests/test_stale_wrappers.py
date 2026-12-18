"""A QMetaObject wrapper registered at a NeoQCP object's address is left over from freed memory.

PySide 6.12 leaks the original class dict of a Python QObject subclass once its feature machinery (true_property,
snake_case) has touched the class. The dict's staticMetaObject wrapper outlives the class and the heap QMetaObject
the class freed, and stays registered at that address. A NeoQCP object later made there must neither go to Python as
that wrapper nor be released through it. shiboken6.wrapInstance builds the same state on purpose."""

import gc
import json
import os
import platform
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


def _bars_of(plot):
    # The bars' group handle reaches the generated QCPBarsGroup converter. The bars are re-wrapped from their address:
    # the first wrapper of the bars kept the group's wrapper alive (setBarsGroup), and plottable() hands them out as a
    # QCPPlottable.
    bars = plot.axisRect().bar([0.0, 1.0], [1.0, 2.0])
    bars.setBarsGroup(plot.barsGroup())
    address = shiboken6.getCppPointer(bars)[0]
    del bars
    gc.collect()
    return shiboken6.wrapInstance(address, NeoQCP.QCPBars)


# Every way the bindings hand out an object: owned getters (a part type and another type), a part converter reached
# directly, and a handle getter.
GETTERS = {
    "axisRect": (lambda plot: plot, lambda plot: plot.axisRect(), NeoQCP.QCPAxisRect),
    "legend": (lambda plot: plot, lambda plot: plot.legend(), NeoQCP.QCPLegend),
    "theme": (lambda plot: plot, lambda plot: plot.theme(), NeoQCP.QCPTheme),
    "layout element": (lambda plot: plot.plotLayout(), lambda layout: layout.element(0, 0), NeoQCP.QCPAxisRect),
    "bars group handle": (_bars_of, lambda bars: bars.barsGroup(), NeoQCP.QCPBarsGroup),
}


@pytest.mark.parametrize("name", GETTERS)
def test_a_part_never_comes_back_as_a_leftover_wrapper_at_its_address(qapp, name):
    source_of, get, expected = GETTERS[name]
    plot = NeoQCP.QCustomPlot()
    source = source_of(plot)
    leftover = shiboken6.wrapInstance(_address_with_no_wrapper(lambda: get(source)), QMetaObject)
    # Only the type's name reaches the assert: pytest's repr of a wrong wrapper reads the part as a QMetaObject and
    # crashes, which is how the Windows CI run died.
    kind = type(get(source)).__name__
    assert kind == expected.__name__
    assert not shiboken6.isValid(leftover)


def _run_on_a_leftover(make, body):
    """Runs \a body in a fresh interpreter with `obj`, a Python-made object allocated where a QMetaObject leftover is
    registered: a first object is freed, the leftover goes at its address, and the allocator hands the same block to
    the second one. glibc always does; another allocator may not, and the test is skipped there."""
    script = textwrap.dedent("""
        import gc
        import shiboken6
        from PySide6.QtCore import QMetaObject
        import NeoQCP

        class Element(NeoQCP.QCPTextElement):
            pass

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
    """).format(make=make) + textwrap.dedent(body)
    r = subprocess.run([sys.executable, "-X", "faulthandler", "-c", script], capture_output=True, text=True,
                       env={**os.environ, "QT_QPA_PLATFORM": "offscreen", "PYTHONMALLOC": "debug"}, timeout=120)
    if r.stdout.strip() == "not reused":
        _skip_unless_glibc_must_reuse()
    return r


def _plain_glibc():
    with open("/proc/self/maps") if sys.platform == "linux" else open(os.devnull) as maps:
        sanitized = "libasan" in maps.read()
    return platform.libc_ver()[0] == "glibc" and not os.environ.get("LD_PRELOAD") and not sanitized


def _skip_unless_glibc_must_reuse():
    """Plain glibc reuses a small freed block every time: a skip there would hide a total loss of coverage. Another
    allocator, a preloaded one or a sanitizer's may not, and the test is skipped there."""
    assert not _plain_glibc(), "glibc did not reuse the freed block"
    pytest.skip("this allocator did not reuse the freed block")


# A Python-made object C++ takes over: shiboken's destroy() drops the wrapper's last reference when C++ deletes the
# object, then releases the wrapper again if any wrapper is still registered at the address. PYTHONMALLOC=debug makes
# that second release read freed memory and crash every time.
HANDOVERS = {
    "decorator": ("NeoQCP.QCPSelectionDecoratorBracket()", "line.setSelectionDecorator(obj)"),
    "layout element": ('NeoQCP.QCPTextElement(None, "t")', "plot.plotLayout().addElement(1, 0, obj)"),
}


@pytest.mark.parametrize("name", HANDOVERS)
def test_a_python_made_object_dies_with_its_plot_despite_a_leftover_wrapper_at_its_address(name):
    make, hand_over = HANDOVERS[name]
    r = _run_on_a_leftover(make, f"""
        {hand_over}
        del obj, line
        gc.collect()
        del plot
        gc.collect()
        print("ok", shiboken6.isValid(leftover))
    """)
    assert (r.returncode, r.stdout.strip()) == (0, "ok False"), r.stderr[-2000:]


# Before any hand-over, the object's own meta-object calls look up the first wrapper at its address, whatever its type.
# A subclass made in Python goes through the same C++ wrapper constructor as the bound class.
@pytest.mark.parametrize("make, class_name", [('NeoQCP.QCPTextElement(None, "t")', "QCPTextElement"),
                                              ('Element(None, "t")', "Element")])
def test_a_python_made_object_on_a_leftover_reads_its_own_meta_object(make, class_name):
    r = _run_on_a_leftover(make, """
        names = []
        obj.objectNameChanged.connect(names.append)
        obj.setObjectName("x")
        print("ok", names, obj.metaObject().className(), obj.inherits("QCPTextElement"), shiboken6.isValid(leftover))
    """)
    assert (r.returncode, r.stdout.strip()) == (0, f"ok ['x'] {class_name} True False"), r.stderr[-2000:]


# Object types whose C++ class is not a QObject: no wrapper lookup at their address can take a QMetaObject for them.
# Value types are left out without a list (a QObject is never copied). A class neither here nor guarded fails, including
# a QObject the bindings do not show as one: QCPBars and the other QCPPlottable1D<...> plottables.
NOT_QOBJECTS = {"QCP", "QCPAxisTicker", "QCPAxisTickerDateTime", "QCPAxisTickerFixed", "QCPAxisTickerLog",
                "QCPAxisTickerPi", "QCPAxisTickerSymlog", "QCPAxisTickerText", "QCPAxisTickerTime", "QCPColorMapData",
                "QCPCustomMapping", "QCPDrawContext", "QCPItemAnchor", "QCPItemPosition", "QCPLabelRenderer",
                "QCPMouseEvent", "QCPPlottableInterface1D", "QCPSelectionDecorator", "QCPSelectionDecoratorBracket",
                "QCPTeardown"}

# Classes the generic attempts (no argument, then None) cannot construct, with the arguments they need. `Made` is the
# class, or a Python subclass of it when the class is abstract.
MAKERS = {
    "QCPItemSpan": "Made(Qt.Horizontal)",  # needs an orientation
    "QCPLegendItem": "Made(NeoQCP.QCPLegend())",  # None crashes: the item reads its legend
    "QCPCoordinateSystem": "Made(None, None, None)",  # an area and two axes, all may be None
}

_LEFTOVER_ON_EVERY_CLASS = """
import gc, json, sys, shiboken6, NeoQCP
from PySide6.QtCore import QMetaObject, Qt
from PySide6.QtWidgets import QApplication

app = QApplication([])
MAKERS = {makers}
kept = []  # every second object outlives the loop: deleting one beside a kept leftover would read freed memory


def subclass(cls):
    try:
        return type("Sub", (cls,), {{}})
    except TypeError:  # a class with no constructor cannot be subclassed either
        return None


def attempts(cls):
    if cls.__name__ in MAKERS:
        made = subclass(cls) or cls
        return [lambda: eval(MAKERS[cls.__name__], globals(), {{"Made": made}})]
    return [lambda k=k, a=a: k(*a) for k in (cls, subclass(cls)) if k for a in ((), (None,))]


def has_no_constructor(error):
    return isinstance(error, NotImplementedError) or str(error).startswith("cannot create")


def construct(cls):
    errors = []
    for make in attempts(cls):
        try:
            obj = make()
        except (TypeError, NotImplementedError) as error:
            errors.append(has_no_constructor(error))  # not the error: its traceback would keep `obj` alive
            continue
        if shiboken6.isValid(obj):
            return make, obj, errors
    return None, None, errors


def outcome(cls):
    make, first, errors = construct(cls)
    if make is None:
        return "no constructor" if all(errors) else "not constructed"
    address = shiboken6.getCppPointer(first)[0]
    if not shiboken6.ownedByPython(first):
        shiboken6.delete(first)
    del first
    gc.collect()
    leftover = shiboken6.wrapInstance(address, QMetaObject)
    second = make()
    kept.append(second)
    if shiboken6.getCppPointer(second)[0] != address:
        return "not reused"
    return "kept" if shiboken6.isValid(leftover) else "dropped"


print(json.dumps({{name: outcome(getattr(NeoQCP, name)) for name in sys.argv[1:]}}))
"""


def _may_be_a_qobject(cls):
    return isinstance(cls, type) and issubclass(cls, shiboken6.Object) and not hasattr(cls, "__copy__")


# Found from the module itself: a class bound later is checked without a list to update.
CHECKED_CLASSES = sorted(name for name, cls in vars(NeoQCP).items()
                         if _may_be_a_qobject(cls) and name not in NOT_QOBJECTS)


@pytest.fixture(scope="module")
def outcomes():
    script = _LEFTOVER_ON_EVERY_CLASS.format(makers=repr(MAKERS))
    r = subprocess.run([sys.executable, "-X", "faulthandler", "-c", script, *CHECKED_CLASSES], capture_output=True,
                       text=True, env={**os.environ, "QT_QPA_PLATFORM": "offscreen"}, timeout=300)
    assert r.returncode == 0, r.stderr[-2000:]
    return json.loads(r.stdout.strip().splitlines()[-1])


@pytest.mark.parametrize("name", CHECKED_CLASSES)
def test_every_python_made_object_drops_a_leftover_wrapper_at_its_address(outcomes, name):
    outcome = outcomes[name]
    if outcome == "not reused":
        pytest.skip("the allocator did not reuse the freed block")
    assert outcome != "not constructed", f"{name} needs its arguments in MAKERS, or a place in NOT_QOBJECTS"
    assert outcome in ("no constructor", "dropped")


def test_most_python_made_objects_land_on_the_freed_block_under_glibc(outcomes):
    """A large freed object may merge with its freed members, so glibc does not hand its block back every time
    (manylinux CI: QCPAxisRect, QCPItemPixmap, QCPItemRichText). One class skipped is fine; most skipped means the
    check above has lost its coverage."""
    if not _plain_glibc():
        pytest.skip("only plain glibc is known to reuse freed blocks")
    made = [outcome for outcome in outcomes.values() if outcome in ("dropped", "kept", "not reused")]
    assert made.count("not reused") * 2 < len(made), outcomes
