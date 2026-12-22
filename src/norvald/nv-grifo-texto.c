/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-grifo.h"
#include "nv-grifo-texto.h"
#include "nv-position.h"

gboolean
nv_grifo_no_texto (GtkTextBuffer *buffer,
                   guint          ini,
                   guint          fim,
                   const char    *nota)
{
  g_autofree char *texto = nv_buffer_text (buffer);
  g_autoptr(GArray) edicoes = nv_grifo_edicoes (texto, ini, fim, nota);

  if (edicoes == NULL)
    return FALSE;

  gtk_text_buffer_begin_user_action (buffer);
  /* do fim para o começo: o que falta editar não sai do lugar */
  for (guint i = 0; i < edicoes->len; i++)
    {
      const NvEdicao *e = &g_array_index (edicoes, NvEdicao, i);
      GtkTextIter a, b;

      nv_buffer_iter_at_byte (buffer, e->at, &a);
      if (e->remove)
        {
          nv_buffer_iter_at_byte (buffer, e->at + e->remove, &b);
          gtk_text_buffer_delete (buffer, &a, &b);
        }
      if (e->insert)
        gtk_text_buffer_insert (buffer, &a, e->insert, -1);
    }
  gtk_text_buffer_end_user_action (buffer);

  return TRUE;
}
