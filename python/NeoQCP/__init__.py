import sys

import PySide6.QtGui
import PySide6.QtWidgets
import PySide6.QtPrintSupport
import PySide6.QtSvg

from . import NeoQCPBindings
from .NeoQCPBindings import *

# `import NeoQCPBindings` works too, as with PySide6's own modules.
sys.modules["NeoQCPBindings"] = NeoQCPBindings
