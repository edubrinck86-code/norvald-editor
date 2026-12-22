/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include <nv_md_estilo.h>

#include "nv-live.h"
#include "nv-position.h"

#define MAX_LIVE (200 * 1024)

static const char *tag_names[] = {
  "nv-h1", "nv-h2", "nv-h3", "nv-h4", "nv-h5", "nv-h6",
  "nv-bold", "nv-italic", "nv-code", "nv-quote", "nv-done", "nv-grifo", "nv-dim",
};

static GtkTextTag *
ensure_tag (GtkTextBuffer *buffer,
            const char    *name)
{
  GtkTextTag *tag = gtk_text_tag_table_lookup (gtk_text_buffer_get_tag_table (buffer), name);

  if (tag != NULL)
    return tag;

  tag = gtk_text_buffer_create_tag (buffer, name, NULL);

  if (name[3] == 'h')
    {
      static const double sizes[] = NV_MD_TITULO_TAMANHOS;
      int level = name[4] - '1';

      g_object_set (tag, "scale", sizes[level] / NV_MD_CORPO, "weight", level ? 600 : 400, NULL);
      if (level == 0)
        g_object_set (tag, "family", NV_MD_FONTE_TITULO, NULL);
    }
  else if (g_str_equal (name, "nv-bold"))
    g_object_set (tag, "weight", PANGO_WEIGHT_BOLD, NULL);
  else if (g_str_equal (name, "nv-italic") || g_str_equal (name, "nv-quote"))
    g_object_set (tag, "style", PANGO_STYLE_ITALIC, NULL);
  else if (g_str_equal (name, "nv-code"))
    g_object_set (tag, "family", NV_MD_FONTE_MONO, NULL);
  else if (g_str_equal (name, "nv-done"))
    g_object_set (tag, "strikethrough", TRUE, NULL);

  return tag;
}

void
nv_live_clear (GtkTextBuffer *buffer)
{
  GtkTextIter begin, end;

  gtk_text_buffer_get_bounds (buffer, &begin, &end);
  for (guint i = 0; i < G_N_ELEMENTS (tag_names); i++)
    if (gtk_text_tag_table_lookup (gtk_text_buffer_get_tag_table (buffer), tag_names[i]))
      gtk_text_buffer_remove_tag_by_name (buffer, tag_names[i], &begin, &end);
}

/* Aplica em [from, to), posições em bytes dentro da linha. */
static void
apply_range (GtkTextBuffer *buffer,
             int            line,
             const char    *text,
             const char    *from,
             const char    *to,
             const char    *name)
{
  GtkTextIter begin, end;

  if (to <= from)
    return;

  gtk_text_buffer_get_iter_at_line_index (buffer, &begin, line, from - text);
  gtk_text_buffer_get_iter_at_line_index (buffer, &end, line, to - text);
  gtk_text_buffer_apply_tag (buffer, ensure_tag (buffer, name), &begin, &end);
}

/* **negrito**, *itálico*, `código` e [[nota]] numa linha. */
static void
inline_marks (GtkTextBuffer *buffer,
              int            line,
              const char    *text,
              const char    *from,
              const char    *end,
              gboolean       dim)
{
  static const struct { const char *open, *close, *tag; } marks[] = {
    { "`", "`", "nv-code" },
    { "**", "**", "nv-bold" },
    { "*", "*", "nv-italic" },
    { "==", "==", "nv-grifo" },
    { "[[", "]]", NULL },
  };

  for (const char *p = from; p < end;)
    {
      gboolean matched = FALSE;

      for (guint i = 0; i < G_N_ELEMENTS (marks); i++)
        {
          gsize open = strlen (marks[i].open);
          const char *close;

          if (strncmp (p, marks[i].open, open) != 0 || p[open] == ' ' || p[open] == 0)
            continue;
          if (!(close = strstr (p + open + 1, marks[i].close)) || close + strlen (marks[i].close) > end)
            continue;

          if (marks[i].tag != NULL)
            apply_range (buffer, line, text, p + open, close, marks[i].tag);
          if (dim)
            {
              apply_range (buffer, line, text, p, p + open, "nv-dim");
              apply_range (buffer, line, text, close, close + strlen (marks[i].close), "nv-dim");
            }

          /* o grifo pode ter negrito ou ligação dentro */
          if (marks[i].open[0] == '=')
            inline_marks (buffer, line, text, p + open, close, dim);

          p = close + strlen (marks[i].close);
          matched = TRUE;
          break;
        }

      if (!matched)
        p++;
    }
}

void
nv_live_apply (GtkTextBuffer *buffer,
               const GdkRGBA *dim,
               const GdkRGBA *grifo)
{
  g_autofree char *all = NULL;
  g_auto(GStrv) lines = NULL;
  GtkTextIter cursor;
  gboolean fence = FALSE;
  int cursor_line;

  nv_live_clear (buffer);

  if (gtk_text_buffer_get_char_count (buffer) > MAX_LIVE)
    return;

  g_object_set (ensure_tag (buffer, "nv-dim"), "foreground-rgba", dim, NULL);
  g_object_set (ensure_tag (buffer, "nv-grifo"), "background-rgba", grifo, NULL);

  gtk_text_buffer_get_iter_at_mark (buffer, &cursor, gtk_text_buffer_get_insert (buffer));
  cursor_line = gtk_text_iter_get_line (&cursor);

  all = nv_buffer_text (buffer);
  lines = g_strsplit (all, "\n", -1);

  for (int i = 0; lines[i] && i < gtk_text_buffer_get_line_count (buffer); i++)
    {
      char *text = lines[i];
      gsize len = strlen (text);
      const char *p = text, *end;
      /* na linha do cursor as marcas aparecem inteiras */
      gboolean away = i != cursor_line;

      if (len && text[len - 1] == '\r')
        text[--len] = 0;
      end = text + len;

      /* o índice por byte do GTK exige ficar dentro da linha */
      while (*p == ' ')
        p++;

      if (g_str_has_prefix (p, "```") || g_str_has_prefix (p, "~~~"))
        {
          fence = !fence;
          apply_range (buffer, i, text, text, end, "nv-code");
          if (away)
            apply_range (buffer, i, text, text, end, "nv-dim");
          continue;
        }
      if (fence)
        {
          apply_range (buffer, i, text, text, end, "nv-code");
          continue;
        }

      if (*p == '#')
        {
          int level = strspn (p, "#");

          if (level <= 6 && p[level] == ' ')
            {
              char name[] = "nv-h1";

              name[4] = '0' + level;
              apply_range (buffer, i, text, p, end, name);
              if (away)
                apply_range (buffer, i, text, p, p + level + 1, "nv-dim");
              p += level + 1;
            }
        }
      else if (*p == '>')
        {
          apply_range (buffer, i, text, p, end, "nv-quote");
          if (away)
            apply_range (buffer, i, text, p, p + 1, "nv-dim");
          p++;
        }
      else if ((*p == '-' || *p == '*' || *p == '+') && p[1] == ' ')
        {
          if (away)
            apply_range (buffer, i, text, p, p + 1, "nv-dim");
          p += 2;
          if ((g_str_has_prefix (p, "[x]") || g_str_has_prefix (p, "[X]")) && p[3] == ' ')
            apply_range (buffer, i, text, p + 4, end, "nv-done");
        }

      if (p < end)
        inline_marks (buffer, i, text, p, end, away);
    }
}
