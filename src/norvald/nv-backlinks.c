/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "editor-document.h"

#include "nv-backlinks.h"
#include "nv-index.h"
#include "nv-logic.h"
#include "nv-page.h"
#include "nv-settings.h"
#include "nv-window.h"

static void
on_chip_clicked (GtkButton *button,
                 GtkWidget *bar)
{
  GtkRoot *root = gtk_widget_get_root (bar);

  if (EDITOR_IS_WINDOW (root))
    nv_window_open_note (EDITOR_WINDOW (root), g_object_get_data (G_OBJECT (button), "nv-path"), NULL);
}

GtkWidget *
nv_backlinks_new (void)
{
  GtkWidget *bar = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *label = gtk_label_new ("Citada em");
  GtkWidget *scroller = gtk_scrolled_window_new ();
  GtkWidget *chips = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *words = gtk_label_new (NULL);

  gtk_widget_add_css_class (bar, "nv-rodape-nota");
  gtk_widget_add_css_class (label, "nv-rotulo");
  gtk_widget_add_css_class (words, "nv-palavras");
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_EXTERNAL, GTK_POLICY_NEVER);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), chips);
  gtk_widget_set_hexpand (scroller, TRUE);
  gtk_box_append (GTK_BOX (bar), label);
  gtk_box_append (GTK_BOX (bar), scroller);
  gtk_box_append (GTK_BOX (bar), words);
  g_object_set_data (G_OBJECT (bar), "nv-label", label);
  g_object_set_data (G_OBJECT (bar), "nv-chips", chips);
  g_object_set_data (G_OBJECT (bar), "nv-words", words);
  gtk_widget_set_visible (bar, FALSE);

  return bar;
}

void
nv_backlinks_update (GtkWidget  *bar,
                     EditorPage *page)
{
  GtkWidget *label = g_object_get_data (G_OBJECT (bar), "nv-label");
  GtkWidget *chips = g_object_get_data (G_OBJECT (bar), "nv-chips");
  GtkWidget *words = g_object_get_data (G_OBJECT (bar), "nv-words");
  g_autofree char *text = NULL;
  g_autofree char *count = NULL;
  g_autofree char *path = NULL;
  GtkWidget *child;
  GFile *file;
  guint n;

  while ((child = gtk_widget_get_first_child (chips)))
    gtk_box_remove (GTK_BOX (chips), child);

  gtk_widget_set_visible (bar, page != NULL && nv_page_is_markdown (page));
  if (page == NULL || !nv_page_is_markdown (page))
    return;

  text = nv_page_get_text (page);
  n = nv_word_count (text);
  count = g_strdup_printf (n == 1 ? "%u palavra" : "%u palavras", n);
  gtk_label_set_label (GTK_LABEL (words), count);

  file = editor_document_get_file (editor_page_get_document (page));
  path = file && nv_settings_is_note (file) ? g_file_get_path (file) : NULL;

  if (path != NULL)
    {
      g_autoptr(GPtrArray) from = nv_notes_backlinks (nv_index_notes (nv_index_get ()), path);

      for (guint i = 0; i < from->len; i++)
        {
          const NvNote *note = g_ptr_array_index (from, i);
          GtkWidget *chip = gtk_button_new_with_label (note->name);

          gtk_widget_add_css_class (chip, "nv-ficha");
          g_object_set_data_full (G_OBJECT (chip), "nv-path", g_strdup (note->path), g_free);
          g_signal_connect (chip, "clicked", G_CALLBACK (on_chip_clicked), bar);
          gtk_box_append (GTK_BOX (chips), chip);
        }
    }

  gtk_widget_set_visible (label, gtk_widget_get_first_child (chips) != NULL);
}
