/* Abrir e gravar pelo GtkSourceView não muda um byte.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>
#include <glib/gstdio.h>

#include "nv-fidelity.h"

typedef struct
{
  GMainLoop *loop;
  gboolean   ok;
} Wait;

static void
loaded (GObject *object, GAsyncResult *result, gpointer data)
{
  Wait *wait = data;

  wait->ok = gtk_source_file_loader_load_finish (GTK_SOURCE_FILE_LOADER (object), result, NULL);
  g_main_loop_quit (wait->loop);
}

static void
saved (GObject *object, GAsyncResult *result, gpointer data)
{
  Wait *wait = data;

  wait->ok = gtk_source_file_saver_save_finish (GTK_SOURCE_FILE_SAVER (object), result, NULL);
  g_main_loop_quit (wait->loop);
}

/* Carrega e grava como o app: se `mark` >= 0, marca a tarefa naquele caractere. */
static void
round_trip (const char *content,
            gsize       len,
            int         mark,
            const char *expected,
            gsize       expected_len)
{
  g_autofree char *path = NULL;
  g_autofree char *out = NULL;
  g_autoptr(GFile) file = NULL;
  g_autoptr(GtkSourceBuffer) buffer = gtk_source_buffer_new (NULL);
  g_autoptr(GtkSourceFile) source = gtk_source_file_new ();
  g_autoptr(GtkSourceFileLoader) loader = NULL;
  g_autoptr(GtkSourceFileSaver) saver = NULL;
  g_autoptr(GMainLoop) loop = g_main_loop_new (NULL, FALSE);
  Wait wait = { loop, FALSE };
  gsize out_len = 0;
  int fd = g_file_open_tmp ("nv-XXXXXX.md", &path, NULL);

  g_assert_cmpint (fd, >=, 0);
  g_close (fd, NULL);
  g_assert_true (g_file_set_contents (path, content, len, NULL));
  file = g_file_new_for_path (path);
  gtk_source_file_set_location (source, file);

  gtk_source_buffer_set_implicit_trailing_newline (buffer, nv_fidelity_implicit_newline (buffer, file, TRUE));
  loader = gtk_source_file_loader_new (buffer, source);
  gtk_source_file_loader_load_async (loader, G_PRIORITY_DEFAULT, NULL, NULL, NULL, NULL, loaded, &wait);
  g_main_loop_run (loop);
  g_assert_true (wait.ok);

  if (mark >= 0)
    {
      GtkTextIter begin, end;

      gtk_text_buffer_get_iter_at_offset (GTK_TEXT_BUFFER (buffer), &begin, mark);
      end = begin;
      gtk_text_iter_forward_char (&end);
      gtk_text_buffer_delete (GTK_TEXT_BUFFER (buffer), &begin, &end);
      gtk_text_buffer_insert (GTK_TEXT_BUFFER (buffer), &begin, "x", 1);
    }

  saver = gtk_source_file_saver_new (buffer, source);
  gtk_source_file_saver_set_newline_type (saver, gtk_source_file_loader_get_newline_type (loader));
  gtk_source_file_saver_set_encoding (saver, gtk_source_file_loader_get_encoding (loader));
  gtk_source_file_saver_set_flags (saver, GTK_SOURCE_FILE_SAVER_FLAGS_IGNORE_MODIFICATION_TIME);
  gtk_source_file_saver_save_async (saver, G_PRIORITY_DEFAULT, NULL, NULL, NULL, NULL, saved, &wait);
  g_main_loop_run (loop);
  g_assert_true (wait.ok);

  g_assert_true (g_file_get_contents (path, &out, &out_len, NULL));
  g_unlink (path);
  g_assert_cmpmem (out, out_len, expected, expected_len);
}

#define SAME(s) round_trip (s, strlen (s), -1, s, strlen (s))

static void test_lf (void)           { SAME ("um\ndois\n"); }
static void test_crlf (void)         { SAME ("um\r\ndois\r\n"); }
static void test_no_newline (void)   { SAME ("um\ndois"); }
static void test_crlf_no_nl (void)   { SAME ("um\r\ndois"); }
static void test_blank_end (void)    { SAME ("um\n\n\n"); }
static void test_bom (void)          { SAME ("\xEF\xBB\xBFum\ndois\n"); }
static void test_spaces (void)       { SAME ("um  \n\tdois \n"); }

static void
test_task (void)
{
  const char *before = "# a\r\n- [ ] fazer ação\r\nfim";
  const char *after = "# a\r\n- [x] fazer ação\r\nfim";

  /* o GtkTextBuffer guarda o CR, então o índice conta os dois */
  round_trip (before, strlen (before), 8, after, strlen (after));
}

static void
test_mixed (void)
{
  g_assert_true (nv_newlines_mixed ("a\r\nb\nc"));
  g_assert_true (nv_newlines_mixed ("a\rb\nc"));
  g_assert_false (nv_newlines_mixed ("a\r\nb\r\n"));
  g_assert_false (nv_newlines_mixed ("a\nb\n"));
  g_assert_false (nv_newlines_mixed (""));
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  gtk_source_init ();
  g_test_add_func ("/lf", test_lf);
  g_test_add_func ("/quebras-misturadas", test_mixed);
  g_test_add_func ("/crlf", test_crlf);
  g_test_add_func ("/sem-quebra-no-fim", test_no_newline);
  g_test_add_func ("/crlf-sem-quebra", test_crlf_no_nl);
  g_test_add_func ("/linhas-vazias-no-fim", test_blank_end);
  g_test_add_func ("/bom", test_bom);
  g_test_add_func ("/espacos", test_spaces);
  g_test_add_func ("/tarefa-um-byte", test_task);

  return g_test_run ();
}
