import contextlib
import ctypes
import os
import sys
from pathlib import Path

import pytest
from PySide6.QtCore import QObject

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

# The examples/user-code/<target> twins are runnable user programs that the tests import
# (import shared_x); put every target folder on sys.path, relative to this file.
examples = Path(__file__).resolve().parents[2] / "examples" / "user-code"
sys.path[:0] = [str(folder) for folder in sorted(examples.iterdir()) if folder.is_dir()]


def pytest_collection_modifyitems(items):
    # Skip at collection, not with pytest.skip inside the fixture: pytest-qt installs a Python Qt message
    # handler before setup and removes it only after a test body ran, so a setup skip leaves it installed.
    # A Qt warning at process exit then calls into a finalized Python and crashes (seen on Windows).
    # https://github.com/pytest-dev/pytest-qt/issues/696; drop this once pytest-qt#697 ships.
    if sys.platform != "win32":
        return
    itanium_only = pytest.mark.skip(
        reason="the C++ entries are looked up by their Itanium mangling; MSVC mangles them differently")
    for item in items:
        if "bindings_library" in getattr(item, "fixturenames", ()):
            item.add_marker(itanium_only)


@pytest.fixture(autouse=True)
def plain_methods():
    """PySide picks true_property by the running module, but only knows modules that import PySide6 themselves. The
    others keep the mode of the last one: a lookup from this module, which is known, sets it back."""
    QObject.objectName


@pytest.fixture
def bindings_library():
    """The bindings' extension module as a ctypes library, for the C++ entries it exports, looked up by their
    Itanium-mangled names (GCC and Clang on Linux and macOS). Windows skips its users at collection."""
    import NeoQCP  # noqa: F401  (loads the module under the alias below)
    return ctypes.PyDLL(sys.modules["NeoQCP.NeoQCPBindings"].__file__)


@pytest.fixture
def counted_input_hook(bindings_library):
    """A context manager: while it runs, the plots' input hook is a counter in place of the bindings' own hook,
    and it yields the list of calls (True for an after-delivery call)."""
    install = bindings_library._Z20setInputEventHandlerPFvP11QInputEventbE
    install.argtypes = [ctypes.c_void_p]
    install.restype = ctypes.c_void_p
    handler_type = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_bool)

    @contextlib.contextmanager
    def counting():
        calls = []
        counter = handler_type(lambda event, after_delivery: calls.append(after_delivery))
        previous = install(ctypes.cast(counter, ctypes.c_void_p))
        try:
            yield calls
        finally:
            install(previous)

    return counting
