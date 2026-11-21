
plots_moc_files = qtmod.preprocess(moc_headers : ['mainwindow.h'], ui_files: ['mainwindow.ui'], dependencies: [NeoQCP_dep])

plots = executable('plots',
  'mainwindow.cpp',
  'main.cpp',
  plots_moc_files,
  dependencies: [NeoQCP_dep],
  cpp_args: ['-DNEOQCP_EXAMPLE_SOURCE_DIR="@0@"'.format(meson.current_source_dir().replace('\\', '/'))],
)
