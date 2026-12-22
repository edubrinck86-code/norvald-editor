/* Abrir e salvar não muda o que a pessoa não editou.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gtksourceview/gtksource.h>

G_BEGIN_DECLS

/* O arquivo tem conteúdo e não termina em quebra de linha. */
gboolean nv_file_lacks_newline        (GFile *file);
/* `wanted` é o que a configuração pediu; arquivo sem quebra no fim continua sem. */
gboolean nv_fidelity_implicit_newline (GtkSourceBuffer *buffer,
                                       GFile           *file,
                                       gboolean         wanted);

G_END_DECLS
