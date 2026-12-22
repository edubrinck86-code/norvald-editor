/* O que acrescentamos a cada aba: leitura, atalhos, ligações e salvamento.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "editor-page.h"

G_BEGIN_DECLS

void         nv_page_attach      (EditorPage *page);
/* Transformação de "implicit-trailing-newline": arquivo sem quebra no fim continua sem. */
gboolean     nv_page_bind_newline (GBinding     *binding,
                                   const GValue *from,
                                   GValue       *to,
                                   gpointer      document);
gboolean     nv_page_is_markdown (EditorPage *page);
gboolean     nv_page_is_reading  (EditorPage *page);
void         nv_page_set_reading (EditorPage *page,
                                  gboolean    reading);
/* Byte do parágrafo que está no topo, na leitura ou na edição. */
guint        nv_page_get_top     (EditorPage *page);
/* Vai até o byte, na leitura. */
void         nv_page_jump        (EditorPage *page,
                                  guint       byte);
void         nv_page_jump_to_heading (EditorPage *page,
                                      const char *heading);
char        *nv_page_get_text    (EditorPage *page);
const char  *nv_page_save_state  (EditorPage *page);

G_END_DECLS
