project('NeoQCP', 'cpp',
  version : '2.1.1',
  default_options : ['warning_level=3', 'cpp_std=c++23,c++latest', 'buildtype=release'],
  meson_version : '>=1.13.1',
  license : 'GPL3',
  )

qtmod = import('qt6')
# System includes: Qt 6.12's macOS headers forward with #include_next, which warning_level=3 flags
# once per header per file (millions of lines, past what GitHub keeps of a log).
qtdeps = dependency('qt6', modules : ['Core','Widgets','Gui','Svg','PrintSupport'], private_headers: true,
                    include_type: 'system')
# Meson's macOS framework lookup leaves out the QT_<MODULE>_LIB defines its other lookups add
# (mesonbuild/dependencies/qt.py, _framework_detect); without them <QtTest> hides its GUI and
# widget helpers (QTest::mouseClick, qWaitForWindowExposed).
qt_framework_defines = host_machine.system() == 'darwin'
if qt_framework_defines
    qtdeps = declare_dependency(dependencies: qtdeps,
        compile_args: ['-DQT_CORE_LIB', '-DQT_GUI_LIB', '-DQT_WIDGETS_LIB', '-DQT_SVG_LIB',
                       '-DQT_PRINTSUPPORT_LIB'])
endif
# No fused multiply-add contraction: colour gradients truncate a*(1-t) + b*t to a channel, and a
# fused result one ulp off flips a channel that lands on an integer. GCC contracts by default where
# the target has FMA (aarch64; the ubuntu-latest x86-64 build too), Clang on arm64: the colour maps
# would differ by a level on a few colours from one machine to the next.
add_project_arguments(meson.get_compiler('cpp').get_supported_arguments('-ffp-contract=off'),
                      language: 'cpp')
# A browser build (Qt for WebAssembly, see examples/wasm-gallery) makes the library and the gallery.
is_wasm = host_machine.system() == 'emscripten'

# One library kind, chosen by NeoQCP's own `shared` option: a shared build exports its classes and
# its consumers import them, while a static build must see neither macro (src/global.h keys the one
# per-module signal queue on them). A parent project's default_library / BUILD_SHARED_LIBS is about
# the parent's own libraries and must not change NeoQCP's kind, so the option below is consulted
# directly and `default_library` is ignored.
library_compile_args = []
consumer_compile_args = []
if get_option('shared')
  library_compile_args += ['-DQCUSTOMPLOT_COMPILE_LIBRARY']
  consumer_compile_args += ['-DQCUSTOMPLOT_USE_LIBRARY']
endif

optional_deps = []
cpp_args = []
# Every function that answers something is [[nodiscard]]: a call that drops its answer is a bug the
# build must catch, and the compiler names the call site. A project argument, not a compile argument
# of NeoQCP_dep: no consumer inherits a -Werror.
add_project_arguments(meson.get_compiler('cpp').get_supported_arguments('-Werror=unused-result'),
                      language: 'cpp')

# Qt's CMake defines QT_NO_DEBUG for non-debug builds; Meson's Qt dependency does not.
# Misuse reporting (src/misuse.cpp) keys on it: warn in release, abort in debug.
if not get_option('debug')
    cpp_args += ['-DQT_NO_DEBUG']
endif

if get_option ( 'tracy_enable')
    if get_option ( 'buildtype') != 'debugoptimized'
        warning ( 'Profiling builds should set -- buildtype = debugoptimized')
    endif
    tracy = dependency ( 'tracy', static : true )
    optional_deps += [ tracy ]
endif

# Kept out of optional_deps on purpose: jkqtmathtext is link_whole'd into
# libNeoQCP.a, so propagating it to consumers too would land every archive
# member twice. Nothing public includes its headers -- latexlabelrenderer.h
# names only Qt types -- so consumers need nothing from it at all.
latex_sources = []
latex_deps = []
if get_option('with_latex')
    latex_deps += [dependency('jkqtmathtext',
                              fallback : ['jkqtmathtext', 'jkqtmathtext_dep'])]
    latex_sources += ['src/axis/latexlabelrenderer.cpp']
