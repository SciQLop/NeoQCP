#!/bin/env python3
# Runs the shiboken generator over the bindings input header and prints its output.
#
# The compile flags come from the NeoQCPBindings target's meson introspection
# (meson-info/intro-targets.json): shiboken must parse qcustomplot.h with the same
# include paths the module is compiled with.

import os
import sys
import argparse
import subprocess
import json
import re
import platform

# -I<dir> / -F<dir> / MSVC /I<dir>, with any path style (C:\..., /usr/...). '-include' does not match: its letter after -i is lower case.
INCLUDE_FLAG = re.compile(r'(-I|-F|/I)\S')

def include_flags(params):
    """Returns the include flags for shiboken, and the system include dirs, from compiler parameters."""
    # -I<dir> / -F<dir> / -isystem<dir> flags (attached form); the prefix checks
    # skip lookalikes such as -include, which meson adds for force-included headers.
    # shiboken's parser only reads the GCC spelling: MSVC's /I<dir> becomes -I<dir>.
    inc = [re.sub(r'^/I', '-I', p) for p in params if INCLUDE_FLAG.match(p) or p.startswith('-isystem')]
    # Qt headers arrive as -isystem: the C++ parser skips system headers, so Qt
    # classes (QPointF, QRhiWidget, ...) would only exist as forward declarations.
    # --force-process-system-include-paths makes shiboken still extract them.
    sys_inc = list(dict.fromkeys(p[len('-isystem'):] for p in params if p.startswith('-isystem')))
    return inc, sys_inc


def target_params(build_dir, ref_build_target):
    with open(f"{build_dir}/meson-info/intro-targets.json", 'r') as targets_f:
        targets = json.load(targets_f)
    # Linux and macOS name the limited-API module '<name>.abi3'; Windows names it '<name>' (.pyd).
    names = {ref_build_target, f'{ref_build_target}.abi3'}
    matches = [t for t in targets if t['name'] in names]
    if not matches:
        raise ValueError(f"no meson target named {' or '.join(sorted(names))} in intro-targets.json")
    return matches[0]['target_sources'][0]['parameters']


shiboken_constant_args = [
    '--generator-set=shiboken',
    '--enable-parent-ctor-heuristic',
    '--enable-return-value-heuristic',
    '--use-isnull-as-nb_nonzero',
    '--avoid-protected-hack',
    '--enable-pyside-extensions',
    # shiboken 6.12 rejects -std=c++23 (its language-level whitelist stops at c++20).
    # The NeoQCP headers parse cleanly as C++20: concepts and std::ranges are C++20.
    '-std=c++20',
]

def parse_args():
    parser = argparse.ArgumentParser(description='PySide/shiboken generator wrapper')
    for name in ('input-header', 'input-xml', 'shiboken', 'typesystem-paths', 'output-directory',
                 'build-directory', 'ref-build-target'):
        parser.add_argument(f'--{name}')
    return parser.parse_args()


def main():
    args = parse_args()
    env = os.environ.copy()
    if 'linux' in platform.system().lower():
        # An explicit LLVM_INSTALL_DIR wins: some distros (Fedora) ship llvm-config's
        # prefix apart from the clang resource headers shiboken needs (stddef.h).
        if 'LLVM_INSTALL_DIR' not in env:
            try:
                llvm_dir = subprocess.run(['llvm-config', '--prefix'], check=True, stdout=subprocess.PIPE)
                env['LLVM_INSTALL_DIR'] = llvm_dir.stdout.decode().strip()
            except FileNotFoundError:
                pass

    inc_flags, sys_inc = include_flags(target_params(args.build_directory, args.ref_build_target))

    cmd = [args.shiboken, args.input_header, args.input_xml] + shiboken_constant_args + \
          inc_flags + \
          ([f'--force-process-system-include-paths={os.pathsep.join(sys_inc)}'] if sys_inc else []) + \
          [f'--typesystem-paths={args.typesystem_paths}', f'--output-directory={args.output_directory}']

    try:
        r = subprocess.run(
            cmd,
            check=True,
            env=env,
            capture_output=True
        )
    except subprocess.CalledProcessError as e:
        print(e)
        print(e.stdout.decode())
        print(e.stderr.decode())
        sys.exit(e.returncode)

    fix_deprecated_enum_switches(args.output_directory)

    print(r.stdout.decode())
    print(r.stderr.decode())
    sys.exit(r.returncode)


# shiboken emits one case per deprecated enum value in its Python-to-C++ conversion, ignoring
# reject-enum-value: two aliases of one value (QCustomPlot::RefreshPriority) make duplicate
# cases and the wrapper will not compile. An if chain warns identically (an alias value warns
# under both names, as the switch would fall through).
_DEPRECATED_SWITCH = re.compile(
    r'switch \(value\) \{\n'
    r'((?:    case [^\n]+:\n        Shiboken::Warnings::warnDeprecatedEnumValue\([^\n]+\);\n        break;\n)+)'
    r'    default:\n        break;\n    \}'
)


def _to_if_chain(match):
    cases = re.findall(
        r'case ([^\n]+):\n        Shiboken::Warnings::warnDeprecatedEnumValue\(([^\n]+)\);',
        match.group(1))
    return '\n'.join(f'    if (value == {case}) {{ Shiboken::Warnings::warnDeprecatedEnumValue({args_}); }}'
                     for case, args_ in cases)


def fix_deprecated_enum_switches(output_directory):
    import pathlib
    for path in pathlib.Path(output_directory).rglob('*'):
        if not path.suffix in ('.cpp', '.h'):
            continue
        text = path.read_text()
        if 'warnDeprecatedEnumValue' not in text:
            continue
        fixed = _DEPRECATED_SWITCH.sub(_to_if_chain, text)
        if fixed != text:
            path.write_text(fixed)


if __name__ == '__main__':
    main()
