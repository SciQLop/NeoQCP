# The shiboken-generated bindings, compiled into the NeoQCP extension module.
#
# The link flags are computed here so their rpath entries are relative to this target's
# build dir (<build>/python/NeoQCP/), where the .so lives. A relative RUNPATH resolves from the
# process's working directory, not from the library's directory, so these entries do not find
# PySide's libraries by themselves. `__init__.py` imports PySide6 first, which loads libshiboken6
# and libpyside6 by soname before the extension is dlopened, and that is what makes loading work.
shiboken_link_flags = run_command(python3, shiboken_helper,
    '--build-dir', meson.current_build_dir(),
    '--libs', modules_arg, check: true).stdout().strip('\n').split(';')
shiboken_dep = declare_dependency(compile_args: shiboken_build_flags,
                                  link_args: shiboken_link_flags)

# Build-tree package: copy __init__.py into this target's build dir so that
# <build>/python/NeoQCP/ is an importable package next to the extension module
# (the wheel's copy is handled by install_sources in the parent directory).
configure_file(input: '__init__.py', output: '__init__.py', copy: true)

# MSVC (and clang-cl) spell a forced include /FI; GCC and Clang take -include.
force_include_pysidesignal = meson.get_compiler('cpp').get_argument_syntax() == 'msvc' \
    ? ['/FIpysidesignal.h'] \
    : ['-include', 'pysidesignal.h']

# The Python and PySide headers include windows.h, whose min/max macros break every
# std::min(...) / std::max(...) in the NeoQCP headers.
windows_no_minmax = host_machine.system() == 'windows' ? ['-DNOMINMAX'] : []

# Neither PySide's headers nor shiboken's generated wrappers are ours: the headers define
# protected as public on purpose, and the wrappers cast their methods to PyCFunction and leave
# parameters unused.
generated_code_quiet = meson.get_compiler('cpp').get_supported_arguments(
    ['-Wno-keyword-macro', '-Wno-cast-function-type-mismatch', '-Wno-cast-function-type',
     '-Wno-unused-parameter'])

neoqcp_bindings = python3.extension_module('NeoQCPBindings',
    shiboken_generator_out,
    dependencies: [python3_dep, shiboken_dep, qtdeps, NeoQCP_dep],
    # The glue headers include each other; the injected copies in the wrappers find them here.
    include_directories: include_directories('../NeoQCPBindings'),
    # Only PyInit_NeoQCPBindings may be exported; abi3audit fails a wheel on
    # shiboken's exported "Python*" converter functions.
    gnu_symbol_visibility: 'inlineshidden',
    limited_api: py_limited_api,
    subdir: 'NeoQCP',
    install: true,
    # The generated files include their own headers per TU; a unity chunk duplicates
    # their definitions.
    override_options: ['unity=off'],
    # shiboken calls PySide::Signal::registerSignals in every wrapper of a QObject-derived
    # class but emits '#include <pysidesignal.h>' in only one of them, so force-include it
    # per TU (the header guard makes the duplication harmless).
    cpp_args: force_include_pysidesignal + windows_no_minmax + generated_code_quiet,
    # extra_files track the generator script (and __init__.py) so the module
    # relinks when they change; they are not themselves copied (that is the
    # configure_file above and, for the wheel, install_sources).
    extra_files: [files('__init__.py'),
                  meson.current_source_dir() / '..' / 'NeoQCPBindings' / 'helper_scripts' / 'shiboken-gen.py'])
