import os
import sys
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

# The examples/user-code/<target> twins are runnable user programs that the tests import
# (import shared_x); put every target folder on sys.path, relative to this file.
examples = Path(__file__).resolve().parents[2] / "examples" / "user-code"
sys.path[:0] = [str(folder) for folder in sorted(examples.iterdir()) if folder.is_dir()]
