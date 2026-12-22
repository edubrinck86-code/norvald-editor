/* A posição é um byte do texto; vale na leitura e na edição.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

char *nv_buffer_text             (GtkTextBuffer *buffer);
void  nv_buffer_iter_at_byte     (GtkTextBuffer *buffer,
                                  guint          byte,
                                  GtkTextIter   *iter);
guint nv_buffer_byte_at_iter     (const GtkTextIter *iter);
/* Começo da linha que está no topo da vista. */
guint nv_text_view_get_top_byte  (GtkTextView *view);
void  nv_text_view_scroll_to_byte (GtkTextView *view,
                                   guint        byte);

G_END_DECLS
