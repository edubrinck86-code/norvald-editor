/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <glib/gstdio.h>
#include <string.h>

#include "nv-logic.h"
#include "nv-notes.h"

#define check_str(expr, want) G_STMT_START { g_autofree char *_s = (expr); g_assert_cmpstr (_s, ==, (want)); } G_STMT_END

static void
test_names (void)
{
  check_str (nv_safe_filename ("Plano: fase 1/2?"), "Plano fase 1 2");
  check_str (nv_safe_filename ("../../etc/passwd"), "etc passwd");
  check_str (nv_safe_filename ("..."), "Sem título");
  check_str (nv_safe_filename (NULL), "Sem título");
  g_assert_true (nv_is_markdown_name ("a.MD"));
  g_assert_false (nv_is_markdown_name ("a.txt"));
}

static void
test_links (void)
{
  g_autofree char *target = NULL;
  g_autofree char *anchor = NULL;

  check_str (nv_wiki_partial ("veja [[Jar"), "Jar");
  g_assert_null (nv_wiki_partial ("veja [[Jardim]] e"));
  g_assert_true (nv_wiki_at ("é [[Jardim#Poda|aqui]] fim", 6, &target, &anchor));
  g_assert_cmpstr (target, ==, "Jardim");
  g_assert_cmpstr (anchor, ==, "Poda");
  g_assert_false (nv_wiki_at ("é [[Jardim]] fim", 14, NULL, NULL));
  check_str (nv_link_at ("um [a](norvald://t/a%C3%A7.pdf#12:3?v=0123456789abcdef&t=a%C3%A7) fim", 4),
             "norvald://t/a%C3%A7.pdf#12:3?v=0123456789abcdef&t=a%C3%A7");
  g_assert_true (nv_uri_allowed ("norvald://t/a.pdf#1:1"));
  g_assert_true (nv_uri_allowed ("https://example.org"));
  g_assert_false (nv_uri_allowed ("file:///tmp/x.desktop"));
  g_assert_false (nv_uri_allowed ("relativo.md"));
  g_assert_cmpuint (nv_word_count ("guarda-chuva d'água, três."), ==, 3);
  check_str (nv_fold ("Ação ÉTICA"), "acao etica");
}

static void
write_file (const char *path,
            const char *content)
{
  g_autofree char *dir = g_path_get_dirname (path);

  g_assert_cmpint (g_mkdir_with_parents (dir, 0700), ==, 0);
  g_assert_true (g_file_set_contents (path, content, -1, NULL));
}

static void
test_notes (void)
{
  g_autofree char *root = g_dir_make_tmp ("nv-XXXXXX", NULL);
  g_autofree char *a = g_build_filename (root, "Casa", "Jardim.md", NULL);
  g_autofree char *b = g_build_filename (root, "Lista.md", NULL);
  g_autofree char *sub = NULL;
  g_autofree char *made = NULL;
  g_autofree char *again = NULL;
  g_autofree char *renamed = NULL;
  g_autofree char *moved = NULL;
  g_autofree char *content = NULL;
  g_autoptr(GBytes) trashed = NULL;
  g_autoptr(NvNotes) notes = NULL;
  g_autoptr(GPtrArray) back = NULL;
  g_autoptr(GError) error = NULL;

  write_file (a, "# Jardim\n\nPodar a roseira.\n");
  write_file (b, "Ver [[jardim#Poda]] amanhã.\n");

  notes = nv_notes_scan (root);
  g_assert_cmpuint (notes->notes->len, ==, 2);
  g_assert_cmpuint (notes->notebooks->len, ==, 1);
  g_assert_nonnull (nv_notes_resolve (notes, "jardim", root));
  g_assert_null (nv_notes_resolve (notes, "nada", root));
  back = nv_notes_backlinks (notes, a);
  g_assert_cmpuint (back->len, ==, 1);
  g_assert_true (nv_note_matches (nv_notes_resolve (notes, "Jardim", root), "roseira"));

  sub = nv_notes_create_notebook (root, "Viagem", &error);
  g_assert_no_error (error);
  made = nv_notes_create (sub, "Roteiro", &error);
  again = nv_notes_create (sub, "Roteiro", &error);
  g_assert_no_error (error);
  g_assert_true (g_str_has_suffix (made, "Viagem/Roteiro.md"));
  g_assert_true (g_str_has_suffix (again, "Viagem/Roteiro 2.md"));

  renamed = nv_notes_rename (made, "Ida", &error);
  g_assert_no_error (error);
  g_assert_true (g_str_has_suffix (renamed, "Viagem/Ida.md"));
  moved = nv_notes_move (renamed, root, &error);
  g_assert_no_error (error);
  g_assert_true (g_file_test (moved, G_FILE_TEST_EXISTS));

  /* renomear por cima de outra nota não apaga nada */
  g_assert_null (nv_notes_rename (moved, "Lista", &error));
  g_assert_nonnull (error);
  g_clear_error (&error);

  trashed = nv_notes_trash (moved, &error);
  g_assert_no_error (error);
  g_assert_false (g_file_test (moved, G_FILE_TEST_EXISTS));
  g_assert_true (nv_notes_restore (moved, trashed, &error));
  g_assert_true (g_file_get_contents (moved, &content, NULL, NULL));
  g_assert_cmpstr (content, ==, "# Roteiro\n\n");
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/nomes", test_names);
  g_test_add_func ("/ligacoes", test_links);
  g_test_add_func ("/notas", test_notes);

  return g_test_run ();
}
