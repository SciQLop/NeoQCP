import os
import sys
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

# The examples/user-code/shared-x twin is a runnable user program that the tests
# import (import shared_x); put it on sys.path, relative to this file.
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "examples" / "user-code" / "shared-x"))
