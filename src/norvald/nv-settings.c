/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-logic.h"
#include "nv-settings.h"

GSettings *
nv_settings (void)
{
  static GSettings *settings;

  if (settings == NULL)
    settings = g_settings_new (NV_SETTINGS_ID);

  return settings;
}

const char *
nv_settings_notes_dir (void)
{
  static char *dir;
  g_autofree char *configured = g_settings_get_string (nv_settings (), "notes-folder");
  g_autofree char *wanted = NULL;

  if (configured[0] == '/')
    wanted = g_strdup (configured);
  else if (configured[0] == '~' && configured[1] == '/')
    wanted = g_build_filename (g_get_home_dir (), configured + 2, NULL);
  else
    {
      const char *documents = g_get_user_special_dir (G_USER_DIRECTORY_DOCUMENTS);
      g_autofree char *fallback = g_build_filename (g_get_home_dir (), "Documentos", NULL);

      wanted = g_build_filename (documents ? documents : fallback, "Notas", NULL);
    }

  g_free (dir);
  dir = g_canonicalize_filename (wanted, NULL);

  return dir;
}

gboolean
nv_settings_is_note (GFile *file)
{
  g_autofree char *path = file ? g_file_get_path (file) : NULL;
  const char *root = nv_settings_notes_dir ();
  gsize len = strlen (root);

  return path != NULL && nv_is_markdown_name (path) &&
         strncmp (path, root, len) == 0 && path[len] == '/';
}
