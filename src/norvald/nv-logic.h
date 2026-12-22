/* Lógica pura: nomes de arquivo, [[ligações]], endereços. Só GLib.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

gboolean nv_is_markdown_name (const char *name);
/* Nome de arquivo seguro, sem extensão; nunca vazio. */
char    *nv_safe_filename    (const char *title);
/* Se o cursor está dentro de um "[[" ainda aberto, o que já foi digitado; senão NULL. */
char    *nv_wiki_partial     (const char *line_before_cursor);
/* [[alvo#âncora|rótulo]] que cobre o caractere `column` da linha. */
gboolean nv_wiki_at          (const char *line,
                              guint       column,
                              char      **target,
                              char      **anchor);
/* Endereço de [rótulo](url) que cobre o caractere `column`. */
char    *nv_link_at          (const char *line,
                              guint       column);
/* Só o que pode ser entregue ao sistema a partir de um texto de terceiros. */
gboolean nv_uri_allowed      (const char *uri);
guint    nv_word_count       (const char *text);
/* Minúsculas sem acento, para busca. */
char    *nv_fold             (const char *text);

G_END_DECLS