endif

config_data = configuration_data()
version = meson.project_version().split('.')
config_data.set('NEOQCP_VERSION_MAJOR', version[0])
config_data.set('NEOQCP_VERSION_MINOR', version[1])
config_data.set('NEOQCP_VERSION_PATCH', version[2])
config_data.set_quoted('NEOQCP_VERSION', meson.project_version())
config_data.set10('NEOQCP_WITH_LATEX', get_option('with_latex'))


config_h = configure_file(
  output : 'neoqcp_config.h',
  configuration : config_data
)

NEOQCP_INCLUDE_DIR = include_directories('src','.')


neoqcp_moc_headers = [
            'src/axis/axis-base.h',
            'src/axis/axis.h',
            'src/axis/axisticker.h',
            'src/axis/axistickercategory.h',
            'src/axis/axistickerdatetime.h',
            'src/axis/axistickerfixed.h',
            'src/axis/axistickerlog.h',
            'src/axis/axistickerpi.h',
            'src/axis/axistickersymlog.h',
            'src/axis/axistickertext.h',
            'src/axis/range.h',
            'src/axis/scale.h',
            'src/axis/labelpainter.h',
            'src/colorgradient.h',
            'src/theme.h',
            'src/themed-colors.h',
            'src/misuse.h',
            'src/teardown.h',
            'src/handle.h',
            'src/fit-options.h',
            'src/handle-fwd.h',
            'src/signal-delivery.h',
            'src/retire.h',
            'src/core.h',
            'src/data-adapters.h',
            'src/datasource/numeric-ranges.h',
            'src/datasource/datasource.h',
            'src/datasource/datasource-ops.h',
            'src/datasource/rows.h',
            'src/datasource/held-rows.h',
            'src/datasource/rows-feed.h',
            'src/global.h',
            'src/overlay.h',
            'src/items/connector.h',
            'src/items/item.h',
            'src/items/item-annotation.h',
            'src/items/item-axis-tag.h',
            'src/items/item-bracket.h',
            'src/items/item-curve.h',
            'src/items/item-ellipse.h',
            'src/items/item-crosshair.h',
            'src/items/item-zoom-indicator.h',
            'src/items/item-line.h',
            'src/items/item-pixmap.h',
            'src/items/item-rect.h',
            'src/items/item-straightline.h',
            'src/items/item-text.h',
            'src/items/item-richtext.h',
            'src/items/item-tracer.h',
            'src/items/item-spanbase.h',
            'src/items/item-rspan.h',
            'src/items/item-span.h',
            'src/items/item-mouse-event.h',
            'src/layer.h',
            'src/spatial-index.h',
            'src/triangulation.h',
            'src/coords.h',
            'src/coords-custom.h',
            'src/coordinate-system.h',
            'src/coordinate-system-polar.h',
            'src/alignment-group.h',
            'src/layout.h',
            'src/layoutelements/area.h',
            'src/layoutelements/axisrect-grid.h',
            'src/layoutelements/axisrect-shortcuts.h',
            'src/layoutelements/layoutelement-axisrect.h',
            'src/layoutelements/layoutelement-colorscale.h',
            'src/layoutelements/layoutelement-legend.h',
            'src/layoutelements/legend-placement.h',
            'src/layoutelements/layoutelement-legend-group.h',
            'src/layoutelements/layoutelement-legend-intervals.h',
            'src/layoutelements/layoutelement-textelement.h',
            'src/lineending.h',
            'src/painting/paintbuffer.h',
            'src/painting/painter.h',
            'src/painting/draw-commands.h',
            'src/painting/text-cache.h',
            'src/painting/draw-context.h',
            'src/painting/command-replay-rhi.h',
            'src/painting/paintbuffer-pixmap.h',
            'src/plottables/plottable.h',
            'src/plottables/plottable-line.h',
            'src/plottables/plottable-bars.h',
            'src/plottables/plottable-bubbles.h',
            'src/plottables/plottable-colormap.h',
            'src/plottables/plottable-colormapped.h',
            'src/plottables/plottable-contoured.h',
            'src/plottables/plottable-curve.h',
            'src/plottables/plottable-errorbar.h',
            'src/plottables/plottable-fillbetween.h',
            'src/plottables/plottable-events.h',
            'src/plottables/plottable-financial.h',
            'src/plottables/graph-data.h',
            'src/plottables/plottable-graph.h',
            'src/plottables/plottable-hexbin.h',
            'src/plottables/plottable-trianglemap.h',
            'src/plottables/lane-layout.h',
            'src/plottables/plottable-intervals.h',
            'src/plottables/plottable-group.h',
            'src/plottables/plottable-waterfall.h',
            'src/plottables/plottable-stackedareas.h',
            'src/plottables/plottable-statisticalbox.h',
            'src/plottables/plottable-polarbars.h',
            'src/plottables/plottable-polarcolormap.h',
            'src/plottables/plottable-streamlines.h',
            'src/plottables/plottable-vectorfield.h',
            'src/plottables/plottable-violin.h',
            'src/plottables/density-2d.h',
            'src/datasource/pipeline-scheduler.h',
            'src/datasource/async-pipeline.h',
            'src/datasource/growable-datasource.h',
            'src/datasource/inner-pool.h',
            'src/datasource/row-buffer.h',
            'src/datasource/row-order.h',
            'src/datasource/marker-rows.h',
            'src/datasource/row-summary.h',
            'src/datasource/slot-array.h',
            'src/plottables/plottable-histogram2d.h',
            'src/plottables/plottable-histogram.h',
            'src/plottables/box-stats.h',
            'src/qcp.h',
            'src/scatterstyle.h',
            'src/selection.h',
            'src/selectionrect.h',
            'src/vector2d.h',
            'src/polar/angularaxis.h',
            'src/polar/polar-area.h',
            'src/polar/polargraph.h',
            'src/polar/polargrid.h',
            'src/polar/radialaxis.h',
            ]

