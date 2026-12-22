/* Tabela com alinhamento por coluna. SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-render-private.h"

#define MAX_CELLS 4000

GtkWidget *
nv_render_table_new (NvRenderView      *view,
                     const nv_md_block *block)
{
  GtkWidget *scroller = gtk_scrolled_window_new ();
  GtkWidget *grid = gtk_grid_new ();
  nv_md_block_info info;
  guint cells = 0;

  nv_md_block_get (block, &info);

  for (size_t r = 0; r < info.n_children; r++)
    {
      const nv_md_block *row = nv_md_block_child (block, r);
      nv_md_block_info row_info;

      nv_md_block_get (row, &row_info);

      for (size_t c = 0; c < row_info.n_children && cells < MAX_CELLS; c++, cells++)
        {
          const nv_md_block *cell = nv_md_block_child (row, c);
          GtkWidget *label = nv_render_label_new (view, cell);
          nv_md_block_info cell_info;
          float xalign = 0;

          nv_md_block_get (cell, &cell_info);
          if (cell_info.align == NV_MD_ALIGN_CENTER)
            xalign = .5;
          else if (cell_info.align == NV_MD_ALIGN_RIGHT)
            xalign = 1;

          gtk_label_set_xalign (GTK_LABEL (label), xalign);
          /* célula curta não quebra: quebrando, a altura da tabela era medida na largura mínima */
          gtk_label_set_wrap (GTK_LABEL (label), g_utf8_strlen (gtk_label_get_text (GTK_LABEL (label)), -1) > 40);
          gtk_label_set_max_width_chars (GTK_LABEL (label), 40);
          gtk_widget_add_css_class (label, "nv-celula");
          if (cell_info.header)
            gtk_widget_add_css_class (label, "nv-cabecalho");
          gtk_grid_attach (GTK_GRID (grid), label, c, r, 1, 1);
        }
    }

  gtk_widget_add_css_class (grid, "nv-tabela");
  gtk_widget_set_halign (grid, GTK_ALIGN_START);
  gtk_widget_set_valign (grid, GTK_ALIGN_START);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_propagate_natural_width (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), grid);

  return scroller;
}
