/* Grifo e nota no próprio Markdown: ==trecho== e [^1]. Só decide as edições; quem escreve é a janela.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct
{
  guint at;      /* byte no texto original */
  guint remove;  /* bytes a tirar */
  char *insert;  /* ou NULL */
} NvEdicao;

/* O trecho [ini, fim) já está todo grifado? */
gboolean nv_grifo_tem      (const char *texto,
                            guint       ini,
                            guint       fim);
/* Grifa o trecho, um grifo por parágrafo; já grifado, tira. Com nota, grifa se faltar e cria o rodapé.
 * Devolve NvEdicao do fim para o começo (aplicar em ordem), ou NULL se ali não dá (código, imagem). */
GArray  *nv_grifo_edicoes  (const char *texto,
                            guint       ini,
                            guint       fim,
                            const char *nota);
/* As edições aplicadas num texto solto. */
char    *nv_grifo_aplicar  (const char   *texto,
                            const GArray *edicoes);

G_END_DECLS
