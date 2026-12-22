/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include <glib/gstdio.h>
#include <nv_md.h>

#include "nv-front.h"
#include "nv-logic.h"
#include "nv-notes.h"

#define MAX_NOTES 5000
#define MAX_DEPTH 4
#define MAX_READ (512 * 1024)

static void
note_free (gpointer data)
{
  NvNote *note = data;

  g_free (note->path);
  g_free (note->notebook);
  g_free (note->name);
  g_free (note->snippet);
  g_free (note->content);
  g_free (note->folded);
  g_ptr_array_unref (note->tags);
  g_free (note);
}

static char *
read_start (const char *path)
{
  g_autoptr(GFile) file = g_file_new_for_path (path);
  g_autoptr(GFileInputStream) stream = g_file_read (file, NULL, NULL);
  char *buffer;
  gsize len = 0;
  char *valid;

  if (stream == NULL)
    return g_strdup ("");

  buffer = g_malloc (MAX_READ + 1);
  if (!g_input_stream_read_all (G_INPUT_STREAM (stream), buffer, MAX_READ, &len, NULL, NULL))
    len = 0;
  buffer[len] = 0;
  valid = g_utf8_make_valid (buffer, len);
  g_free (buffer);

  return valid;
}

/* Primeira linha de texto corrido, sem cabeçalho, título nem marcas. */
static char *
make_snippet (const char *content)
{
  g_auto(GStrv) lines = NULL;
  g_autofree char *head = g_strndup (content, 4000);
  gboolean front = FALSE, fence = FALSE;

  lines = g_strsplit (head, "\n", 80);

  for (guint i = 0; lines[i]; i++)
    {
      const char *line = g_strstrip (lines[i]);
      GString *out;

      if (i == 0 && g_str_has_suffix (line, "---"))
        {
          front = TRUE;
          continue;
        }
      if (front)
        {
          front = !g_str_equal (line, "---");
          continue;
        }
      if (g_str_has_prefix (line, "```") || g_str_has_prefix (line, "~~~"))
        {
          fence = !fence;
          continue;
        }
      if (fence || line[0] == 0 || line[0] == '#' || line[0] == '|' || g_str_has_prefix (line, ":::") ||
          g_str_has_prefix (line, "> [!") || g_str_has_prefix (line, "---"))
        continue;

      out = g_string_new (NULL);
      for (const char *p = line; *p && out->len < 120; p++)
        {
          /* de [texto](endereço) fica só o texto */
          if (p[0] == ']' && p[1] == '(' && strchr (p, ')') != NULL)
            p = strchr (p, ')');
          else if (!strchr ("*_=~`>[]", *p))
            g_string_append_c (out, *p);
        }
      if (out->len)
        {
          g_autofree char *cut = g_string_free (out, FALSE);
          return g_utf8_make_valid (g_strstrip (cut), -1);
        }
      g_string_free (out, TRUE);
    }

  return g_strdup ("");
}

static void
read_meta (NvNote *note)
{
  g_autofree char *pinned = nv_front_get (note->content, "fixada");
  g_autofree char *origin = nv_front_get (note->content, "origem");

  note->pinned = pinned != NULL && g_ascii_strcasecmp (pinned, "sim") == 0;
  note->ai = origin != NULL && g_ascii_strcasecmp (origin, "ia") == 0;
  note->tags = g_ptr_array_new_with_free_func (g_free);

  if (strchr (note->content, '#') != NULL)
    {
      nv_md_doc *doc = nv_md_parse (note->content, strlen (note->content));

      for (size_t i = 0; i < nv_md_n_links (doc); i++)
        {
          g_autofree char *tag = NULL;
          nv_md_run run;

          nv_md_get_link (doc, i, &run);
          if (run.kind != NV_MD_TAG)
            continue;

          tag = g_strconcat ("#", run.target[0] == '#' ? run.target + 1 : run.target, NULL);
          if (!nv_note_has_tag (note, tag))
            g_ptr_array_add (note->tags, g_steal_pointer (&tag));
        }
      nv_md_free (doc);
    }
}

