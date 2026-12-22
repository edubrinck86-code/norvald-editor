/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include "nv-grifo-texto.h"
#include "nv-position.h"
#include "nv-toolbar.h"

typedef struct
{
  const char *label;
  const char *tip;
  const char *before;  /* em volta da seleção */
  const char *after;
  const char *prefix;  /* no começo de cada linha */
  const char *block;   /* bloco novo */
} Shortcut;

static const Shortcut shortcuts[] = {
  { "T", "Título", NULL, NULL, "#", NULL },
  { "<b>N</b>", "Negrito", "**", "**", NULL, NULL },
  { "<i>I</i>", "Itálico", "*", "*", NULL, NULL },
  { "<s>R</s>", "Riscado", "~~", "~~", NULL, NULL },
  { "▮", "Grifo", "==", "==", NULL, NULL },
  { "‹›", "Código", "`", "`", NULL, NULL },
  { "[[ ]]", "Ligar a uma nota", "[[", "]]", NULL, NULL },
  { "•", "Lista", NULL, NULL, "- ", NULL },
  { "☑", "Tarefa", NULL, NULL, "- [ ] ", NULL },
  { "❝", "Citação", NULL, NULL, "> ", NULL },
  { "▦", "Tabela", NULL, NULL, NULL, "| Coluna | Valor |\n|:--|--:|\n| a | 1 |\n" },
  { "<b>!</b>", "Aviso", NULL, NULL, NULL, "> [!aviso] Atenção\n> Texto do aviso.\n" },
  { "{ }", "Bloco de código", NULL, NULL, NULL, "```\n\n```\n" },
};

static void
apply (GtkTextView    *view,
       const Shortcut *s)
{
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (view);
  GtkTextIter begin, end;

  if (!gtk_text_view_get_editable (view))
    return;

  /* com seleção, o grifo tem regra própria: um por parágrafo, e de novo tira */
  if (s->before != NULL && g_str_equal (s->before, "==") &&
      gtk_text_buffer_get_selection_bounds (buffer, &begin, &end))
    {
      nv_grifo_no_texto (buffer, nv_buffer_byte_at_iter (&begin), nv_buffer_byte_at_iter (&end), NULL);
      gtk_widget_grab_focus (GTK_WIDGET (view));
      return;
    }

  gtk_text_buffer_begin_user_action (buffer);
  gtk_text_buffer_get_selection_bounds (buffer, &begin, &end);

  if (s->before != NULL)
    {
      g_autofree char *selected = gtk_text_buffer_get_text (buffer, &begin, &end, TRUE);
      g_autofree char *wrapped = g_strconcat (s->before, selected, s->after, NULL);
      gboolean empty = selected[0] == 0;

      gtk_text_buffer_delete (buffer, &begin, &end);
      gtk_text_buffer_insert (buffer, &begin, wrapped, -1);
      if (empty)
        {
          gtk_text_iter_backward_chars (&begin, strlen (s->after));
          gtk_text_buffer_place_cursor (buffer, &begin);
        }
    }
  else if (s->prefix != NULL)
    {
      int first = gtk_text_iter_get_line (&begin);
      int last = gtk_text_iter_get_line (&end);

      for (int line = first; line <= last; line++)
        {
          GtkTextIter at;

          gtk_text_buffer_get_iter_at_line (buffer, &at, line);
          if (s->prefix[0] == '#')
            {
              /* cada clique desce um nível */
              gboolean has = gtk_text_iter_get_char (&at) == '#';
              gtk_text_buffer_insert (buffer, &at, has ? "#" : "# ", -1);
            }
          else
            {
              gtk_text_buffer_insert (buffer, &at, s->prefix, -1);
            }
        }
    }
  else
    {
      if (!gtk_text_iter_starts_line (&begin))
        {
          gtk_text_iter_forward_to_line_end (&begin);
          gtk_text_buffer_insert (buffer, &begin, "\n\n", -1);
        }
      gtk_text_buffer_insert (buffer, &begin, s->block, -1);
      gtk_text_buffer_place_cursor (buffer, &begin);
    }

  gtk_text_buffer_end_user_action (buffer);
  gtk_widget_grab_focus (GTK_WIDGET (view));
}

static void
on_clicked (GtkButton   *button,
            GtkTextView *view)
{
  apply (view, g_object_get_data (G_OBJECT (button), "nv-shortcut"));
}

GtkWidget *
nv_toolbar_new (GtkTextView *view)
{
  GtkWidget *bar = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 2);
  GtkWidget *scroller = gtk_scrolled_window_new ();
  GtkWidget *help = gtk_menu_button_new ();
  GtkWidget *popover = gtk_popover_new ();
  GtkWidget *reference;

  for (guint i = 0; i < G_N_ELEMENTS (shortcuts); i++)
    {
      GtkWidget *button = gtk_button_new ();
      GtkWidget *label = gtk_label_new (NULL);

      gtk_label_set_markup (GTK_LABEL (label), shortcuts[i].label);
      gtk_button_set_child (GTK_BUTTON (button), label);
      gtk_widget_set_tooltip_text (button, shortcuts[i].tip);
      gtk_widget_add_css_class (button, "flat");
      gtk_widget_set_focus_on_click (button, FALSE);
      g_object_set_data (G_OBJECT (button), "nv-shortcut", (gpointer)&shortcuts[i]);
      g_signal_connect_object (button, "clicked", G_CALLBACK (on_clicked), view, 0);
      gtk_box_append (GTK_BOX (bar), button);
    }

  reference = gtk_label_new ("# título   ## subtítulo\n**negrito**   *itálico*   ~~riscado~~   ==grifo==\n"
                             "`código`   ``` bloco ```\n- item   1. numerado   - [ ] tarefa\n> citação   > [!nota] aviso\n"
                             "[[nota]]   [[nota#título]]   #etiqueta\n[texto](endereço)   ![imagem](arquivo.png)\n"
                             "$fórmula$   $$ em bloco $$\n:::details Título … :::\ntexto[^1]   [^1]: rodapé");
  gtk_label_set_xalign (GTK_LABEL (reference), 0);
  gtk_widget_add_css_class (reference, "monospace");
  gtk_popover_set_child (GTK_POPOVER (popover), reference);
  gtk_menu_button_set_popover (GTK_MENU_BUTTON (help), popover);
  gtk_menu_button_set_label (GTK_MENU_BUTTON (help), "?");
  gtk_widget_add_css_class (help, "flat");
  gtk_widget_set_tooltip_text (help, "Sintaxe");
  gtk_box_append (GTK_BOX (bar), help);

  gtk_widget_set_halign (bar, GTK_ALIGN_CENTER);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_EXTERNAL, GTK_POLICY_NEVER);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), bar);
  gtk_widget_add_css_class (scroller, "nv-atalhos");

  return scroller;
}
