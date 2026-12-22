/* Rodapé da nota: quem a cita e quantas palavras ela tem.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "editor-page.h"

G_BEGIN_DECLS

GtkWidget *nv_backlinks_new    (void);
void       nv_backlinks_update (GtkWidget  *bar,
                                EditorPage *page);

G_END_DECLS
