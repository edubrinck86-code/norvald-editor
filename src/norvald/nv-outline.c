/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include <nv_md.h>

#include "nv-outline.h"
#include "nv-page.h"

static void
on_row_activated (GtkListBox    *list,
                  GtkListBoxRow *row,
                  GtkWidget     *outline)
{
  EditorPage *page = g_object_get_data (G_OBJECT (outline), "nv-target");

  if (page != NULL)
    nv_page_jump (page, GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (row), "nv-byte")));
}

GtkWidget *
nv_outline_new (void)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *title = gtk_label_new ("Índice");
  GtkWidget *scroller = gtk_scrolled_window_new ();
  GtkWidget *list = gtk_list_box_new ();

  gtk_widget_add_css_class (box, "nv-indice");
  gtk_widget_set_size_request (box, 232, -1);
  gtk_label_set_xalign (GTK_LABEL (title), 0);
  gtk_widget_add_css_class (title, "nv-rotulo");
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_SINGLE);
  gtk_widget_add_css_class (list, "navigation-sidebar");
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), list);
  gtk_widget_set_vexpand (scroller, TRUE);
  gtk_box_append (GTK_BOX (box), title);
  gtk_box_append (GTK_BOX (box), scroller);
  g_object_set_data (G_OBJECT (box), "nv-list", list);
  g_signal_connect (list, "row-activated", G_CALLBACK (on_row_activated), box);

  return box;
}

void
nv_outline_mark (GtkWidget  *outline,
                 EditorPage *page)
{
  GtkListBox *list = g_object_get_data (G_OBJECT (outline), "nv-list");
  GtkListBoxRow *row, *current = NULL;
  guint top;

  if (page == NULL || !nv_page_is_markdown (page))
    return;

  top = nv_page_get_top (page);
  for (int i = 0; (row = gtk_list_box_get_row_at_index (list, i)); i++)
    {
      if (current == NULL || GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (row), "nv-byte")) <= top)
        current = row;
    }

  if (current != NULL)
    gtk_list_box_select_row (list, current);
}

void
nv_outline_update (GtkWidget  *outline,
                   EditorPage *page)
{
  GtkListBox *list = g_object_get_data (G_OBJECT (outline), "nv-list");
  GtkWidget *child;
  g_autofree char *text = NULL;
  nv_md_doc *doc;

  g_object_set_data_full (G_OBJECT (outline), "nv-target",
                          page ? g_object_ref (page) : NULL,
                          page ? g_object_unref : NULL);

  while ((child = gtk_widget_get_first_child (GTK_WIDGET (list))) && GTK_IS_LIST_BOX_ROW (child))
    gtk_list_box_remove (list, child);

  if (page == NULL || !nv_page_is_markdown (page))
    return;

  text = nv_page_get_text (page);
  doc = nv_md_parse (text, strlen (text));
  for (size_t i = 0; i < nv_md_n_headings (doc); i++)
    {
      GtkWidget *label, *row;
      nv_md_heading h;

      nv_md_get_heading (doc, i, &h);
      label = gtk_label_new (h.text);
      row = gtk_list_box_row_new ();
      gtk_label_set_xalign (GTK_LABEL (label), 0);
      gtk_label_set_wrap (GTK_LABEL (label), TRUE);
      gtk_label_set_max_width_chars (GTK_LABEL (label), 24);
      gtk_widget_set_margin_start (label, (MAX (h.level, 1) - 1) * 12);
      gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), label);
      g_object_set_data (G_OBJECT (row), "nv-byte", GUINT_TO_POINTER ((guint)h.start));
      gtk_list_box_append (list, row);
    }
  nv_md_free (doc);

  nv_outline_mark (outline, page);
}
