import atexit
import contextlib
import importlib.util
import sys
import warnings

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


def _register_signature_types(bindings):
    """Shiboken prints a constructor keyword made from a Q_PROPERTY with the property's bare C++ type
    ("range:QCPRange"). PySide's signature parser resolves a bare name only when its own init_* function
    registered it, so every such name of ours is reported UNRECOGNIZED and the signature loses the type. The
    parser checks its type_map first, so the names go there. type_map is private to PySide (pinned 6.12.0):
    when it moves the registration is skipped with a RuntimeWarning, and test_import.py fails. A name another
    extension already put in type_map is left alone and named in a warning.
    QCPDataSelection is an opaque type with no Python class: it prints as object."""
    try:
        from shibokensupport.signature.mapping import type_map
    except (ImportError, AttributeError) as error:
        warnings.warn(f"NeoQCP could not register its types with PySide's signature parser "
                      f"(shibokensupport.signature.mapping.type_map: {error}); help() shows bare type names",
                      RuntimeWarning, stacklevel=3)
        return
    ours = {name: item for name, item in vars(bindings).items() if name.startswith("QCP") and isinstance(item, type)}
    ours["QCP.PixelLength"] = bindings.QCP.PixelLength
    ours["QCPDataSelection"] = object
    taken = [name for name, item in ours.items() if type_map.get(name, item) is not item]
    if taken:
        warnings.warn(f"NeoQCP left these names alone in PySide's signature type_map, they map to something "
                      f"else already: {sorted(taken)}", RuntimeWarning, stacklevel=3)
    type_map.update({name: item for name, item in ours.items() if name not in taken})


with _no_pyside_features_while_importing():
    NeoQCPBindings = _load_bindings_as_top_level()
    from NeoQCPBindings import *
    _register_signature_types(NeoQCPBindings)
    NeoQCPBindings.installPartConverters()
    NeoQCPBindings.installInputEventHandler()
    NeoQCPBindings.installMisuseHandler(MisuseWarning)
    atexit.register(NeoQCPBindings.stopPythonWork)