static void
scan_dir (NvNotes    *notes,
          const char *dir,
          const char *relative,
          int         depth)
{
  g_autoptr(GDir) handle = g_dir_open (dir, 0, NULL);
  const char *entry;

  if (handle == NULL)
    return;

  while ((entry = g_dir_read_name (handle)) && notes->notes->len < MAX_NOTES)
    {
      g_autofree char *path = g_build_filename (dir, entry, NULL);
      GStatBuf st;

      /* ocultos e atalhos para fora ficam de fora */
      if (entry[0] == '.' || g_lstat (path, &st) != 0)
        continue;

      if (S_ISDIR (st.st_mode))
        {
          if (depth < MAX_DEPTH)
            {
              char *rel = relative[0] ? g_build_filename (relative, entry, NULL) : g_strdup (entry);

              g_ptr_array_add (notes->notebooks, rel);
              scan_dir (notes, path, rel, depth + 1);
            }
        }
      else if (S_ISREG (st.st_mode) && nv_is_markdown_name (entry))
        {
          NvNote *note = g_new0 (NvNote, 1);
          g_autofree char *both = NULL;

          note->path = g_strdup (path);
          note->notebook = g_strdup (relative);
          note->name = g_strndup (entry, strrchr (entry, '.') - entry);
          note->content = read_start (path);
          note->snippet = make_snippet (note->content);
          note->mtime = st.st_mtime;
          read_meta (note);
          both = g_strconcat (note->name, "\n", note->content, NULL);
          note->folded = nv_fold (both);
          g_ptr_array_add (notes->notes, note);
        }
    }
}

static int
by_mtime (gconstpointer a,
          gconstpointer b)
{
  const NvNote *na = *(const NvNote **)a;
  const NvNote *nb = *(const NvNote **)b;

  if (na->pinned != nb->pinned)
    return na->pinned ? -1 : 1;

  if (na->mtime != nb->mtime)
    return na->mtime < nb->mtime ? 1 : -1;

  return g_utf8_collate (na->name, nb->name);
}

static int
by_name (gconstpointer a,
         gconstpointer b)
{
  return g_utf8_collate (*(const char **)a, *(const char **)b);
}

NvNotes *
nv_notes_scan (const char *root)
{
  NvNotes *notes = g_new0 (NvNotes, 1);

  notes->root = g_strdup (root);
  notes->notes = g_ptr_array_new_with_free_func (note_free);
  notes->notebooks = g_ptr_array_new_with_free_func (g_free);
  scan_dir (notes, root, "", 0);
  g_ptr_array_sort (notes->notes, by_mtime);
  g_ptr_array_sort (notes->notebooks, by_name);

  return notes;
}

void
nv_notes_free (NvNotes *notes)
{
  if (notes == NULL)
    return;

  g_ptr_array_unref (notes->notes);
  g_ptr_array_unref (notes->notebooks);
  g_free (notes->root);
  g_free (notes);
}

gboolean
nv_note_matches (const NvNote *note,
                 const char   *folded_query)
{
  return folded_query == NULL || folded_query[0] == 0 || strstr (note->folded, folded_query) != NULL;
}

const NvNote *
nv_notes_resolve (const NvNotes *notes,
                  const char    *target,
                  const char    *near_dir)
{
  g_autofree char *wanted = NULL;
  g_autofree char *trimmed = g_strdup (target);
  const NvNote *found = NULL;

  g_strstrip (trimmed);
  if (nv_is_markdown_name (trimmed))
    *strrchr (trimmed, '.') = 0;
  wanted = nv_fold (trimmed);

  for (guint i = 0; i < notes->notes->len; i++)
    {
      const NvNote *note = g_ptr_array_index (notes->notes, i);
      g_autofree char *name = NULL;
      g_autofree char *dir = NULL;

      /* "caderno/nota" também vale */
      if (strchr (wanted, '/') && note->notebook[0])
        {
          g_autofree char *full = g_build_filename (note->notebook, note->name, NULL);
          name = nv_fold (full);
        }
      else
        {
          name = nv_fold (note->name);
        }

      if (!g_str_equal (name, wanted))
        continue;

      dir = g_path_get_dirname (note->path);
      if (near_dir != NULL && g_str_equal (dir, near_dir))
        return note;
      if (found == NULL)
        found = note;
    }

  return found;
}

