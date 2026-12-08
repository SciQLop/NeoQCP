import atexit
import contextlib
import importlib.util
import sys

import PySide6.QtGui
import PySide6.QtWidgets
import PySide6.QtPrintSupport
import PySide6.QtSvg


@contextlib.contextmanager
def _no_pyside_features_while_importing():
    """PySide picks a feature set (true_property, snake_case) from the calling frame's module. The
    bindings' init runs in importlib's frames, which reuse the user's true_property once a
    QApplication exists. Building that set during our init (likely from the lazy PySide class
    loading in the bindings) asks for our method signatures before they are registered and aborts
    Python ("failed to create a new feature set"). Pinning importlib's frames to none avoids it."""
    table = getattr(sys.modules.get("__feature__"), "pyside_feature_dict", None)
    if table is None:
        yield
        return
    frames = ("importlib._bootstrap", "importlib._bootstrap_external")
    saved = {name: table.get(name) for name in frames}
    table.update(dict.fromkeys(frames, 0))
    try:
        yield
    finally:
        for name, value in saved.items():
            if value is None:
                table.pop(name, None)
            else:
                table[name] = value


class MisuseWarning(UserWarning):
    """A call the library refused: a wrong argument, a wrong state or a call from the wrong thread. The
    message names the call. Under a warnings filter that makes it an error, the report goes to
    sys.unraisablehook instead, and the call is still refused."""


def _load_bindings_as_top_level():
    """The extension is loaded under its top-level name. PySide resolves the names in its signatures
    ("NeoQCPBindings.QCPRange") through the modules it finds by __name__, so under the package name
    ("NeoQCP.NeoQCPBindings") every such name is unresolved, and removePlottable(plot) raises NameError."""
    origin = importlib.util.find_spec(f"{__name__}.NeoQCPBindings").origin
    spec = importlib.util.spec_from_file_location("NeoQCPBindings", origin)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    # the alias makes "from NeoQCP.NeoQCPBindings import X" reuse this module, not load the extension again
    sys.modules[f"{__name__}.NeoQCPBindings"] = module
    spec.loader.exec_module(module)
    return module


with _no_pyside_features_while_importing():
    NeoQCPBindings = _load_bindings_as_top_level()
    from NeoQCPBindings import *
    NeoQCPBindings.installPartConverters()
    NeoQCPBindings.installKeyEventHandler()
    NeoQCPBindings.installMisuseHandler(MisuseWarning)
    atexit.register(NeoQCPBindings.stopMisuseWarnings)
