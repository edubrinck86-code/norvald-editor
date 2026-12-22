/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include "nv-fidelity.h"

gboolean
nv_file_lacks_newline (GFile *file)
{
  g_autoptr(GFileInputStream) stream = NULL;
  char last = 0;

  if (file == NULL || !g_file_is_native (file) || !(stream = g_file_read (file, NULL, NULL)))
    return FALSE;

  if (!g_seekable_seek (G_SEEKABLE (stream), -1, G_SEEK_END, NULL, NULL) ||
      g_input_stream_read (G_INPUT_STREAM (stream), &last, 1, NULL, NULL) != 1)
    return FALSE;

  return last != '\n' && last != '\r';
}

gboolean
nv_fidelity_implicit_newline (GtkSourceBuffer *buffer,
                              GFile           *file,
                              gboolean         wanted)
{
  gpointer known = g_object_get_data (G_OBJECT (buffer), "nv-lacks-newline");

  /* 1 = sem quebra no fim, 2 = com; visto uma vez, antes de carregar. */
  if (known == NULL && file != NULL)
    {
      known = GINT_TO_POINTER (nv_file_lacks_newline (file) ? 1 : 2);
      g_object_set_data (G_OBJECT (buffer), "nv-lacks-newline", known);
    }

  return GPOINTER_TO_INT (known) == 1 ? FALSE : wanted;
}

gboolean
nv_newlines_mixed (const char *text)
{
  gboolean crlf = FALSE, lf = FALSE, cr = FALSE;

  for (const char *p = text; *p; p++)
    {
      if (p[0] == '\r' && p[1] == '\n')
        {
          crlf = TRUE;
          p++;
        }
      else if (*p == '\n')
        lf = TRUE;
      else if (*p == '\r')
        cr = TRUE;
    }

  return crlf + lf + cr > 1;
}

/* A quebra que encerra o arquivo: o carregador a tira do buffer. */
static const char *
file_tail (GFile *file)
{
  g_autoptr(GFileInputStream) stream = NULL;
  char end[2] = { 0, 0 };
  gsize n = 0;

  if (!g_file_is_native (file) || !(stream = g_file_read (file, NULL, NULL)))
    return "";

  if (g_seekable_seek (G_SEEKABLE (stream), -2, G_SEEK_END, NULL, NULL))
    g_input_stream_read_all (G_INPUT_STREAM (stream), end, 2, &n, NULL, NULL);
  else if (g_input_stream_read_all (G_INPUT_STREAM (stream), end + 1, 1, &n, NULL, NULL))
    n = 1;

  if (end[0] == '\r' && end[1] == '\n')
    return "\r\n";

  return end[1] == '\n' ? "\n" : end[1] == '\r' ? "\r" : "";
}

static char *
buffer_contents (GtkSourceBuffer *buffer,
                 const char      *tail)
{
  GtkTextIter begin, end;
  g_autofree char *text = NULL;

  gtk_text_buffer_get_bounds (GTK_TEXT_BUFFER (buffer), &begin, &end);
  text = gtk_text_buffer_get_text (GTK_TEXT_BUFFER (buffer), &begin, &end, TRUE);

  if (!gtk_source_buffer_get_implicit_trailing_newline (buffer))
    return g_steal_pointer (&text);

  return g_strconcat (text, tail[0] ? tail : "\n", NULL);
}

void
nv_fidelity_loaded (GtkSourceBuffer *buffer,
                    GFile           *file)
{
  const char *tail = file ? file_tail (file) : "";
  g_autofree char *text = buffer_contents (buffer, tail);

  g_object_set_data (G_OBJECT (buffer), "nv-mixed-tail",
                     nv_newlines_mixed (text) ? (gpointer)g_intern_string (tail) : NULL);
}

GBytes *
nv_fidelity_mixed_bytes (GtkSourceBuffer *buffer)
{
  const char *tail = g_object_get_data (G_OBJECT (buffer), "nv-mixed-tail");
  char *text;

  if (tail == NULL)
    return NULL;

  text = buffer_contents (buffer, tail);

  return g_bytes_new_take (text, strlen (text));
}
