project(
  'plainroot-ui-mdviewer',
  ['c', 'cpp'],
  version: '0.2.0',
  license: 'GPL-3.0-or-later',
  license_files: ['LICENSE'],
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++23',
    'default_library=shared',
  ],
)

ui_source_dir = get_option('plainroot_ui_source_dir')
ui_build_dir = get_option('plainroot_ui_build_dir')
if ui_source_dir != '' or ui_build_dir != ''
  if ui_source_dir == '' or ui_build_dir == ''
    error('set both plainroot_ui_source_dir and plainroot_ui_build_dir')
  endif
  cpp = meson.get_compiler('cpp')
  ui_library_dep = cpp.find_library(
    'plainroot-ui', dirs: [ui_build_dir], required: true)
  ui_dep = declare_dependency(
    include_directories: include_directories(
      join_paths(ui_source_dir, 'include')),
    dependencies: ui_library_dep,
    link_args: ['-Wl,-rpath,' + ui_build_dir],
  )
else
  ui_dep = dependency('plainroot-ui', version: '>= 0.35.0')
endif

source_dep = dependency('plainroot-source', version: '>= 0.1.0', method: 'pkg-config')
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
  'plainroot-ui-mdviewer',
  [
    'src/markdown_parser.cpp',
    'src/markdown_text.cpp',
    'src/markdown_widgets.cpp',
  ],
  dependencies: [ui_dep, md4c_dep, source_dep],
  include_directories: include_directories('include', 'src'),
  cpp_args: ['-DPLAINROOT_UI_MDVIEWER_BUILD', '-fvisibility-inlines-hidden'],
  gnu_symbol_visibility: 'hidden',
  version: meson.project_version(),
  soversion: '0',
  install: true,
)

install_headers('include/plainroot/ui/mdviewer.h', subdir: 'plainroot/ui')

pkg = import('pkgconfig')
pkg.generate(
  mdviewer_library,
  name: 'plainroot-ui-mdviewer',
  description: 'Markdown document widgets for plainroot-ui using MD4C',
  version: meson.project_version(),
  subdirs: '.',
  requires: ['plainroot-ui >= 0.35.0'],
  requires_private: md4c_pkg_requires + ['plainroot-source >= 0.1.0'],
)

font_match = find_program('fc-match', required: false)
test_font = ''
if font_match.found()
  test_font = run_command(font_match, '--format=%{file}', 'monospace', check: true).stdout().strip()
endif
if test_font != ''
  render_test_dep = dependency('plainroot-render')
  code_fence_test = executable(
    'plainroot-mdviewer-code-fence-test', 'tests/code_fence.cpp',
    include_directories: include_directories('include'),
    link_with: mdviewer_library,
    dependencies: [ui_dep, source_dep, render_test_dep],
    build_by_default: get_option('build_tests'),
  )
  test('Markdown image resolution and shared fence token ranges', code_fence_test, args: [test_font])
endif
