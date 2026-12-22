/* À esquerda: cadernos e, ao lado, as notas do caderno escolhido.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "editor-window.h"

G_BEGIN_DECLS

GtkWidget *nv_sidebar_new         (EditorWindow *window);
void       nv_sidebar_set_current (GtkWidget    *sidebar,
                                   const char   *path);
void       nv_sidebar_search      (GtkWidget    *sidebar,
                                   const char   *query);

G_END_DECLS
