/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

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
