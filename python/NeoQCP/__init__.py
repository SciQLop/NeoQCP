import sys

import PySide6.QtGui
import PySide6.QtWidgets

from . import NeoQCPBindings
from .NeoQCPBindings import *

# `import NeoQCPBindings` works too, as with PySide6's own modules.
sys.modules["NeoQCPBindings"] = NeoQCPBindings