GPtrArray *
nv_notes_backlinks (const NvNotes *notes,
                    const char    *path)
{
  GPtrArray *out = g_ptr_array_new ();

  for (guint i = 0; i < notes->notes->len; i++)
    {
      const NvNote *note = g_ptr_array_index (notes->notes, i);
      g_autofree char *dir = NULL;
      nv_md_doc *doc;

      if (g_str_equal (note->path, path) || strstr (note->content, "[[") == NULL)
        continue;

      dir = g_path_get_dirname (note->path);
      doc = nv_md_parse (note->content, strlen (note->content));

      for (size_t l = 0; l < nv_md_n_links (doc); l++)
        {
          const NvNote *to;
          nv_md_run wiki;

          nv_md_get_link (doc, l, &wiki);
          if (wiki.kind != NV_MD_WIKILINK)
            continue;

          to = nv_notes_resolve (notes, wiki.target, dir);
          if (to != NULL && g_str_equal (to->path, path))
            {
              g_ptr_array_add (out, (gpointer)note);
              break;
            }
        }

      nv_md_free (doc);
    }

  return out;
}

/* "dir/Nome.md", com número se já existir. */
static char *
free_path (const char *dir,
           const char *name,
           const char *extension)
{
  for (guint i = 1; i < 1000; i++)
    {
      g_autofree char *base = i == 1 ? g_strconcat (name, extension, NULL)
                                     : g_strdup_printf ("%s %u%s", name, i, extension);
      char *path = g_build_filename (dir, base, NULL);

      if (!g_file_test (path, G_FILE_TEST_EXISTS))
        return path;
      g_free (path);
    }

  return NULL;
}

static gboolean
write_new (const char *path,
           const char *data,
           gsize       len,
           GError    **error)
{
  g_autoptr(GFile) file = g_file_new_for_path (path);
  g_autoptr(GFileOutputStream) stream = g_file_create (file, G_FILE_CREATE_NONE, NULL, error);

  return stream != NULL &&
         g_output_stream_write_all (G_OUTPUT_STREAM (stream), data, len, NULL, NULL, error) &&
         g_output_stream_close (G_OUTPUT_STREAM (stream), NULL, error);
}

char *
nv_notes_create (const char *dir,
                 const char *title,
                 GError    **error)
{
  g_autofree char *name = nv_safe_filename (title);
  g_autofree char *path = NULL;
  g_autofree char *content = NULL;

  g_mkdir_with_parents (dir, 0700);
  if (!(path = free_path (dir, name, ".md")))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "Já existem notas demais com esse nome");
      return NULL;
    }

  content = g_strdup_printf ("# %s\n\n", title && title[0] ? title : name);
  if (!write_new (path, content, strlen (content), error))
    return NULL;

  return g_steal_pointer (&path);
}

char *
nv_notes_create_notebook (const char *root,
                          const char *title,
                          GError    **error)
{
  g_autofree char *name = nv_safe_filename (title);
  g_autofree char *path = g_build_filename (root, name, NULL);
  g_autoptr(GFile) file = g_file_new_for_path (path);

  g_mkdir_with_parents (root, 0700);
  if (!g_file_make_directory (file, NULL, error))
    return NULL;

  return g_steal_pointer (&path);
}

static char *
move_to (const char *path,
         const char *target,
         GError    **error)
{
  g_autoptr(GFile) from = g_file_new_for_path (path);
  g_autoptr(GFile) to = g_file_new_for_path (target);

  /* sem G_FILE_COPY_OVERWRITE: nunca passa por cima de outra nota */
  if (!g_file_move (from, to, G_FILE_COPY_NOFOLLOW_SYMLINKS, NULL, NULL, NULL, error))
    return NULL;

  return g_strdup (target);
}

char *
nv_notes_rename (const char *path,
                 const char *title,
                 GError    **error)
{
  g_autofree char *name = nv_safe_filename (title);
  g_autofree char *dir = g_path_get_dirname (path);
  g_autofree char *base = g_path_get_basename (path);
  const char *extension = strrchr (base, '.');
  g_autofree char *wanted = g_strconcat (name, extension ? extension : ".md", NULL);
  g_autofree char *target = g_build_filename (dir, wanted, NULL);

  if (g_str_equal (target, path))
    return g_steal_pointer (&target);

  return move_to (path, target, error);
}

char *
nv_notes_move (const char *path,
               const char *dir,
               GError    **error)
{
  g_autofree char *base = g_path_get_basename (path);
  g_autofree char *target = g_build_filename (dir, base, NULL);

  if (g_str_equal (target, path))
    return g_steal_pointer (&target);

  return move_to (path, target, error);
}

gboolean
nv_notes_trash (const char *path,
                GError    **error)
{
  g_autoptr(GFile) file = g_file_new_for_path (path);

  return g_file_trash (file, NULL, error);
}

