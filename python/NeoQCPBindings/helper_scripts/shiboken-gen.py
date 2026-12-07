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

parser = argparse.ArgumentParser(description='PySide/shiboken generator wrapper')
parser.add_argument('--input-header')
parser.add_argument('--input-xml')
parser.add_argument('--shiboken')
parser.add_argument('--typesystem-paths')
parser.add_argument('--output-directory')
parser.add_argument('--build-directory')
parser.add_argument('--ref-build-target')
args = parser.parse_args()

env = os.environ.copy()

# -I<dir> / -F<dir> / MSVC /I<dir>, with any path style (C:\..., /usr/...). '-include' does not match: its letter after -i is lower case.
INCLUDE_FLAG = re.compile(r'(-I|-F|/I)\S')

def cpp_flags(build_dir, ref_build_target):
    with open(f"{build_dir}/meson-info/intro-targets.json", 'r') as targets_f:
        targets = json.load(targets_f)
        # this is extra fragile!
        ref_target = list(filter(lambda k: k['name'].startswith(ref_build_target), targets))[0]
        params = ref_target['target_sources'][0]['parameters']
        # -I<dir> / -F<dir> / -isystem<dir> flags (attached form); the prefix checks
        # skip lookalikes such as -include, which meson adds for force-included headers.
        inc = list(filter(lambda p: INCLUDE_FLAG.match(p) or p.startswith('-isystem'), params))
        # Qt headers arrive as -isystem: the C++ parser skips system headers, so Qt
        # classes (QPointF, QRhiWidget, ...) would only exist as forward declarations.
        # --force-process-system-include-paths makes shiboken still extract them.
        sys_inc = list(dict.fromkeys(p[len('-isystem'):] for p in params if p.startswith('-isystem')))
        return inc, sys_inc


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

if 'linux' in platform.system().lower():
    # An explicit LLVM_INSTALL_DIR wins: some distros (Fedora) ship llvm-config's
    # prefix apart from the clang resource headers shiboken needs (stddef.h).
    if 'LLVM_INSTALL_DIR' not in env:
        try:
            llvm_dir = subprocess.run(['llvm-config', '--prefix'], check=True, stdout=subprocess.PIPE)
            env['LLVM_INSTALL_DIR'] = llvm_dir.stdout.decode().strip()
        except FileNotFoundError:
            pass

inc_flags, sys_inc = cpp_flags(args.build_directory, args.ref_build_target)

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

print(r.stdout.decode())
print(r.stderr.decode())
sys.exit(r.returncode)
