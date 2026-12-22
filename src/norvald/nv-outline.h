/* Índice do texto, à direita: os títulos, com a seção atual marcada.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "editor-page.h"

G_BEGIN_DECLS

GtkWidget *nv_outline_new    (void);
/* Relê os títulos da página (NULL esvazia). */
void       nv_outline_update (GtkWidget  *outline,
                              EditorPage *page);
void       nv_outline_mark   (GtkWidget  *outline,
                              EditorPage *page);

G_END_DECLS
