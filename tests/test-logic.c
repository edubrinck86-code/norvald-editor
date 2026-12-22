/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <glib/gstdio.h>
#include <string.h>

#include "nv-front.h"
#include "nv-group.h"
#include "nv-logic.h"
#include "nv-trash.h"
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
  g_autoptr(GPtrArray) items = NULL;
  g_autoptr(GPtrArray) after = NULL;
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

  g_assert_true (nv_notes_trash (moved, &error));
  g_assert_no_error (error);
  g_assert_false (g_file_test (moved, G_FILE_TEST_EXISTS));
  items = nv_trash_list (root);
  g_assert_cmpuint (items->len, ==, 1);
  g_assert_cmpstr (((NvTrashed *)g_ptr_array_index (items, 0))->path, ==, moved);
  g_assert_true (nv_trash_undo (root, moved, &error));
  g_assert_true (g_file_get_contents (moved, &content, NULL, NULL));
  g_assert_cmpstr (content, ==, "# Roteiro\n\n");

  /* restaurar não passa por cima; esvaziar apaga de vez só o que é desta pasta */
  g_assert_true (nv_notes_trash (moved, &error));
  write_file (moved, "outra\n");
  g_assert_false (nv_trash_undo (root, moved, &error));
  g_assert_nonnull (error);
  g_clear_error (&error);
  g_clear_pointer (&items, g_ptr_array_unref);
  items = nv_trash_list (root);
  g_assert_cmpuint (items->len, ==, 1);
  g_assert_true (nv_trash_purge (g_ptr_array_index (items, 0), &error));
  after = nv_trash_list (root);
  g_assert_cmpuint (after->len, ==, 0);
}

static void
test_snippet (void)
{
  g_autofree char *root = g_dir_make_tmp ("nv-XXXXXX", NULL);
  g_autofree char *a = g_build_filename (root, "a.md", NULL);
  g_autoptr(NvNotes) notes = NULL;

  write_file (a, "# T\n\nVer [o **manual**](norvald://x/y#1:2) e [[Outra]].\n");
  notes = nv_notes_scan (root);
  g_assert_cmpstr (((NvNote *)g_ptr_array_index (notes->notes, 0))->snippet, ==, "Ver o manual e Outra.");
}

static void
test_relink (void)
{
  g_autofree char *root = g_dir_make_tmp ("nv-XXXXXX", NULL);
  g_autofree char *old = g_build_filename (root, "Jardim.md", NULL);
  g_autofree char *other = g_build_filename (root, "Outra.md", NULL);
  g_autoptr(NvNotes) notes = NULL;
  const char *before = "Ver [[jardim]], [[ Jardim.md#Poda | a poda ]] e [[Outra]].\r\n`[[Jardim]]`\r\n\r\n```\r\n[[Jardim]]\r\n```\r\nfim";

  write_file (old, "# Jardim\n");
  write_file (other, before);
  notes = nv_notes_scan (root);
  check_str (nv_notes_relink (notes, before, root, old, "Horta"),
             "Ver [[Horta]], [[ Horta.md#Poda | a poda ]] e [[Outra]].\r\n`[[Jardim]]`\r\n\r\n```\r\n[[Jardim]]\r\n```\r\nfim");
  g_assert_null (nv_notes_relink (notes, "nada [[Outra]]", root, old, "Horta"));
}

static void
test_front (void)
{
  static const char *cases[] = { "# a\nb\n", "# a\r\nb\r\n", "\xEF\xBB\xBF# a\n", "sem quebra", "" };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_autofree char *pinned = nv_front_set (cases[i], "fixada", "sim");
      g_autofree char *back = nv_front_set (pinned, "fixada", NULL);

      check_str (nv_front_get (pinned, "fixada"), "sim");
      g_assert_cmpstr (back, ==, cases[i]);
    }

  check_str (nv_front_set ("---\r\norigem: ia\r\n---\r\nx", "fixada", "sim"),
             "---\r\norigem: ia\r\nfixada: sim\r\n---\r\nx");
  check_str (nv_front_set ("---\norigem: ia\nfixada: sim\n---\nx", "fixada", NULL), "---\norigem: ia\n---\nx");
  check_str (nv_front_get ("---\nOrigem: \"ia\"\n---\n", "origem"), "ia");
  g_assert_null (nv_front_get ("texto\n---\norigem: ia\n---\n", "origem"));
}

static void
test_group (void)
{
  g_autoptr(GDateTime) now = g_date_time_new_local (2026, 12, 22, 9, 0, 0);
  static const struct { int y, m, d; const char *group; } cases[] = {
    { 2026, 12, 22, "Hoje" }, { 2026, 12, 21, "Ontem" }, { 2026, 12, 17, "7 dias" },
    { 2026, 12, 15, "Dezembro" }, { 2026, 3, 1, "Março" }, { 2025, 12, 31, "Dezembro de 2025" },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_autoptr(GDateTime) then = g_date_time_new_local (cases[i].y, cases[i].m, cases[i].d, 23, 0, 0);

      check_str (nv_date_group (then, now, FALSE), cases[i].group);
    }
  check_str (nv_date_group (now, now, TRUE), "Fixadas");
}

static void
test_tags (void)
{
  g_autofree char *root = g_dir_make_tmp ("nv-XXXXXX", NULL);
  g_autofree char *a = g_build_filename (root, "a.md", NULL);
  g_autofree char *b = g_build_filename (root, "b.md", NULL);
  g_autoptr(NvNotes) notes = NULL;
  g_autoptr(NvNotes) again = NULL;
  g_autoptr(GPtrArray) tags = NULL;
  g_autoptr(GError) error = NULL;
  const NvNote *note;

  write_file (a, "---\norigem: ia\n---\nsobre #Horta e `#codigo`\n");
  write_file (b, "mais #horta e #muro\n");
  notes = nv_notes_scan (root);
  tags = nv_notes_tags (notes);
  g_assert_cmpuint (tags->len, ==, 2);
  note = nv_notes_resolve (notes, "a", root);
  g_assert_true (note->ai);
  g_assert_false (note->pinned);
  g_assert_true (nv_note_has_tag (note, "#horta"));

  g_assert_true (nv_notes_set_pinned (b, TRUE, &error));
  g_assert_no_error (error);
  again = nv_notes_scan (root);
  g_assert_true (((NvNote *)g_ptr_array_index (again->notes, 0))->pinned);
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/nomes", test_names);
  g_test_add_func ("/ligacoes", test_links);
  g_test_add_func ("/notas", test_notes);
  g_test_add_func ("/cabecalho", test_front);
  g_test_add_func ("/ligacoes-ao-renomear", test_relink);
  g_test_add_func ("/resumo", test_snippet);
  g_test_add_func ("/grupos", test_group);
  g_test_add_func ("/etiquetas-e-fixar", test_tags);

  return g_test_run ();
}
