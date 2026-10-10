project(
  'lattice-ui-mdviewer',
  ['c', 'cpp'],
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  license_files: ['LICENSE'],
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++23',
    'default_library=shared',
  ],
)

ui_source_dir = get_option('lattice_ui_source_dir')
ui_build_dir = get_option('lattice_ui_build_dir')
if ui_source_dir != '' or ui_build_dir != ''
  if ui_source_dir == '' or ui_build_dir == ''
    error('set both lattice_ui_source_dir and lattice_ui_build_dir')
  endif
  cpp = meson.get_compiler('cpp')
  ui_library_dep = cpp.find_library(
    'lattice-ui', dirs: [ui_build_dir], required: true)
  ui_dep = declare_dependency(
    include_directories: include_directories(
      join_paths(ui_source_dir, 'include')),
    dependencies: ui_library_dep,
    link_args: ['-Wl,-rpath,' + ui_build_dir],
  )
else
  ui_dep = dependency('lattice-ui', version: '>= 0.6.0')
endif

md4c_source_dir = get_option('md4c_source_dir')
if md4c_source_dir != ''
  md4c_library = static_library(
    'md4c',
    join_paths(md4c_source_dir, 'src/md4c.c'),
    include_directories: include_directories(join_paths(md4c_source_dir, 'src')),
    gnu_symbol_visibility: 'hidden',
    install: false,
  )
  md4c_dep = declare_dependency(
    include_directories: include_directories(join_paths(md4c_source_dir, 'src')),
    link_whole: md4c_library,
  )
  md4c_pkg_requires = []
else
  md4c_dep = dependency('md4c', version: '>= 0.6.0', required: true)
  md4c_pkg_requires = ['md4c >= 0.6.0']
endif

mdviewer_library = library(
  'lattice-ui-mdviewer',
  [
    'src/markdown_parser.cpp',
    'src/markdown_text.cpp',
    'src/markdown_widgets.cpp',
  ],
  dependencies: [ui_dep, md4c_dep],
  include_directories: include_directories('include', 'src'),
  cpp_args: ['-DLATTICE_UI_MDVIEWER_BUILD', '-fvisibility-inlines-hidden'],
  gnu_symbol_visibility: 'hidden',
  version: meson.project_version(),
  soversion: '0',
  install: true,
)

install_headers('include/lattice/ui/mdviewer.h', subdir: 'lattice/ui')

pkg = import('pkgconfig')
pkg.generate(
  mdviewer_library,
  name: 'lattice-ui-mdviewer',
  description: 'Markdown document widgets for lattice-ui using MD4C',
  version: meson.project_version(),
  subdirs: '.',
  requires: ['lattice-ui >= 0.6.0'],
  requires_private: md4c_pkg_requires,
)
