# Runs the shiboken generator over bindings.h. The .cpp/.h files it emits land in this
# target's own build dir (<build>/python/NeoQCPBindings/) and are compiled by the
# NeoQCPBindings module in NeoQCP/meson.build.
#
# Every header under src/ is a dependency: bindings.h reaches more of them than the moc
# list in the root meson.build (datasource/ and plottables/ helpers among them), and a
# missed one leaves the generated bindings stale.
neoqcp_src_headers = run_command(python3, '-c',
    'import glob, sys; print(";".join(glob.glob(sys.argv[1] + "/**/*.h*", recursive=True)))',
    meson.project_source_root() / 'src', check: true).stdout().strip().split(';')

shiboken_generator_out = custom_target('neoqcp_bindings',
    build_by_default: true,
    output: generated_srcs + generated_headers,
    input: 'typesystem.xml',
    depend_files: ['bindings.h', 'glue.h', 'glue-data.h', 'glue-buffers.h', 'glue-columns.h', 'glue-rows.h', 'glue-feeds.h', 'glue-colormap.h', 'glue-positions.h', 'glue-plottables.h', 'glue-plottables-impl.h', 'glue-draw.h', 'glue-arguments.h', 'glue-intervals.h', 'glue-axes.h', 'glue-mapping.h', 'glue-systems.h', 'glue-tickers.h', 'glue-renderer.h', 'glue-misuse.h'] + neoqcp_src_headers,
    command: [python3,
              meson.current_source_dir() / 'helper_scripts/shiboken-gen.py',
              '--input-header', meson.current_source_dir() / 'bindings.h',
              '--input-xml', meson.current_source_dir() / 'typesystem.xml',
              '--shiboken', shiboken.full_path(),
              '--typesystem-paths', shiboken_typesystem,
              '--build-directory', meson.project_build_root(),
              '--ref-build-target', 'NeoQCPBindings',
              '--output-directory', meson.current_build_dir() / '..'])
