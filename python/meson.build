# Python bindings (shiboken6/PySide6), active only with -Dwith_python=true.
#
# The NeoQCPBindings extension module is declared in NeoQCP/meson.build so its build-tree
# output lands in <build>/python/NeoQCP/ next to __init__.py (copied there via the
# module's extra_files): <build>/python is importable as-is (PYTHONPATH), and the wheel
# installs the two together into site-packages/NeoQCP/.

pyside_version = '6'

pymod = import('python')
python3 = pymod.find_installation('python3',
    modules: [f'PySide@pyside_version@',
              f'shiboken@pyside_version@',
              f'shiboken@pyside_version@_generator'])
python3_dep = python3.dependency(embed: false)

# 3.12, not 3.11 (where the buffer protocol joined the stable ABI): PySide6 6.12.0 drops a
# reference to None on every call returning nothing, which aborts Python 3.11 (PYSIDE-3474).
# Back to 3.11 once PySide is fixed.
py_limited_api = '3.12'

qt_modules = ['QtCore', 'QtGui', 'QtWidgets']

src_list = find_program('NeoQCPBindings/helper_scripts/src_list.py')
shiboken_helper = find_program('NeoQCPBindings/helper_scripts/shiboken-helper.py')
shiboken_gen = find_program('NeoQCPBindings/helper_scripts/shiboken-gen.py')
# shiboken6 installs its CLI in the interpreter's scripts dir (the venv's bin/)
pybin_dir = run_command(python3, '-c', 'import sysconfig; print(sysconfig.get_path("scripts"))', check: true).stdout().strip()
shiboken = find_program(f'shiboken@pyside_version@', dirs: [pybin_dir])

typesystem_xml = meson.current_source_dir() / 'NeoQCPBindings' / 'typesystem.xml'
generated_srcs = run_command(python3, src_list,
    '--build-system', 'meson',
    '--bindings', typesystem_xml, check: true).stdout().split(';')
# generated_srcs is computed from typesystem.xml at configure time, and meson only reruns configure
# for files it knows about. A configure_file on the xml makes ninja reconfigure when it changes;
# without it a newly bound type gets no wrapper until a manual reconfigure.
configure_file(input: typesystem_xml, output: 'typesystem.xml', copy: true)
# The generated headers are outputs of the same target: the compiles include them, and without
# an output edge ninja can compile a wrapper before shiboken rewrites the module header.
generated_headers = run_command(python3, src_list,
    '--build-system', 'meson', '--headers',
    '--bindings', typesystem_xml, check: true).stdout().split(';')

modules_arg = '--modules=' + ','.join(qt_modules)
shiboken_build_flags = run_command(python3, shiboken_helper,
    '--includes', modules_arg, check: true).stdout().strip('\n').split(';')
shiboken_typesystem = run_command(python3, shiboken_helper, '--typesystem', check: true).stdout().strip('\n')
# The link flags are computed in NeoQCP/meson.build: their rpath entries are relative to
# the extension module's own build dir, where the .so actually lives.

subdir('NeoQCPBindings')
subdir('NeoQCP')

python3.install_sources('NeoQCP/__init__.py', pure: false, subdir: 'NeoQCP')
