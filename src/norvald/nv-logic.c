/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include "nv-logic.h"

gboolean
nv_is_markdown_name (const char *name)
{
  const char *dot = name ? strrchr (name, '.') : NULL;

  return dot != NULL && (g_ascii_strcasecmp (dot, ".md") == 0 ||
                         g_ascii_strcasecmp (dot, ".markdown") == 0 ||
                         g_ascii_strcasecmp (dot, ".mkd") == 0);
}

char *
nv_safe_filename (const char *title)
{
  g_autofree char *valid = g_utf8_make_valid (title ? title : "", -1);
  GString *out = g_string_new (NULL);
  guint n = 0;

  for (const char *p = valid; *p && n < 80; p = g_utf8_next_char (p))
    {
      gunichar c = g_utf8_get_char (p);

      if (g_unichar_iscntrl (c) || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
          c == '"' || c == '<' || c == '>' || c == '|' || c == '#' || c == '[' || c == ']' || c == '^')
        c = ' ';

      /* sem espaços repetidos, sem começar por ponto ou espaço */
      if (c == ' ' && (out->len == 0 || out->str[out->len - 1] == ' '))
        continue;
      if (c == '.' && out->len == 0)
        continue;

      g_string_append_unichar (out, c);
      n++;
    }

  while (out->len && (out->str[out->len - 1] == ' ' || out->str[out->len - 1] == '.'))
    g_string_truncate (out, out->len - 1);

  if (out->len == 0)
    g_string_assign (out, "Sem título");

  return g_string_free (out, FALSE);
}

char *
nv_wiki_partial (const char *line)
{
  const char *open = NULL;

  for (const char *p = line; (p = strstr (p, "[[")); p += 2)
    open = p;

  if (open == NULL || strstr (open + 2, "]]") != NULL || strchr (open + 2, '|') != NULL ||
      strchr (open + 2, '[') != NULL)
    return NULL;

  return g_strdup (open + 2);
}

gboolean
nv_wiki_at (const char *line,
            guint       column,
            char      **target,
            char      **anchor)
{
  for (const char *p = line; (p = strstr (p, "[[")); p += 2)
    {
      const char *end = strstr (p + 2, "]]");
      glong first, last;
      g_autofree char *inner = NULL;
      char *bar, *hash;

      if (end == NULL)
        break;

      first = g_utf8_pointer_to_offset (line, p);
      last = g_utf8_pointer_to_offset (line, end + 2);
      if ((glong)column < first || (glong)column >= last)
        continue;

      inner = g_strndup (p + 2, end - p - 2);
      if ((bar = strchr (inner, '|')))
        *bar = 0;
      if ((hash = strchr (inner, '#')))
        *hash = 0;

      if (target)
        *target = g_strstrip (g_strdup (inner));
      if (anchor)
        *anchor = g_strstrip (g_strdup (hash ? hash + 1 : ""));

      return TRUE;
    }

  return FALSE;
}

char *
nv_link_at (const char *line,
            guint       column)
{
  for (const char *p = line; (p = strchr (p, '[')); p++)
    {
      const char *mid = strstr (p, "](");
      const char *end = mid ? strchr (mid + 2, ')') : NULL;
      glong first, last;

      if (end == NULL)
        break;

      first = g_utf8_pointer_to_offset (line, p);
      last = g_utf8_pointer_to_offset (line, end + 1);
      if ((glong)column >= first && (glong)column < last)
        return g_strndup (mid + 2, end - mid - 2);
    }

  return NULL;
}

gboolean
nv_uri_allowed (const char *uri)
{
  g_autofree char *scheme = uri ? g_uri_parse_scheme (uri) : NULL;

  return scheme != NULL &&
         (g_ascii_strcasecmp (scheme, "norvald") == 0 ||
          g_ascii_strcasecmp (scheme, "http") == 0 ||
          g_ascii_strcasecmp (scheme, "https") == 0 ||
          g_ascii_strcasecmp (scheme, "mailto") == 0);
}

guint
nv_word_count (const char *text)
{
  guint n = 0;
  gboolean inside = FALSE;

  for (const char *p = text; p && *p; p = g_utf8_next_char (p))
    {
      gunichar c = g_utf8_get_char (p);
      gboolean word = g_unichar_isalnum (c);

      /* apóstrofo e hífen no meio não partem a palavra */
      if (inside && (c == '\'' || c == '-' || c == 0x2019))
        continue;
      if (word && !inside)
        n++;
      inside = word;
    }

  return n;
}

char *
nv_fold (const char *text)
{
  g_autofree char *valid = g_utf8_make_valid (text ? text : "", -1);
  g_autofree char *decomposed = g_utf8_normalize (valid, -1, G_NORMALIZE_NFD);
  GString *out = g_string_new (NULL);

  for (const char *p = decomposed; *p; p = g_utf8_next_char (p))
    {
      gunichar c = g_utf8_get_char (p);

      if (g_unichar_type (c) != G_UNICODE_NON_SPACING_MARK)
        g_string_append_unichar (out, g_unichar_tolower (c));
    }

  return g_string_free (out, FALSE);
}
