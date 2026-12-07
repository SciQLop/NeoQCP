import importlib.util
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "NeoQCPBindings" / "helper_scripts" / "shiboken-gen.py"


def load_shiboken_gen():
    spec = importlib.util.spec_from_file_location("shiboken_gen", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_msvc_include_flags_reach_shiboken_in_its_own_spelling():
    params = [r"/ID:\Qt\include", "-I/usr/include/qt6", "-F/Library/Frameworks",
              "-isystem/opt/qt/include", "-include", "pysidesignal.h", "/FIpysidesignal.h", "-DQT_NO_DEBUG"]
    inc, sys_inc = load_shiboken_gen().include_flags(params)
    assert inc == [r"-ID:\Qt\include", "-I/usr/include/qt6", "-F/Library/Frameworks", "-isystem/opt/qt/include"]
    assert sys_inc == ["/opt/qt/include"]
