import importlib.util
import json
from pathlib import Path

import pytest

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


def write_targets(tmp_path, targets):
    (tmp_path / "meson-info").mkdir(exist_ok=True)
    (tmp_path / "meson-info" / "intro-targets.json").write_text(json.dumps(
        [{"name": name, "target_sources": [{"parameters": [flag]}]} for name, flag in targets]))
    return str(tmp_path)


# meson names the extension '<name>' on Windows (.pyd) and '<name>.abi3' on Linux and macOS (.abi3.so)
@pytest.mark.parametrize("target_name", ["NeoQCPBindings", "NeoQCPBindings.abi3"])
def test_flags_found_for_the_extension_target_on_each_platform(tmp_path, target_name):
    build_dir = write_targets(tmp_path, [("NeoQCP", "-ILIB"), (target_name, "-IRIGHT")])
    assert load_shiboken_gen().target_params(build_dir, "NeoQCPBindings") == ["-IRIGHT"]


def test_a_prefix_lookalike_target_is_not_taken(tmp_path):
    build_dir = write_targets(tmp_path, [("NeoQCPBindings.abi3-helper", "-IWRONG"),
                                         ("NeoQCPBindings.abi3", "-IRIGHT")])
    assert load_shiboken_gen().target_params(build_dir, "NeoQCPBindings") == ["-IRIGHT"]


def test_a_missing_extension_target_names_what_it_looked_for(tmp_path):
    build_dir = write_targets(tmp_path, [("NeoQCP", "-ILIB"), ("NeoQCPBindings.abi3-helper", "-IWRONG")])
    with pytest.raises(ValueError, match=r"NeoQCPBindings or NeoQCPBindings\.abi3"):
        load_shiboken_gen().target_params(build_dir, "NeoQCPBindings")


def test_the_generator_hides_the_deprecated_aliases_without_rewriting_its_output():
    module = load_shiboken_gen()
    assert "--clang-option=-DQCP_SHIBOKEN_GENERATOR" in module.shiboken_constant_args
    assert not hasattr(module, "fix_deprecated_enum_switches")
