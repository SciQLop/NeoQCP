import sys

import PySide6.QtGui
import PySide6.QtWidgets

from . import NeoQCPBindings
from .NeoQCPBindings import *

# `import NeoQCPBindings` works too, as with PySide6's own modules.
sys.modules["NeoQCPBindings"] = NeoQCPBindings

# PySide evaluates a bound signature in the bindings module's namespace, so the module must
# be able to name itself; without this every bad-argument error is a NameError.
NeoQCPBindings.NeoQCPBindings = NeoQCPBindings
