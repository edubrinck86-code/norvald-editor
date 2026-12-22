# Alterado por Norvald em 21/12/2026: dois lançadores, um programa.
install_data('norvald-editor.desktop', 'norvald-notas.desktop',
  install_dir: join_paths(get_option('datadir'), 'applications'))

desktop_utils = find_program('desktop-file-validate', required: false)
if desktop_utils.found()
  test('desktop-editor', desktop_utils, args: [files('norvald-editor.desktop')])
  test('desktop-notas', desktop_utils, args: [files('norvald-notas.desktop')])
endif

gnome.compile_schemas(build_by_default: true)
install_data('br.com.norvald.editor.gschema.xml',
  install_dir: join_paths(get_option('datadir'), 'glib-2.0/schemas'))

subdir('icons')
