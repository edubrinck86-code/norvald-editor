/* nv-render-gtk: desenha em GTK4 a árvore do nv-md. Não analisa texto, só desenha.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <adwaita.h>

G_BEGIN_DECLS

/* A 35%. O cobre da Biblioteca: o mesmo grifo na leitura e na edição. */
#define NV_COR_GRIFO "#c8834f"

#define NV_TYPE_RENDER_VIEW (nv_render_view_get_type ())
G_DECLARE_FINAL_TYPE (NvRenderView, nv_render_view, NV, RENDER_VIEW, AdwBin)

/* Sinais:
 *  "open-link"   (int tipo nv_md_run_kind, char *alvo, char *ancora)
 *  "toggle-task" (guint byte da marca)
 *  "edit-at"     (guint byte do bloco, char *palavra ou NULL)
 *  "moved"       () a rolagem mudou
 *  "selected"    (guint ini, guint fim no arquivo, char *texto, GdkRectangle *onde, na vista)
 *                texto selecionado, ou NULL quando foi só um clique num grifo; ini == fim: nada selecionado */
NvRenderView *nv_render_view_new              (void);
void          nv_render_view_set_text         (NvRenderView *self,
                                               const char   *utf8,
                                               GFile        *base_dir);
guint         nv_render_view_get_top_offset   (NvRenderView *self);
void          nv_render_view_scroll_to_offset (NvRenderView *self,
                                               guint         offset);
/* Uma linha "tipo@byte" por bloco desenhado; para os testes. */
char         *nv_render_view_describe         (NvRenderView *self);

G_END_DECLS
