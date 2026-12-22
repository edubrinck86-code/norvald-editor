/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <glib/gstdio.h>

#include "nv-logic.h"
#include "nv-trash.h"

static void
trashed_free (gpointer data)
{
  NvTrashed *item = data;

  g_free (item->path);
  g_free (item->file);
  g_free (item->info);
  g_free (item->deleted);
  g_free (item);
}

/* Onde começa o sistema de arquivos de `path`. */
static char *
top_dir (const char *path)
{
  char *dir = g_strdup (path);
  GStatBuf here, up;

  if (g_stat (dir, &here) != 0)
    return dir;

  for (;;)
    {
      char *parent = g_path_get_dirname (dir);

      if (g_str_equal (parent, dir) || g_stat (parent, &up) != 0 || up.st_dev != here.st_dev)
        {
          g_free (parent);
          return dir;
        }
      g_free (dir);
      dir = parent;
    }
}

/* `top` é NULL na Lixeira da pasta pessoal, onde o caminho já é absoluto. */
static void
read_trash (GPtrArray  *items,
            const char *trash,
            const char *top,
            const char *root)
{
  g_autofree char *infos = g_build_filename (trash, "info", NULL);
  g_autofree char *inside = g_strconcat (root, G_DIR_SEPARATOR_S, NULL);
  g_autoptr(GDir) dir = g_dir_open (infos, 0, NULL);
  const char *name;

  while (dir != NULL && (name = g_dir_read_name (dir)))
    {
      g_autoptr(GKeyFile) key = g_key_file_new ();
      g_autofree char *info = g_build_filename (infos, name, NULL);
      g_autofree char *escaped = NULL;
      g_autofree char *raw = NULL;
      g_autofree char *path = NULL;
      g_autofree char *base = NULL;
      g_autofree char *file = NULL;
      NvTrashed *item;

      if (!g_str_has_suffix (name, ".trashinfo") ||
          !g_key_file_load_from_file (key, info, G_KEY_FILE_NONE, NULL) ||
          !(escaped = g_key_file_get_string (key, "Trash Info", "Path", NULL)) ||
          !(raw = g_uri_unescape_string (escaped, NULL)))
        continue;

      if (g_path_is_absolute (raw))
        path = g_strdup (raw);
      else if (top != NULL)
        path = g_build_filename (top, raw, NULL);
      else
        continue;

      if (!g_str_has_prefix (path, inside) || !nv_is_markdown_name (path) || strstr (path, "/../"))
        continue;

      base = g_strndup (name, strlen (name) - strlen (".trashinfo"));
      file = g_build_filename (trash, "files", base, NULL);
      if (!g_file_test (file, G_FILE_TEST_IS_REGULAR))
        continue;

      item = g_new0 (NvTrashed, 1);
      item->path = g_steal_pointer (&path);
      item->file = g_steal_pointer (&file);
      item->info = g_steal_pointer (&info);
      item->deleted = g_key_file_get_string (key, "Trash Info", "DeletionDate", NULL);
      g_ptr_array_add (items, item);
    }
}

static int
newest_first (gconstpointer a,
              gconstpointer b)
{
  const NvTrashed *ta = *(const NvTrashed **)a;
  const NvTrashed *tb = *(const NvTrashed **)b;

  return g_strcmp0 (tb->deleted, ta->deleted);
}

GPtrArray *
nv_trash_list (const char *root)
{
  GPtrArray *items = g_ptr_array_new_with_free_func (trashed_free);
  g_autofree char *home = g_build_filename (g_get_user_data_dir (), "Trash", NULL);
  g_autofree char *top = top_dir (root);
  g_autofree char *uid = g_strdup_printf ("%u", (guint)getuid ());
  g_autofree char *dotted = g_strconcat (".Trash-", uid, NULL);
  g_autofree char *shared = g_build_filename (top, ".Trash", uid, NULL);
  g_autofree char *own = g_build_filename (top, dotted, NULL);

  read_trash (items, home, NULL, root);
  read_trash (items, shared, top, root);
  read_trash (items, own, top, root);
  g_ptr_array_sort (items, newest_first);

  return items;
}

gboolean
nv_trash_restore (const NvTrashed  *item,
                  GError          **error)
{
  g_autoptr(GFile) from = g_file_new_for_path (item->file);
  g_autoptr(GFile) to = g_file_new_for_path (item->path);
  g_autofree char *parent = g_path_get_dirname (item->path);

  g_mkdir_with_parents (parent, 0755);
  if (!g_file_move (from, to, G_FILE_COPY_NOFOLLOW_SYMLINKS, NULL, NULL, NULL, error))
    return FALSE;

  g_unlink (item->info);

  return TRUE;
}

gboolean
nv_trash_undo (const char  *root,
               const char  *path,
               GError     **error)
{
  g_autoptr(GPtrArray) items = nv_trash_list (root);

  for (guint i = 0; i < items->len; i++)
    {
      const NvTrashed *item = g_ptr_array_index (items, i);

      if (g_str_equal (item->path, path))
        return nv_trash_restore (item, error);
    }

  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "A nota não está mais na Lixeira");

  return FALSE;
}

gboolean
nv_trash_purge (const NvTrashed  *item,
                GError          **error)
{
  g_autoptr(GFile) file = g_file_new_for_path (item->file);

  if (!g_file_delete (file, NULL, error))
    return FALSE;

  g_unlink (item->info);

  return TRUE;
}
