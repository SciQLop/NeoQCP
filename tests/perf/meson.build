if host_machine.system() != 'windows'
  multigraph_perf = executable('multigraph_perf',
    'multigraph-perf.cpp',
    dependencies: [NeoQCP_inside_dep],
    cpp_args: ['-DQT_WIDGETS_LIB', '-DQT_GUI_LIB'],
  )
endif

xcb_dep = dependency('xcb', required: false)
if xcb_dep.found()
  executable('graph_stream', 'graph-stream.cpp',
    dependencies: [NeoQCP_inside_dep, xcb_dep],
    cpp_args: ['-DQT_WIDGETS_LIB', '-DQT_GUI_LIB'],
  )
endif

configure_file(
  input: 'run-perf.py',
  output: 'run-perf.py',
  copy: true,
)
