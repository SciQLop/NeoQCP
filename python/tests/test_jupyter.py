"""A notebook plot with no Qt boilerplate stays live between cells, in a real Jupyter kernel."""

import json
import sys
import time

import pytest

# importorskip at collection: a skip in a fixture's setup would leave pytest-qt's message handler installed
nbclient = pytest.importorskip("nbclient")
nbformat = pytest.importorskip("nbformat")
pytest.importorskip("ipykernel")

MAKE_PLOT = """\
from NeoQCP import QCustomPlot
from PySide6.QtCore import QTimer
plot = QCustomPlot()
plot.show()
fired = []
QTimer.singleShot(0, lambda: fired.append(1))
"""

CHECK_LIVE = """\
assert fired == [1], fired
assert plot.isVisible()
assert get_ipython().active_eventloop == "qt", get_ipython().active_eventloop
"""


def this_python_as_a_kernel(tmp_path, monkeypatch):
    """A kernel named for this test only, run by this interpreter: a "python3" kernelspec of the system or the user
    would win otherwise, and its Python may not see this NeoQCP."""
    spec = tmp_path / "kernels" / "neoqcp-test"
    spec.mkdir(parents=True)
    spec.joinpath("kernel.json").write_text(json.dumps({
        "argv": [sys.executable, "-m", "ipykernel_launcher", "-f", "{connection_file}"],
        "display_name": "NeoQCP test", "language": "python"}))
    monkeypatch.setenv("JUPYTER_PATH", str(tmp_path))
    return "neoqcp-test"


def test_a_notebook_plot_stays_live_between_cells(tmp_path, monkeypatch):
    notebook = nbformat.v4.new_notebook(cells=[nbformat.v4.new_code_cell(MAKE_PLOT),
                                               nbformat.v4.new_code_cell(CHECK_LIVE)])
    client = nbclient.NotebookClient(notebook, kernel_name=this_python_as_a_kernel(tmp_path, monkeypatch), timeout=120)
    with client.setup_kernel():
        client.execute_cell(notebook.cells[0], 0)
        # the kernel is idle here: only its Qt loop can fire the timer
        time.sleep(1)
        client.execute_cell(notebook.cells[1], 1)