gboolean
nv_note_has_tag (const NvNote *note,
                 const char   *tag)
{
  g_autofree char *wanted = nv_fold (tag);

  for (guint i = 0; i < note->tags->len; i++)
    {
      g_autofree char *have = nv_fold (g_ptr_array_index (note->tags, i));

      if (g_str_equal (have, wanted))
        return TRUE;
    }

  return FALSE;
}

GPtrArray *
nv_notes_tags (const NvNotes *notes)
{
  g_autoptr(GHashTable) seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  GPtrArray *tags = g_ptr_array_new_with_free_func (g_free);

  for (guint i = 0; i < notes->notes->len; i++)
    {
      const NvNote *note = g_ptr_array_index (notes->notes, i);

      for (guint t = 0; t < note->tags->len; t++)
        {
          const char *tag = g_ptr_array_index (note->tags, t);

          if (g_hash_table_add (seen, nv_fold (tag)))
            g_ptr_array_add (tags, g_strdup (tag));
        }
    }
  g_ptr_array_sort (tags, by_name);

  return tags;
}

gboolean
nv_notes_set_pinned (const char *path,
                     gboolean    pinned,
                     GError    **error)
{
  g_autoptr(GFile) file = g_file_new_for_path (path);
  g_autoptr(GFileInfo) info = NULL;
  g_autofree char *content = NULL;
  g_autofree char *changed = NULL;
  gsize len = 0;

  if (!(info = g_file_query_info (file, G_FILE_ATTRIBUTE_TIME_MODIFIED "," G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC,
                                  G_FILE_QUERY_INFO_NONE, NULL, error)) ||
      !g_file_load_contents (file, NULL, &content, &len, NULL, error))
    return FALSE;

  if (strlen (content) != len || !g_utf8_validate (content, len, NULL))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "A nota não é texto UTF-8");
      return FALSE;
    }

  changed = nv_front_set (content, "fixada", pinned ? "sim" : NULL);
  if (!g_file_replace_contents (file, changed, strlen (changed), NULL, FALSE, G_FILE_CREATE_NONE, NULL, NULL, error))
    return FALSE;

  /* fixar não é editar: a nota não vai para "Hoje" */
  g_file_set_attributes_from_info (file, info, G_FILE_QUERY_INFO_NONE, NULL, NULL);

  return TRUE;
}

char *
nv_notes_relink (const NvNotes *notes,
                 const char    *content,
                 const char    *dir,
                 const char    *old_path,
                 const char    *new_name)
{
  GString *out;
  nv_md_doc *doc;
  const char *done = content;

  /* nome com estes sinais quebraria a ligação */
  if (strpbrk (new_name, "[]|#") != NULL || strstr (content, "[[") == NULL)
    return NULL;

  out = g_string_new (NULL);
  doc = nv_md_parse (content, strlen (content));

  for (const char *open = content; (open = strstr (open, "[[")); open += 2)
    {
      const char *inner = open + 2;
      const char *close = strstr (inner, "]]");
      const char *end, *name;
      g_autofree char *target = NULL;
      const NvNote *to;
      gboolean real = FALSE;

      if (close == NULL)
        break;

      /* só ligação de verdade: o que está em código fica */
      for (size_t i = 0; i < nv_md_n_links (doc) && !real; i++)
        {
          nv_md_run run;

          nv_md_get_link (doc, i, &run);
          real = run.kind == NV_MD_WIKILINK &&
                 run.start < (size_t)(close + 2 - content) && run.end > (size_t)(open - content);
        }
      if (!real)
        continue;

      end = inner + strcspn (inner, "|#]\n");
      while (end > inner && (end[-1] == '\\' || end[-1] == ' '))
        end--;
      while (inner < end && *inner == ' ')
        inner++;
      if (end == inner)
        continue;

      target = g_strndup (inner, end - inner);
      to = nv_notes_resolve (notes, target, dir);
      if (to == NULL || !g_str_equal (to->path, old_path))
        continue;

      /* "caderno/nota.md": troca só o nome */
      name = g_strrstr_len (inner, end - inner, "/");
      name = name ? name + 1 : inner;
      if (nv_is_markdown_name (target))
        end = g_strrstr_len (name, end - name, ".");

      g_string_append_len (out, done, name - done);
      g_string_append (out, new_name);
      done = end;
    }

  nv_md_free (doc);
  if (done == content)
    {
      g_string_free (out, TRUE);
      return NULL;
    }
  g_string_append (out, done);

  return g_string_free (out, FALSE);
}