neoqcp_moc_files = qtmod.compile_moc(headers: neoqcp_moc_headers, include_directories: NEOQCP_INCLUDE_DIR)


qmake = find_program('qmake6', 'qmake')
qt_libexec = run_command(qmake, '-query', 'QT_HOST_LIBEXECS', check: true).stdout().strip()
qt_bin = run_command(qmake, '-query', 'QT_HOST_BINS', check: true).stdout().strip()
# Queried here, from the source root: aqt can write qmake wrappers with relative paths.
qt_prefix = run_command(qmake, '-query', 'QT_INSTALL_PREFIX', check: true).stdout().strip()
qsb = find_program('qsb', dirs: [qt_libexec, qt_bin])

composite_vert_qsb = custom_target('composite_vert_qsb',
    input: 'src/painting/shaders/composite.vert',
    output: 'composite.vert.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

composite_frag_qsb = custom_target('composite_frag_qsb',
    input: 'src/painting/shaders/composite.frag',
    output: 'composite.frag.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

plottable_vert_qsb = custom_target('plottable_vert_qsb',
    input: 'src/painting/shaders/plottable.vert',
    output: 'plottable.vert.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

plottable_frag_qsb = custom_target('plottable_frag_qsb',
    input: 'src/painting/shaders/plottable.frag',
    output: 'plottable.frag.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

plottable_dashed_vert_qsb = custom_target('plottable_dashed_vert_qsb',
    input: 'src/painting/shaders/plottable_dashed.vert',
    output: 'plottable_dashed.vert.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

plottable_dashed_frag_qsb = custom_target('plottable_dashed_frag_qsb',
    input: 'src/painting/shaders/plottable_dashed.frag',
    output: 'plottable_dashed.frag.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

plottable_image_vert_qsb = custom_target('plottable_image_vert_qsb',
    input: 'src/painting/shaders/plottable_image.vert',
    output: 'plottable_image.vert.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

plottable_image_frag_qsb = custom_target('plottable_image_frag_qsb',
    input: 'src/painting/shaders/plottable_image.frag',
    output: 'plottable_image.frag.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

span_vert_qsb = custom_target('span_vert_qsb',
    input: 'src/painting/shaders/span.vert',
    output: 'span.vert.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

scatter_vert_qsb = custom_target('scatter_vert_qsb',
    input: 'src/painting/shaders/scatter.vert',
    output: 'scatter.vert.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

scatter_frag_qsb = custom_target('scatter_frag_qsb',
    input: 'src/painting/shaders/scatter.frag',
    output: 'scatter.frag.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

scatter_colored_vert_qsb = custom_target('scatter_colored_vert_qsb',
    input: 'src/painting/shaders/scatter_colored.vert',
    output: 'scatter_colored.vert.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

scatter_colored_frag_qsb = custom_target('scatter_colored_frag_qsb',
    input: 'src/painting/shaders/scatter_colored.frag',
    output: 'scatter_colored.frag.qsb',
    command: [qsb, '--qt6', '-o', '@OUTPUT@', '@INPUT@'])

python3 = find_program('python3')
embedded_shaders = custom_target('embedded_shaders',
    input: [composite_vert_qsb, composite_frag_qsb, plottable_vert_qsb, plottable_frag_qsb,
            span_vert_qsb,
            scatter_vert_qsb, scatter_frag_qsb,
            scatter_colored_vert_qsb, scatter_colored_frag_qsb,
            plottable_dashed_vert_qsb, plottable_dashed_frag_qsb,
            plottable_image_vert_qsb, plottable_image_frag_qsb],
    output: 'embedded_shaders.h',
    command: [python3, files('src/painting/shaders/embed_shaders.py'),
              '@OUTPUT@',
              'composite_vert_qsb_data:@INPUT0@',
              'composite_frag_qsb_data:@INPUT1@',
              'plottable_vert_qsb_data:@INPUT2@',
              'plottable_frag_qsb_data:@INPUT3@',
              'span_vert_qsb_data:@INPUT4@',
              'scatter_vert_qsb_data:@INPUT5@',
              'scatter_frag_qsb_data:@INPUT6@',
              'scatter_colored_vert_qsb_data:@INPUT7@',
              'scatter_colored_frag_qsb_data:@INPUT8@',
              'plottable_dashed_vert_qsb_data:@INPUT9@',
              'plottable_dashed_frag_qsb_data:@INPUT10@',
              'plottable_image_vert_qsb_data:@INPUT11@',
              'plottable_image_frag_qsb_data:@INPUT12@'])

# Overridden by a host (meson.override_dependency) that wants NeoQCP's zones in its own tracer.
if get_option('zone_stats')
  zone_stats_hook = meson.current_source_dir() / 'tools/zone-stats/zone-stats-hook.h'
  meson.override_dependency('neoqcp-profiling-hook',
    declare_dependency(
      compile_args: ['-DNEOQCP_PROFILING_HOOK="@0@"'.format(zone_stats_hook)],
      include_directories: include_directories('tools/zone-stats')))
endif
profiling_hook_dep = dependency('neoqcp-profiling-hook', required: false)

NeoQCP = build_target('NeoQCP',
           'src/axis/labelrenderer.cpp',
           'src/colorgradient.cpp',
           'src/theme.cpp',
           'src/misuse.cpp',
           'src/signal-delivery.cpp',
           'src/retire.cpp',
           'src/core.cpp',
           'src/core-rhi.cpp',
           'src/layer.cpp',
           'src/spatial-index.cpp',
           'src/triangulation.cpp',
           'src/coords.cpp',
           'src/coordinate-system.cpp',
           'src/coordinate-system-polar.cpp',
           'src/drawable.cpp',
           'src/overlay.cpp',
           'src/layout.cpp',
           'src/lineending.cpp',
           'src/painting/paintbuffer.cpp',
           'src/painting/painter.cpp',
           'src/painting/draw-context.cpp',
           'src/painting/command-replay-painter.cpp',
           'src/painting/command-replay-rhi.cpp',
           'src/painting/raster-fallback.cpp',
           'src/painting/paintbuffer-pixmap.cpp',
           'src/painting/paintbuffer-rhi.cpp',
           'src/painting/plottable-rhi-layer.cpp',
           'src/painting/grid-rhi-layer.cpp',
           'src/painting/scatter-rhi-layer.cpp',
           'src/painting/colormap-renderer.cpp',
           'src/painting/line-extruder.cpp',
           'src/painting/contour-extractor.cpp',
           'src/painting/contour-overlay.cpp',
           'src/scatterstyle.cpp',
           'src/selection.cpp',
           'src/selectionrect.cpp',
           'src/vector2d.cpp',
           'src/axis/axis-base.cpp',
           'src/axis/axis.cpp',
           'src/axis/axisticker.cpp',
           'src/axis/axistickercategory.cpp',
           'src/axis/axistickerdatetime.cpp',
           'src/axis/axistickerfixed.cpp',
           'src/axis/axistickerlog.cpp',
           'src/axis/axistickerpi.cpp',
           'src/axis/axistickersymlog.cpp',
           'src/axis/axistickertext.cpp',
           'src/axis/range.cpp',
           'src/axis/scale.cpp',
           'src/axis/labelpainter.cpp',
           'src/items/connector.cpp',
           'src/items/item.cpp',
           'src/items/item-annotation.cpp',
           'src/items/item-axis-tag.cpp',
           'src/items/item-bracket.cpp',
           'src/items/item-curve.cpp',
           'src/items/item-ellipse.cpp',
           'src/items/item-crosshair.cpp',
           'src/items/item-zoom-indicator.cpp',
           'src/items/item-line.cpp',
           'src/items/item-pixmap.cpp',
           'src/items/item-rect.cpp',
           'src/items/item-straightline.cpp',
           'src/items/item-text.cpp',
           'src/items/item-richtext.cpp',
           'src/items/item-tracer.cpp',
           'src/items/item-spanbase.cpp',
           'src/items/item-rspan.cpp',
           'src/items/item-span.cpp',
           'src/items/item-mouse-event.cpp',
           'src/alignment-group.cpp',
           'src/layoutelements/area.cpp',
           'src/layoutelements/axisrect-grid.cpp',
           'src/layoutelements/layoutelement-axisrect.cpp',
           'src/layoutelements/layoutelement-colorscale.cpp',
           'src/layoutelements/layoutelement-legend.cpp',
           'src/layoutelements/legend-placement.cpp',
           'src/layoutelements/layoutelement-legend-group.cpp',
           'src/layoutelements/layoutelement-legend-intervals.cpp',
           'src/layoutelements/layoutelement-textelement.cpp',
           'src/plottables/plottable.cpp',
           'src/plottables/plottable-line.cpp',
           'src/plottables/plottable-bars.cpp',
           'src/plottables/plottable-bubbles.cpp',
           'src/plottables/plottable-colormap.cpp',
           'src/plottables/plottable-colormapped.cpp',
           'src/plottables/plottable-contoured.cpp',
           'src/plottables/plottable-curve.cpp',
           'src/plottables/plottable-errorbar.cpp',
           'src/plottables/plottable-fillbetween.cpp',
           'src/plottables/plottable-events.cpp',
           'src/plottables/plottable-financial.cpp',
           'src/plottables/plottable-draw-utils.cpp',
           'src/plottables/plottable-graph.cpp',
           'src/plottables/plottable-hexbin.cpp',
           'src/plottables/plottable-trianglemap.cpp',
           'src/plottables/graph-fill.cpp',
           'src/plottables/graph-errorbars.cpp',
           'src/plottables/lane-layout.cpp',
           'src/plottables/intervals-algo.cpp',
           'src/plottables/plottable-intervals.cpp',
           'src/plottables/plottable-group.cpp',
           'src/plottables/plottable-waterfall.cpp',
           'src/datasource/resample.cpp',
           'src/datasource/cell-span.cpp',
           'src/datasource/smooth-cells.cpp',
           'src/datasource/colormap-data.cpp',
           'src/datasource/pipeline-scheduler.cpp',
           'src/datasource/async-pipeline.cpp',
           'src/datasource/datasource.cpp',
           'src/datasource/keeper.cpp',
           'src/datasource/feed-channel.cpp',
           'src/datasource/data-feed.cpp',
           'src/plottables/plottable-histogram2d.cpp',
           'src/plottables/plottable-histogram.cpp',
           'src/plottables/plottable-stackedareas.cpp',
           'src/plottables/plottable-statisticalbox.cpp',
           'src/plottables/plottable-polarbars.cpp',
           'src/plottables/plottable-polarcolormap.cpp',
           'src/plottables/plottable-streamlines.cpp',
           'src/plottables/plottable-vectorfield.cpp',
           'src/plottables/plottable-violin.cpp',
           'src/plottables/density-2d.cpp',
           'src/data-locator.cpp',
           'src/polar/angularaxis.cpp',
           'src/polar/polar-area.cpp',
           'src/polar/polargraph.cpp',
           'src/polar/polargrid.cpp',
           'src/polar/radialaxis.cpp',
           latex_sources,
           embedded_shaders,
           neoqcp_moc_files,
           include_directories: NEOQCP_INCLUDE_DIR,
           target_type: get_option('shared') ? 'shared_library' : 'static_library',
           # Only what is exported can be used, on every platform as on Windows.
           gnu_symbol_visibility: get_option('shared') ? 'hidden' : '',
           cpp_args: cpp_args + library_compile_args,
           dependencies: [qtdeps, profiling_hook_dep] + optional_deps + latex_deps,
           install: true,
           extra_files: [neoqcp_moc_headers, 'src/handle-ops.h', 'src/construct.h', 'src/internals.h', 'src/layoutelements/axisrect-shortcuts.h', 'src/plottables/graph-fill.h', 'src/plottables/nearest-row.h', 'src/plottables/row-boxes.h', 'src/datasource/histogram-binner-1d.h', 'src/plottables/graph-errorbars.h', 'src/plottables/plottable-geometry-utils.h', 'src/Profiling.hpp', 'src/painting/paintbuffer-rhi.h', 'src/painting/plottable-rhi-layer.h', 'src/painting/raster-fallback.h', 'src/painting/grid-rhi-layer.h', 'src/painting/scatter-rhi-layer.h']
           )



NeoQCP_dep = declare_dependency(link_with: NeoQCP,
                                include_directories: NEOQCP_INCLUDE_DIR,
                                dependencies: [qtdeps, profiling_hook_dep] + optional_deps,
                                compile_args: cpp_args + consumer_compile_args)

# The unit tests and the benchmarks reach into the library. A shared one hides its inside, so they take
# its objects; the examples and the programs of the docs use the library as a user does.
NeoQCP_inside_dep = NeoQCP_dep
if get_option('shared')
    NeoQCP_inside_dep = declare_dependency(objects: NeoQCP.extract_all_objects(recursive: true),
                                           include_directories: NEOQCP_INCLUDE_DIR,
                                           dependencies: [qtdeps, profiling_hook_dep] + optional_deps + latex_deps,
                                           compile_args: cpp_args + library_compile_args)
endif

subdir('docs/snippets')

if is_wasm
    # A project using NeoQCP as a subproject builds its own page: the gallery would link
    # against that project's hooks (e.g. a profiling hook it provides).
    if not meson.is_subproject()
        subdir('examples/wasm-gallery')
    endif
else
    if get_option ( 'with_examples')
        subdir('examples')
    endif
    if get_option ( 'with_tests')
        qttest = dependency('qt6', modules : ['Test'], include_type: 'system')
        if qt_framework_defines
            qttest = declare_dependency(dependencies: qttest, compile_args: ['-DQT_TESTLIB_LIB'])
        endif
        subdir('tests')
        subdir('documentation/doc-image-generator')
    endif
    if get_option ( 'with_python')
        subdir('python')
    endif
endif

