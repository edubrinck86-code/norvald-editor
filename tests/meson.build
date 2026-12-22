inc = [include_directories('..'), nv_inc]
core_deps = [libglib_dep, nv_md_dep]
sample = meson.project_source_root() / 'nv-md' / 'test' / 'amostra.md'

test('logica', executable('test-logic', ['test-logic.c', nv_core_sources],
  include_directories: inc,
  dependencies: [libglib_dep, libgtksourceview_dep, nv_md_dep]))

test('fidelidade', executable('test-fidelity', ['test-fidelity.c', '../src/norvald/nv-fidelity.c'],
  include_directories: inc,
  dependencies: [libglib_dep, libgtk_dep, libgtksourceview_dep]))

# precisa de tela: rode com xvfb-run
test('desenho', executable('test-render', ['test-render.c', nv_render_sources, '../src/norvald/nv-position.c'],
  include_directories: inc,
  dependencies: [libglib_dep, libgtk_dep, libgtksourceview_dep, libadwaita_dep, nv_md_dep]),
  args: [sample], timeout: 90)
