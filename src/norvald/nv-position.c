/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include "nv-position.h"

char *
nv_buffer_text (GtkTextBuffer *buffer)
{
  GtkTextIter begin, end;

  gtk_text_buffer_get_bounds (buffer, &begin, &end);

  return gtk_text_buffer_get_text (buffer, &begin, &end, TRUE);
}

void
nv_buffer_iter_at_byte (GtkTextBuffer *buffer,
                        guint          byte,
                        GtkTextIter   *iter)
{
  g_autofree char *text = nv_buffer_text (buffer);
  gsize len = strlen (text);
  guint at = MIN (byte, len);

  gtk_text_buffer_get_iter_at_offset (buffer, iter, g_utf8_pointer_to_offset (text, text + at));
}

guint
nv_buffer_byte_at_iter (const GtkTextIter *iter)
{
  GtkTextIter begin;
  g_autofree char *before = NULL;

  gtk_text_buffer_get_start_iter (gtk_text_iter_get_buffer (iter), &begin);
  before = gtk_text_buffer_get_text (gtk_text_iter_get_buffer (iter), &begin, iter, TRUE);

  return strlen (before);
}

guint
nv_text_view_get_top_byte (GtkTextView *view)
{
  GdkRectangle visible;
  GtkTextIter iter;
  int line_top;

  gtk_text_view_get_visible_rect (view, &visible);
  /* 2 px de folga: depois de rolar até uma linha, o topo pode cair na de cima. */
  gtk_text_view_get_line_at_y (view, &iter, visible.y + 2, &line_top);
  gtk_text_iter_set_line_offset (&iter, 0);

  return nv_buffer_byte_at_iter (&iter);
}

void
nv_text_view_scroll_to_byte (GtkTextView *view,
                             guint        byte)
{
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (view);
  GtkTextMark *mark;
  GtkTextIter iter;

  nv_buffer_iter_at_byte (buffer, byte, &iter);
  mark = gtk_text_buffer_get_mark (buffer, "nv-top");
  if (mark == NULL)
    mark = gtk_text_buffer_create_mark (buffer, "nv-top", &iter, TRUE);
  else
    gtk_text_buffer_move_mark (buffer, mark, &iter);

  gtk_text_view_scroll_to_mark (view, mark, 0.0, TRUE, 0.0, 0.0);
}
