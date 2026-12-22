/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include "nv-front.h"

typedef struct
{
  const char *open;   /* a linha "---" de abertura */
  const char *body;   /* primeira linha de dentro */
  const char *close;  /* a linha de fechamento */
  const char *after;  /* o que vem depois dela */
} Header;

static const char *
next_line (const char *line)
{
  const char *end = strchr (line, '\n');

  return end ? end + 1 : line + strlen (line);
}

static gboolean
is_line (const char *line,
         const char *word)
{
  gsize len = strcspn (line, "\r\n");

  while (len && (line[len - 1] == ' ' || line[len - 1] == '\t'))
    len--;

  return len == strlen (word) && strncmp (line, word, len) == 0;
}

static const char *
skip_bom (const char *content)
{
  return g_str_has_prefix (content, "\xEF\xBB\xBF") ? content + 3 : content;
}

static gboolean
find_header (const char *content,
             Header     *out)
{
  const char *start = skip_bom (content);

  if (!is_line (start, "---"))
    return FALSE;

  for (const char *line = next_line (start); *line; line = next_line (line))
    {
      if (is_line (line, "---") || is_line (line, "..."))
        {
          out->open = start;
          out->body = next_line (start);
          out->close = line;
          out->after = next_line (line);
          return TRUE;
        }
    }

  return FALSE;
}

/* A linha da chave dentro do cabeçalho, ou NULL. */
static const char *
find_key (const Header *header,
          const char   *key)
{
  gsize len = strlen (key);

  for (const char *line = header->body; line < header->close; line = next_line (line))
    {
      if (g_ascii_strncasecmp (line, key, len) == 0 && line[len] == ':')
        return line;
    }

  return NULL;
}

char *
nv_front_get (const char *content,
              const char *key)
{
  Header header;
  const char *line;
  char *value;
  gsize len;

  if (!find_header (content, &header) || !(line = find_key (&header, key)))
    return NULL;

  line += strlen (key) + 1;
  value = g_strstrip (g_strndup (line, strcspn (line, "\r\n")));
  len = strlen (value);
  if (len >= 2 && (value[0] == '"' || value[0] == '\'') && value[len - 1] == value[0])
    {
      memmove (value, value + 1, len - 2);
      value[len - 2] = 0;
    }

  return value;
}

char *
nv_front_set (const char *content,
              const char *key,
              const char *value)
{
  const char *first = strchr (content, '\n');
  const char *nl = first && first > content && first[-1] == '\r' ? "\r\n" : "\n";
  GString *out = g_string_new (NULL);
  Header header;
  const char *line;

  if (!find_header (content, &header))
    {
      const char *start = skip_bom (content);

      if (value == NULL)
        return g_string_free (g_string_append (out, content), FALSE);

      g_string_append_len (out, content, start - content);
      g_string_append_printf (out, "---%s%s: %s%s---%s", nl, key, value, nl, nl);
      g_string_append (out, start);
      return g_string_free (out, FALSE);
    }

  line = find_key (&header, key);
  if (value != NULL)
    {
      const char *at = line ? line : header.close;

      g_string_append_len (out, content, at - content);
      g_string_append_printf (out, "%s: %s%s", key, value, nl);
      g_string_append (out, line ? next_line (line) : header.close);
    }
  else if (line == NULL)
    {
      g_string_append (out, content);
    }
  else
    {
      gboolean empty = TRUE;

      for (const char *other = header.body; other < header.close; other = next_line (other))
        {
          if (other != line && other[strspn (other, " \t")] != '\r' && other[strspn (other, " \t")] != '\n')
            empty = FALSE;
        }

      if (empty)
        {
          g_string_append_len (out, content, header.open - content);
          g_string_append (out, header.after);
        }
      else
        {
          g_string_append_len (out, content, line - content);
          g_string_append (out, next_line (line));
        }
    }

  return g_string_free (out, FALSE);
}
