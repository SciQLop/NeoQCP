import atexit
import contextlib
import importlib.util
import sys
import threading
import warnings
from typing import Union

import PySide6.QtCore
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


_application = None


def _start_ipython_qt_loop():
    """IPython creates and owns the application when it starts its Qt loop (the one `%gui qt` starts), so the
    loop goes first. IPython is never imported here: a script that did not load it is not running under it.
    stacklevel 3 names the user's QCustomPlot() line: the constructor wrapper adds no Python frame."""
    ipython = sys.modules.get("IPython")
    shell = ipython.get_ipython() if ipython is not None else None
    if shell is None:
        return
    loop = getattr(shell, "active_eventloop", None)
    if loop is None:
        try:
            shell.enable_gui("qt")
        except Exception as error:
            warnings.warn(f"NeoQCP could not start IPython's Qt loop ({error}): plot windows will not respond",
                          RuntimeWarning, stacklevel=3)
    elif not loop.startswith("qt"):  # ipykernel names its one Qt loop "qt", "qt5" or "qt6", as the user typed it
        warnings.warn(f"IPython runs the {loop!r} GUI loop: plot windows will not respond until %gui qt",
                      RuntimeWarning, stacklevel=3)


def _ensure_application():
    """Called by the QCustomPlot constructor when no QApplication exists, where Qt would abort the interpreter.
    The application is kept here so Python does not destroy it."""
    global _application
    if threading.current_thread() is not threading.main_thread():
        raise RuntimeError("the first QCustomPlot must be made on the main thread: no QApplication exists yet")
    existing = PySide6.QtCore.QCoreApplication.instance()
    if isinstance(existing, PySide6.QtWidgets.QApplication):
        return
    if existing is not None:
        raise RuntimeError("QCustomPlot needs a QApplication, but a QCoreApplication exists")
    _start_ipython_qt_loop()
    if isinstance(PySide6.QtCore.QCoreApplication.instance(), PySide6.QtWidgets.QApplication):
        return
    _application = PySide6.QtWidgets.QApplication(sys.argv[:1] or ["python"])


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


def _register_signature_types(bindings):
    """Shiboken prints a constructor keyword made from a Q_PROPERTY with the property's bare C++ type
    ("range:QCPRange"). PySide's signature parser resolves a bare name only when its own init_* function
    registered it, so every such name of ours is reported UNRECOGNIZED and the signature loses the type. The
    parser checks its type_map first, so the names go there. type_map is private to PySide (pinned 6.12.0):
    when it moves the registration is skipped with a RuntimeWarning, and test_import.py fails. A name another
    extension already put in type_map is left alone and named in a warning."""
    try:
        from shibokensupport.signature.mapping import namespace, type_map
    except (ImportError, AttributeError) as error:
        warnings.warn(f"NeoQCP could not register its types with PySide's signature parser "
                      f"(shibokensupport.signature.mapping.type_map: {error}); help() shows bare type names",
                      RuntimeWarning, stacklevel=3)
        return
    ours = {name: item for name, item in vars(bindings).items() if name.startswith("QCP") and isinstance(item, type)}
    for name in ("PixelLength", "Degrees", "RatioLength", "CellIndex", "GridSize", "Extent", "NumberFormat",
                 "ViewportRatio", "RatioOffset"):
        ours[f"QCP.{name}"] = getattr(bindings.QCP, name)
    ours["QCP.Length"] = Union[float, bindings.QCP.PixelLength, bindings.QCP.RatioLength]
    taken = [name for name, item in ours.items() if type_map.get(name, item) is not item]
    if taken:
        warnings.warn(f"NeoQCP left these names alone in PySide's signature type_map, they map to something "
                      f"else already: {sorted(taken)}", RuntimeWarning, stacklevel=3)
    namespace.setdefault("QCP", bindings.QCP)  # where the parser evaluates a default, "QCP.PixelLength(6)"
    type_map.update({name: item for name, item in ours.items() if name not in taken})


with _no_pyside_features_while_importing():
    NeoQCPBindings = _load_bindings_as_top_level()
    from NeoQCPBindings import *
    _register_signature_types(NeoQCPBindings)
    NeoQCPBindings.installPartConverters()
    NeoQCPBindings.installInputEventHandler()
    NeoQCPBindings.installMisuseHandler(MisuseWarning)
    atexit.register(NeoQCPBindings.stopPythonWork)
