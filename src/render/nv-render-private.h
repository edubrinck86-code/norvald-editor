/* Peças internas do desenhista. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gtksourceview/gtksource.h>
#include <nv_md.h>
#include <nv_md_estilo.h>

#include "nv-render-view.h"

G_BEGIN_DECLS

/* De onde, no arquivo, saiu um pedaço do rótulo (bytes do texto do rótulo). */
gboolean   nv_render_label_origem (GtkWidget *label,
                                   guint      de,
                                   guint      ate,
                                   guint     *ini,
                                   guint     *fim);
/* O grifo que cobre o byte, se houver. */
gboolean   nv_render_label_grifo  (GtkWidget *label,
                                   guint      byte,
                                   guint     *ini,
                                   guint     *fim);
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
