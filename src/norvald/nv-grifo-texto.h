/* As edições do grifo aplicadas no texto aberto, num desfazer só.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

/* FALSE se ali não dá para grifar (código, imagem); nada muda. */
gboolean nv_grifo_no_texto (GtkTextBuffer *buffer,
                            guint          ini,
                            guint          fim,
                            const char    *nota);

G_END_DECLS
