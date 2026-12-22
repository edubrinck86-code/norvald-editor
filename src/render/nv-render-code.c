/* Bloco de código, com cor pelo GtkSourceView. SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include "nv-render-private.h"

static GtkSourceLanguage *
find_language (const char *name)
{
  GtkSourceLanguageManager *manager = gtk_source_language_manager_get_default ();
  GtkSourceLanguage *language;
  g_autofree char *id = NULL;
  g_autofree char *filename = NULL;

  if (name[0] == 0)
    return NULL;

  id = g_ascii_strdown (name, -1);

  if ((language = gtk_source_language_manager_get_language (manager, id)))
    return language;

  if (g_str_equal (id, "bash") || g_str_equal (id, "shell") || g_str_equal (id, "zsh"))
    return gtk_source_language_manager_get_language (manager, "sh");

  if (g_str_equal (id, "javascript"))
    return gtk_source_language_manager_get_language (manager, "js");

  filename = g_strdup_printf ("x.%s", id);
  return gtk_source_language_manager_guess_language (manager, filename, NULL);
}

static void
on_copy_clicked (GtkButton     *button,
                 GtkTextBuffer *buffer)
{
  GtkTextIter begin, end;
  g_autofree char *text = NULL;

  gtk_text_buffer_get_bounds (buffer, &begin, &end);
  text = gtk_text_buffer_get_text (buffer, &begin, &end, FALSE);
  gdk_clipboard_set_text (gtk_widget_get_clipboard (GTK_WIDGET (button)), text);
}

static void
apply_scheme (GtkSourceBuffer *buffer)
{
  GtkSourceStyleSchemeManager *manager = gtk_source_style_scheme_manager_get_default ();
  const char *id = adw_style_manager_get_dark (adw_style_manager_get_default ()) ? "norvald-dark" : "norvald";

  gtk_source_buffer_set_style_scheme (buffer, gtk_source_style_scheme_manager_get_scheme (manager, id));
}

GtkWidget *
nv_render_code_new (const nv_md_block *block)
{
  g_autoptr(GtkSourceBuffer) buffer = gtk_source_buffer_new (NULL);
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *head = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *scroller = gtk_scrolled_window_new ();
  GtkWidget *view = gtk_source_view_new_with_buffer (buffer);
  GtkWidget *label;
  GtkWidget *copy;
  nv_md_block_info info;
  gsize len;

  nv_md_block_get (block, &info);
  len = strlen (info.literal);
  if (len > 0 && info.literal[len - 1] == '\n')
    len--;

  gtk_text_buffer_set_text (GTK_TEXT_BUFFER (buffer), info.literal, len);
  gtk_source_buffer_set_language (buffer, find_language (info.info));
  apply_scheme (buffer);

  if (g_ascii_strcasecmp (info.info, "mermaid") == 0)
    label = gtk_label_new ("mermaid · o diagrama ainda não é desenhado nesta versão");
  else
    label = gtk_label_new (info.info[0] ? info.info : "texto");
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_widget_set_hexpand (label, TRUE);
  gtk_widget_add_css_class (label, "caption");
  gtk_widget_add_css_class (label, "dim-label");

  copy = gtk_button_new_from_icon_name ("edit-copy-symbolic");
  gtk_widget_set_tooltip_text (copy, "Copiar");
  gtk_widget_add_css_class (copy, "flat");
  g_signal_connect_object (copy, "clicked", G_CALLBACK (on_copy_clicked), buffer, 0);

  gtk_box_append (GTK_BOX (head), label);
  gtk_box_append (GTK_BOX (head), copy);
  gtk_widget_add_css_class (head, "nv-codigo-topo");

  gtk_text_view_set_editable (GTK_TEXT_VIEW (view), FALSE);
  gtk_text_view_set_cursor_visible (GTK_TEXT_VIEW (view), FALSE);
  gtk_text_view_set_monospace (GTK_TEXT_VIEW (view), TRUE);
  gtk_text_view_set_left_margin (GTK_TEXT_VIEW (view), 14);
  gtk_text_view_set_right_margin (GTK_TEXT_VIEW (view), 14);
  gtk_text_view_set_top_margin (GTK_TEXT_VIEW (view), 4);
  gtk_text_view_set_bottom_margin (GTK_TEXT_VIEW (view), 10);

  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), view);

  gtk_box_append (GTK_BOX (box), head);
  gtk_box_append (GTK_BOX (box), scroller);
  gtk_widget_add_css_class (box, "nv-codigo");

  return box;
}
