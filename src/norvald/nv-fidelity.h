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

/* Há mais de um tipo de quebra de linha (CRLF, LF, CR). */
gboolean nv_newlines_mixed            (const char *text);
/* Chamar logo depois de carregar: lembra se o arquivo veio com quebras misturadas. */
void     nv_fidelity_loaded           (GtkSourceBuffer *buffer,
                                       GFile           *file);
/* O que gravar para cada quebra ficar como está, ou NULL se o arquivo não veio misturado. */
GBytes  *nv_fidelity_mixed_bytes      (GtkSourceBuffer *buffer);

G_END_DECLS
