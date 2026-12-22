/* Markdown vivo na edição: só etiquetas de texto, o conteúdo não muda.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

void nv_live_apply (GtkTextBuffer *buffer,
                    const GdkRGBA *dim,
                    const GdkRGBA *grifo);
void nv_live_clear (GtkTextBuffer *buffer);

G_END_DECLS
