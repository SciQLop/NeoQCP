# Runs the shiboken generator over bindings.h. The .cpp/.h files it emits land in this
# target's own build dir (<build>/python/NeoQCPBindings/) and are compiled by the
# NeoQCPBindings module in NeoQCP/meson.build.
shiboken_generator_out = custom_target('neoqcp_bindings',
    build_by_default: true,
    output: generated_srcs,
    input: 'typesystem.xml',
    depend_files: ['bindings.h', 'glue.h'],
    command: [python3,
              meson.current_source_dir() / 'helper_scripts/shiboken-gen.py',
              '--input-header', meson.current_source_dir() / 'bindings.h',
              '--input-xml', meson.current_source_dir() / 'typesystem.xml',
              '--shiboken', shiboken.full_path(),
              '--typesystem-paths', shiboken_typesystem,
              '--build-directory', meson.project_build_root(),
              '--ref-build-target', 'NeoQCPBindings',
              '--output-directory', meson.current_build_dir() / '..'])
