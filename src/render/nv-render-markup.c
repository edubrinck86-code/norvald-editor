/* Trechos de um bloco viram marcação Pango num GtkLabel. SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-render-private.h"

typedef struct
{
  int   kind;
  char *target;
  char *anchor;
} LabelLink;

static void
label_link_free (gpointer data)
{
  LabelLink *link = data;

  g_free (link->target);
  g_free (link->anchor);
  g_free (link);
}

static gboolean
on_activate_link (GtkLabel     *label,
                  const char   *uri,
                  NvRenderView *view)
{
  GPtrArray *links = g_object_get_data (G_OBJECT (label), "nv-links");
  guint64 index = 0;

  if (links != NULL && links->len > 0 && g_str_has_prefix (uri, "nv:") &&
      g_ascii_string_to_unsigned (uri + 3, 10, 0, links->len - 1, &index, NULL))
    {
      LabelLink *link = g_ptr_array_index (links, index);
      nv_render_emit_link (view, link->kind, link->target, link->anchor);
    }

  return TRUE;
}

/* Cor do tema pelo nome, para o grifo seguir claro e escuro. */
static char *
theme_color (GtkWidget  *widget,
             const char *name,
             const char *fallback)
{
  GdkRGBA rgba;

  if (gtk_style_context_lookup_color (gtk_widget_get_style_context (widget), name, &rgba))
    return g_strdup_printf ("#%02x%02x%02x",
                            (int)(rgba.red * 255), (int)(rgba.green * 255), (int)(rgba.blue * 255));

  return g_strdup (fallback);
}

static void
append_run (GString         *out,
            const nv_md_run *run,
            const char      *highlight)
{
  g_autofree char *text = NULL;
  g_autoptr(GString) open = g_string_new (NULL);
  g_autoptr(GString) close = g_string_new (NULL);

#define WRAP(o, c) G_STMT_START { g_string_append (open, o); g_string_prepend (close, c); } G_STMT_END
  if (run->style & NV_MD_BOLD)
    WRAP ("<b>", "</b>");
  if (run->style & NV_MD_ITALIC)
    WRAP ("<i>", "</i>");
  if (run->style & NV_MD_STRIKE)
    WRAP ("<s>", "</s>");
  if (run->style & NV_MD_UNDERLINE)
    WRAP ("<u>", "</u>");
  if (run->style & NV_MD_CODE)
    WRAP ("<span font_family=\"" NV_MD_FONTE_MONO "\" size=\"92%\" background=\"#808080\" background_alpha=\"18%\">", "</span>");
  if (run->style & NV_MD_HIGHLIGHT)
    {
      g_autofree char *tag = g_strdup_printf ("<span background=\"%s\" background_alpha=\"35%%\">", highlight);
      WRAP (tag, "</span>");
    }
#undef WRAP

  if (run->style & NV_MD_MATH)
    {
      char *math = nv_md_math_to_text (run->text);
      g_autofree char *escaped = g_markup_escape_text (math, -1);

      text = g_strdup_printf ("<i>%s</i>", escaped);
      nv_md_string_free (math);
    }
  else
    {
      text = g_markup_escape_text (run->text, -1);
    }

  g_string_append_printf (out, "%s%s%s", open->str, text, close->str);
}

GtkWidget *
nv_render_label_new (NvRenderView      *view,
                     const nv_md_block *block)
{
  g_autofree char *highlight = NULL;
  g_autoptr(GString) markup = g_string_new (NULL);
  GPtrArray *links = g_ptr_array_new_with_free_func (label_link_free);
  GtkWidget *label = gtk_label_new (NULL);
  nv_md_block_info info;

  highlight = theme_color (GTK_WIDGET (view), "warning_color", "#d9a03a");
  nv_md_block_get (block, &info);

  for (size_t i = 0; i < info.n_runs; i++)
    {
      nv_md_run run;

      nv_md_block_run (block, i, &run);

      switch (run.kind)
        {
        case NV_MD_SOFT_BREAK:
        case NV_MD_HARD_BREAK:
          g_string_append_c (markup, '\n');
          break;

        case NV_MD_LINK:
        case NV_MD_WIKILINK:
        case NV_MD_TAG:
        case NV_MD_FOOTNOTE_REF:
          {
            LabelLink *link = g_new0 (LabelLink, 1);

            link->kind = run.kind;
            link->target = g_strdup (run.target);
            link->anchor = g_strdup (run.anchor);
            g_ptr_array_add (links, link);

            g_string_append_printf (markup, "<a href=\"nv:%u\">", links->len - 1);
            if (run.kind == NV_MD_FOOTNOTE_REF)
              g_string_append (markup, "<sup>");
            /* Citação do motor se distingue da ligação comum. */
            if (run.citation)
              g_string_append (markup, "<span background=\"#808080\" background_alpha=\"16%\">❝\xE2\x80\x89");
            append_run (markup, &run, highlight);
            if (run.citation)
              g_string_append (markup, "</span>");
            if (run.kind == NV_MD_FOOTNOTE_REF)
              g_string_append (markup, "</sup>");
            g_string_append (markup, "</a>");
          }
          break;

        case NV_MD_INLINE_IMAGE:
          {
            g_autofree char *alt = g_markup_escape_text (run.text, -1);

            g_string_append_printf (markup, "🖼 %s", alt);
          }
          break;

        case NV_MD_TEXT:
        default:
          append_run (markup, &run, highlight);
          break;
        }
    }

  gtk_label_set_markup (GTK_LABEL (label), markup->str);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_wrap_mode (GTK_LABEL (label), PANGO_WRAP_WORD_CHAR);
  gtk_label_set_natural_wrap_mode (GTK_LABEL (label), GTK_NATURAL_WRAP_WORD);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_selectable (GTK_LABEL (label), TRUE);
  gtk_widget_add_css_class (label, "nv-texto");

  g_object_set_data_full (G_OBJECT (label), "nv-links", links, (GDestroyNotify)g_ptr_array_unref);
  g_signal_connect (label, "activate-link", G_CALLBACK (on_activate_link), view);

  return label;
}
