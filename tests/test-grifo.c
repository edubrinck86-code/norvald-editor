/* Grifo e nota no Markdown; I e F marcam a seleção em cada caso.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include "nv-grifo.h"

static char *
fazer (const char *marcado,
       const char *nota)
{
  g_autofree char *texto = NULL;
  g_autoptr(GArray) edicoes = NULL;
  g_auto(GStrv) partes = g_strsplit_set (marcado, "\001\002", 3);
  guint ini = strlen (partes[0]), fim = ini + strlen (partes[1]);

  texto = g_strconcat (partes[0], partes[1], partes[2], NULL);
  edicoes = nv_grifo_edicoes (texto, ini, fim, nota);

  return edicoes ? nv_grifo_aplicar (texto, edicoes) : NULL;
}

static void
caso (const char *marcado,
      const char *quer)
{
  g_autofree char *deu = fazer (marcado, NULL);

  g_assert_cmpstr (deu, ==, quer);
}

#define I "\001"
#define F "\002"

static void
test_grifar (void)
{
  caso ("O " I "corvo" F " voou", "O ==corvo== voou");
  caso ("O" I " corvo " F "voou", "O ==corvo== voou");               /* espaço não entra */
  caso ("O **" I "corvo" F "** voou", "O ==**corvo**== voou");       /* a marca fica dentro */
  caso ("O **" I "corvo** voou" F, "O ==**corvo** voou==");
  caso ("O **cor" I "vo" F "** voou", "O **cor==vo==** voou");
  caso ("# " I "Título" F "\n", "# ==Título==\n");
  caso ("é " I "ção" F " não", "é ==ção== não");
  caso ("a &amp; " I "b" F " c", "a &amp; ==b== c");
}

static void
test_inteiros (void)
{
  caso ("veja [o po" I "ema" F "](http://a.b/c_(d)) já", "veja ==[o poema](http://a.b/c_(d))== já");
  caso ("veja [[Nota|r" I "ot" F "]] já", "veja ==[[Nota|rot]]== já");
  caso ("use `ls " I "-l" F "` já", "use ==`ls -l`== já");
  caso ("```\nint " I "x" F ";\n```\n", NULL);                        /* bloco de código não grifa */
  caso ("![a" I "l" F "t](x.png)\n", NULL);
}

static void
test_blocos (void)
{
  caso (I "um\n\ndois" F " três", "==um==\n\n==dois== três");
  caso ("- " I "a\n- b" F "\n", "- ==a==\n- ==b==\n");
  caso ("a " I "b\nc" F " d", "a ==b\nc== d");                       /* mesma frase, linha quebrada */
  caso ("> a " I "b\n> c" F " d", "> a ==b\n> c== d");
  caso ("| a | b |\n|--|--|\n| " I "c | d" F " |\n", "| a | b |\n|--|--|\n| ==c== | ==d== |\n");
  caso ("a " I "b\n\n```\nx\n```\n\nc" F " d", "a ==b==\n\n```\nx\n```\n\n==c== d");
}

static void
test_tirar_e_juntar (void)
{
  caso ("O ==cor" I "vo" F "== voou", "O corvo voou");
  caso ("O ==**" I "corvo" F "**== voou", "O **corvo** voou");
  caso ("==a== e ==" I "b" F "==", "==a== e b");
  caso ("O ==cor" I "vo== voou" F " já", "O ==corvo voou== já");
  caso ("O " I "bom ==cor" F "vo== voou", "O ==bom corvo== voou");
  caso (I "a ==b== c ==d== e" F, "==a b c d e==");
  g_assert_true (nv_grifo_tem ("O ==corvo== voou", 5, 7));
  g_assert_false (nv_grifo_tem ("O ==corvo== voou", 5, 14));
}

