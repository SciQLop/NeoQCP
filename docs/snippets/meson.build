# The user guide's examples, one file per guide page. See snippets.h.
# The online gallery builds them too (examples/wasm-gallery), so the list is always defined.
doc_snippet_pages = files(
    'getting-started.cpp',
    'concepts.cpp',
    'graphs.cpp',
    'plottables.cpp',
    'colormaps.cpp',
    'axes.cpp',
    'layout.cpp',
    'items.cpp',
    'interactions.cpp',
    'styling.cpp',
    'export.cpp',
    'gallery.cpp',
    'migrating.cpp',
    'performance.cpp',
    'polar.cpp',
    'systems.cpp',
)

if get_option('with_tests') and not is_wasm
    doc_shots = executable('doc-shots', files('main.cpp') + doc_snippet_pages,
                           dependencies: [NeoQCP_dep, qtdeps],
                           override_options: ['unity=off'])
    # Every guide page draws its figure here, which is slow with a sanitizer: 186 s in the ASan build
    # on 8 cores, close enough to 300 s that a loaded machine timed it out. 600 s under any sanitizer
    # leaves that margin; a normal build keeps 300 s, where it needs 19 s. get_option('b_sanitize')
    # answers one string (Meson 1.3 returns the array joined, 'none' when unset), so this form works
    # on every Meson version.
    test('doc-snippets', doc_shots, env: ['QT_QPA_PLATFORM=offscreen'],
         timeout: get_option('b_sanitize') != 'none' ? 600 : 300)

    # The guide's complete programs. The window one blocks in app.exec(), so it is only built.
    executable('doc-first-window', 'programs/first-window.cpp', dependencies: [NeoQCP_dep, qtdeps])
    doc_offscreen_export = executable('doc-offscreen-export', 'programs/offscreen-export.cpp',
                                      dependencies: [NeoQCP_dep, qtdeps])
    test('doc-offscreen-export', doc_offscreen_export, workdir: meson.current_build_dir())
endif
