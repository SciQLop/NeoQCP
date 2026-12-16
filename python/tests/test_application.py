"""The first QCustomPlot creates the QApplication, after starting IPython's Qt loop when IPython runs.

Each test runs a script in a fresh interpreter: this process already has pytest-qt's application."""

import os
import subprocess
import sys
import textwrap


FAKE_IPYTHON = '''
from PySide6.QtWidgets import QApplication

class Shell:
    def __init__(self, loop, fails=None):
        self.active_eventloop = loop
        self.fails = fails
        self.calls = []
        self.app = None

    def enable_gui(self, gui):
        self.calls.append((gui, QApplication.instance() is None))
        if self.fails:
            raise self.fails
        self.app = QApplication(["fake"])
        self.active_eventloop = gui

shell = None

def get_ipython():
    return shell
'''


def run(script, fake_ipython=None):
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
    if fake_ipython is not None:
        fake_ipython.joinpath("IPython").mkdir()
        fake_ipython.joinpath("IPython", "__init__.py").write_text(FAKE_IPYTHON)
        env["PYTHONPATH"] = os.pathsep.join(filter(None, [str(fake_ipython), env.get("PYTHONPATH")]))
    done = subprocess.run([sys.executable, "-c", textwrap.dedent(script)], env=env, capture_output=True, text=True,
                          timeout=120)
    assert done.returncode == 0, f"exit {done.returncode}\nstdout:\n{done.stdout}\nstderr:\n{done.stderr}"
    return done.stdout.splitlines()


def test_a_plot_with_no_application_creates_one():
    assert run("""
        from PySide6.QtWidgets import QApplication
        from NeoQCP import QCustomPlot
        plot = QCustomPlot()
        print(type(QApplication.instance()).__name__)
    """) == ["QApplication"]


def test_importing_creates_no_application():
    assert run("""
        from PySide6.QtCore import QCoreApplication
        import NeoQCP
        print(QCoreApplication.instance() is None)
    """) == ["True"]


def test_an_application_made_by_the_user_is_kept():
    assert run("""
        from PySide6.QtWidgets import QApplication
        from NeoQCP import QCustomPlot
        class MyApp(QApplication):
            pass
        app = MyApp([])
        plot = QCustomPlot()
        print(QApplication.instance() is app)
    """) == ["True"]


def test_a_python_subclass_made_first_creates_the_application():
    assert run("""
        from PySide6.QtWidgets import QApplication
        from NeoQCP import QCustomPlot
        class P(QCustomPlot):
            pass
        plot = P()
        print(type(QApplication.instance()).__name__)
    """) == ["QApplication"]


def test_a_core_application_is_refused_with_an_exception():
    assert run("""
        from PySide6.QtCore import QCoreApplication
        from NeoQCP import QCustomPlot
        app = QCoreApplication([])
        try:
            QCustomPlot()
        except RuntimeError as error:
            print("refused", "QApplication" in str(error))
    """) == ["refused True"]


def test_a_first_plot_off_the_main_thread_is_refused():
    assert run("""
        import threading
        from PySide6.QtCore import QCoreApplication
        from NeoQCP import QCustomPlot
        def make():
            try:
                QCustomPlot()
            except RuntimeError as error:
                print("refused", "main thread" in str(error))
        worker = threading.Thread(target=make)
        worker.start()
        worker.join()
        print(QCoreApplication.instance() is None)
    """) == ["refused True", "True"]


def test_ipython_loop_is_started_before_the_application(tmp_path):
    assert run("""
        import IPython
        IPython.shell = IPython.Shell(None)
        from PySide6.QtWidgets import QApplication
        from NeoQCP import QCustomPlot
        plot = QCustomPlot()
        print(IPython.shell.calls)
        print(QApplication.instance() is IPython.shell.app)
    """, fake_ipython=tmp_path) == ["[('qt', True)]", "True"]


def test_an_ipython_loop_already_running_qt_is_left_alone(tmp_path):
    assert run("""
        import IPython
        from PySide6.QtWidgets import QApplication
        IPython.shell = IPython.Shell("qt")
        app = QApplication(["ipython"])
        from NeoQCP import QCustomPlot
        plot = QCustomPlot()
        print(IPython.shell.calls)
    """, fake_ipython=tmp_path) == ["[]"]


def test_another_ipython_loop_gives_a_warning(tmp_path):
    assert run("""
        import warnings
        import IPython
        IPython.shell = IPython.Shell("tk")
        from PySide6.QtWidgets import QApplication
        from NeoQCP import QCustomPlot
        with warnings.catch_warnings(record=True) as caught:
            warnings.simplefilter("always")
            plot = QCustomPlot()
        print([w.category.__name__ for w in caught], any("%gui qt" in str(w.message) for w in caught))
        print(IPython.shell.calls, type(QApplication.instance()).__name__)
    """, fake_ipython=tmp_path) == ["['RuntimeWarning'] True", "[] QApplication"]


def test_a_failing_enable_gui_gives_a_warning(tmp_path):
    assert run("""
        import warnings
        import IPython
        IPython.shell = IPython.Shell(None, fails=ImportError("no qt"))
        from PySide6.QtWidgets import QApplication
        from NeoQCP import QCustomPlot
        with warnings.catch_warnings(record=True) as caught:
            warnings.simplefilter("always")
            plot = QCustomPlot()
        print([w.category.__name__ for w in caught], any("no qt" in str(w.message) for w in caught))
        print(type(QApplication.instance()).__name__)
    """, fake_ipython=tmp_path) == ["['RuntimeWarning'] True", "QApplication"]


def test_an_ipython_qt6_loop_gives_no_warning(tmp_path):
    assert run("""
        import warnings
        import IPython
        IPython.shell = IPython.Shell("qt6")
        from PySide6.QtWidgets import QApplication
        from NeoQCP import QCustomPlot
        with warnings.catch_warnings(record=True) as caught:
            warnings.simplefilter("always")
            plot = QCustomPlot()
        print([str(w.message) for w in caught], IPython.shell.calls, type(QApplication.instance()).__name__)
    """, fake_ipython=tmp_path) == ["[] [] QApplication"]


def test_a_refused_plot_leaves_ipython_alone(tmp_path):
    assert run("""
        import IPython
        IPython.shell = IPython.Shell(None)
        from PySide6.QtCore import QCoreApplication
        from NeoQCP import QCustomPlot
        app = QCoreApplication([])
        try:
            QCustomPlot()
        except RuntimeError:
            print("refused", IPython.shell.calls)
    """, fake_ipython=tmp_path) == ["refused []"]
