/* O desenho: estrutura, posição e tarefa. Precisa de tela (xvfb-run).
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include <gtksourceview/gtksource.h>

#include "nv-position.h"
#include "nv-render-view.h"

static const char *sample_path;

static void
spin (int ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE);
}

static char *
long_text (void)
{
  GString *s = g_string_new (NULL);

  for (int i = 0; i < 60; i++)
    g_string_append_printf (s, "## Parte %d\n\nParágrafo número %d com texto bastante para ocupar a linha.\n\n", i, i);

  return g_string_free (s, FALSE);
}

static GtkWidget *
show (GtkWidget *child)
{
  GtkWidget *window = gtk_window_new ();

  gtk_window_set_default_size (GTK_WINDOW (window), 800, 500);
  gtk_window_set_child (GTK_WINDOW (window), child);
  gtk_window_present (GTK_WINDOW (window));
  spin (300);

  return window;
}

static void
test_structure (void)
{
  static const char *kinds[] = {
    "h1", "h2", "h3", "h4", "h5", "h6", "paragrafo", "citacao", "nota", "dica", "importante",
    "aviso", "perigo", "detalhes", "lista", "lista-numerada", "item", "tarefa", "tarefa-feita",
    "codigo", "mermaid", "formula", "linha", "tabela", "imagem", "rodape",
  };
  NvRenderView *view = nv_render_view_new ();
  GtkWidget *window = show (GTK_WIDGET (view));
  g_autofree char *text = NULL;
  g_autofree char *described = NULL;
  g_autofree char *lines = NULL;

  g_assert_true (g_file_get_contents (sample_path, &text, NULL, NULL));
  nv_render_view_set_text (view, text, NULL);
  spin (200);
  described = nv_render_view_describe (view);
  lines = g_strconcat ("\n", described, NULL);

  for (guint i = 0; i < G_N_ELEMENTS (kinds); i++)
    {
      g_autofree char *needle = g_strdup_printf ("\n%s@", kinds[i]);

      if (strstr (lines, needle) == NULL)
        g_error ("falta '%s' no desenho:\n%s", kinds[i], described);
    }

  gtk_window_destroy (GTK_WINDOW (window));
}

static void
test_position (void)
{
  g_autofree char *text = long_text ();
  const char *target = strstr (text, "## Parte 30");
  guint offset = target - text;
  NvRenderView *view = nv_render_view_new ();
  GtkWidget *source = gtk_source_view_new ();
  GtkWidget *scroller = gtk_scrolled_window_new ();
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (GTK_TEXT_VIEW (source));
  GtkWidget *window;
  guint top;

  /* leitura */
  window = show (GTK_WIDGET (view));
  nv_render_view_set_text (view, text, NULL);
  nv_render_view_scroll_to_offset (view, offset);
  spin (500);
  top = nv_render_view_get_top_offset (view);
  g_assert_cmpuint (top, ==, offset);
  gtk_window_destroy (GTK_WINDOW (window));

  /* e o mesmo parágrafo na edição */
  gtk_text_buffer_set_text (buffer, text, -1);
  gtk_text_view_set_wrap_mode (GTK_TEXT_VIEW (source), GTK_WRAP_WORD_CHAR);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), source);
  window = show (scroller);
  nv_text_view_scroll_to_byte (GTK_TEXT_VIEW (source), top);
  spin (500);
  g_assert_cmpuint (nv_text_view_get_top_byte (GTK_TEXT_VIEW (source)), ==, offset);
  gtk_window_destroy (GTK_WINDOW (window));
}

static void
on_toggle (NvRenderView *view, guint mark, guint *out)
{
  *out = mark;
}

static GtkWidget *
find_check (GtkWidget *widget)
{
  if (GTK_IS_CHECK_BUTTON (widget))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *found = find_check (child);

      if (found)
        return found;
    }

  return NULL;
}

static void
test_task (void)
{
  const char *text = "# Lista\r\n\r\n- [ ] regar ção\r\n";
  NvRenderView *view = nv_render_view_new ();
  GtkWidget *window = show (GTK_WIDGET (view));
  GtkWidget *check;
  guint mark = 0;

  g_signal_connect (view, "toggle-task", G_CALLBACK (on_toggle), &mark);
  nv_render_view_set_text (view, text, NULL);
  spin (200);
  g_assert_cmpuint (mark, ==, 0);
  check = find_check (GTK_WIDGET (view));
  g_assert_nonnull (check);
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), TRUE);
  g_assert_cmpuint (mark, ==, strchr (text, '[') + 1 - text);
  gtk_window_destroy (GTK_WINDOW (window));
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  g_assert_cmpint (argc, >, 1);
  sample_path = argv[1];
  adw_init ();
  gtk_source_init ();
  g_test_add_func ("/estrutura", test_structure);
  g_test_add_func ("/posicao", test_position);
  g_test_add_func ("/tarefa", test_task);

  return g_test_run ();
}