/* grifar e tirar volta ao mesmo arquivo, byte a byte */
static void
test_volta (void)
{
  static const char *textos[] = {
    "O **corvo** &amp; o \\*gato\\* disse *nunca* mais ao [poeta](http://a.b) `cod` #tag\r\nsegunda.",
    "# T\n\n1. um **dois**\n   - três\n\n> [!nota] Aviso\n> corpo *it*\n\n| a | b |\n|:-|-:|\n| x | **y** |\n",
    "a = b == c e a===b\n\nfim ~~r~~ ==já== $x^2$ [^1]\n\n[^1]: nota velha\n",
  };

  for (guint t = 0; t < G_N_ELEMENTS (textos); t++)
    {
      guint n = strlen (textos[t]);
      guint feitos = 0;

      for (guint i = 0; i < n; i++)
        for (guint j = i + 1; j <= n; j += 3)
          {
            g_autoptr(GArray) ida = (textos[t][i] & 0xC0) == 0x80 || (textos[t][j] & 0xC0) == 0x80 ? NULL : nv_grifo_edicoes (textos[t], i, j, NULL);
            g_autofree char *um = ida ? nv_grifo_aplicar (textos[t], ida) : NULL;

            if (um == NULL)
              continue;
            g_assert_true (g_utf8_validate (um, -1, NULL));
            feitos++;
            if (ida->len == 2 && g_array_index (ida, NvEdicao, 0).insert && g_array_index (ida, NvEdicao, 1).insert)
              {
                guint x = g_array_index (ida, NvEdicao, 1).at, y = g_array_index (ida, NvEdicao, 0).at;
                g_autoptr(GArray) volta = nv_grifo_edicoes (um, x + 2, y + 2, NULL);
                g_autofree char *dois = volta ? nv_grifo_aplicar (um, volta) : NULL;

                if (g_strcmp0 (dois, textos[t]) != 0)
                  g_printerr ("não voltou: %s\n", um);
                g_assert_cmpstr (dois, ==, textos[t]);
              }
          }
      g_assert_cmpuint (feitos, >, n);
    }
}

static void
test_nota (void)
{
  g_autofree char *a = fazer ("O " I "corvo" F " voou", "  Poe,\n1845 ");
  g_autofree char *b = fazer ("O " I "corvo" F " voou[^3]\n\n[^3]: velha\n", "nova");
  g_autofree char *c = fazer ("O ==cor" I "vo" F "== voou\n", "x");
  g_autofree char *d = fazer (I "um\n\ndois" F "\n", "x");
  g_autofree char *e = fazer ("```\n" I "x" F "\n```\n", "x");
  g_autofree char *f = fazer ("a " I "b" F "\n\n```\nsem fim\n", "x");
  g_autofree char *g = fazer ("O " I "corvo" F "\r\nvoou\r\n", "x");

  g_assert_cmpstr (a, ==, "O ==corvo==[^1] voou\n\n[^1]: Poe, 1845");
  g_assert_cmpstr (b, ==, "O ==corvo==[^4] voou[^3]\n\n[^3]: velha\n[^4]: nova\n");
  g_assert_cmpstr (c, ==, "O ==corvo==[^1] voou\n\n[^1]: x\n");
  g_assert_cmpstr (d, ==, "==um==\n\n==dois==[^1]\n\n[^1]: x\n");
  g_assert_null (e);
  g_assert_null (f); /* o rodapé cairia dentro do código: recusa em vez de estragar */
  g_assert_cmpstr (g, ==, "O ==corvo==[^1]\r\nvoou\r\n\r\n[^1]: x\r\n");
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/grifo/grifar", test_grifar);
  g_test_add_func ("/grifo/inteiros", test_inteiros);
  g_test_add_func ("/grifo/blocos", test_blocos);
  g_test_add_func ("/grifo/tirar-e-juntar", test_tirar_e_juntar);
  g_test_add_func ("/grifo/volta", test_volta);
  g_test_add_func ("/grifo/nota", test_nota);

  return g_test_run ();
}
