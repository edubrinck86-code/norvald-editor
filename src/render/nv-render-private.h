/* Peças internas do desenhista. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gtksourceview/gtksource.h>
#include <nv_md.h>
#include <nv_md_estilo.h>

#include "nv-render-view.h"

G_BEGIN_DECLS

GtkWidget *nv_render_label_new    (NvRenderView      *view,
                                   const nv_md_block *block);
GtkWidget *nv_render_code_new     (const nv_md_block *block);
GtkWidget *nv_render_table_new    (NvRenderView      *view,
                                   const nv_md_block *block);
GtkWidget *nv_render_image_new    (const nv_md_block *block,
                                   GFile             *base_dir);
void       nv_render_style_ensure (void);
void       nv_render_emit_link    (NvRenderView *view,
                                   int           kind,
                                   const char   *target,
                                   const char   *anchor);

G_END_DECLS
