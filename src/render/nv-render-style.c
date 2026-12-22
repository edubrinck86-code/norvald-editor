/* CSS do desenho, a partir dos números neutros de nv_md_estilo.h.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-render-private.h"

void
nv_render_style_ensure (void)
{
  static const double sizes[] = NV_MD_TITULO_TAMANHOS;
  static const int weights[] = NV_MD_TITULO_PESOS;
  static const int above[] = NV_MD_TITULO_ACIMA;
  static const int below[] = NV_MD_TITULO_ABAIXO;
  static const struct { const char *name; const char *color; } callouts[] = {
    { "nota", "@accent_color" },
    { "dica", "@success_color" },
    { "importante", "@purple_2" },
    { "aviso", "@warning_color" },
    { "perigo", "@error_color" },
  };
  static gboolean done;
  g_autoptr(GString) css = NULL;
  g_autoptr(GtkCssProvider) provider = NULL;
  char number[G_ASCII_DTOSTR_BUF_SIZE];

  if (done)
    return;
  done = TRUE;

  css = g_string_new (NULL);
  g_string_append_printf (css,
                          ".nv-leitura { font-family: \"" NV_MD_FONTE_TEXTO "\"; font-size: %dpx; }\n",
                          (int)NV_MD_CORPO);
  g_string_append_printf (css, ".nv-leitura label.nv-texto { line-height: %s; }\n",
                          g_ascii_formatd (number, sizeof number, "%.2f", NV_MD_ENTRELINHA));

  for (guint i = 0; i < 6; i++)
    g_string_append_printf (css,
                            ".nv-leitura .nv-h%u label { font-size: %dpx; font-weight: %d; line-height: 1.25; }\n"
                            ".nv-leitura .nv-h%u { margin-top: %dpx; margin-bottom: %dpx; }\n",
                            i + 1, (int)sizes[i], weights[i], i + 1, above[i], below[i]);

  g_string_append_printf (css,
                          ".nv-leitura .nv-h1 label { font-family: \"" NV_MD_FONTE_TITULO "\"; }\n"
                          ".nv-leitura .nv-h2 { border-bottom: 1px solid @nv_linha; padding-bottom: 4px; }\n"
                          ".nv-leitura .nv-h6 label { color: @nv_tinta2; }\n"
                          ".nv-leitura .nv-citacao { border-left: %dpx solid @nv_linha_forte; padding-left: %dpx; }\n"
                          ".nv-leitura .nv-citacao label.nv-texto { color: @nv_tinta2; }\n",
                          NV_MD_BARRA_CITACAO, NV_MD_RECUO_CITACAO);

  for (guint i = 0; i < G_N_ELEMENTS (callouts); i++)
    g_string_append_printf (css,
                            ".nv-leitura .nv-aviso-%s { border-left: %dpx solid %s; background-color: alpha(%s, %s); }\n"
                            ".nv-leitura .nv-aviso-%s .nv-aviso-titulo label { color: %s; font-weight: 600; }\n",
                            callouts[i].name, NV_MD_BARRA_CITACAO, callouts[i].color, callouts[i].color,
                            g_ascii_formatd (number, sizeof number, "%.2f", NV_MD_AVISO_ALFA),
                            callouts[i].name, callouts[i].color);

  g_string_append_printf (css,
                          ".nv-leitura .nv-aviso { border-radius: 0 %dpx %dpx 0; padding: 10px 14px; }\n"
                          ".nv-leitura .nv-codigo { border-radius: %dpx; background-color: @nv_cartao; }\n"
                          ".nv-leitura .nv-codigo-topo { padding: 2px 6px 0 14px; }\n"
                          ".nv-leitura .nv-codigo-topo button { min-height: 24px; min-width: 24px; padding: 0; }\n"
                          ".nv-leitura .nv-codigo textview, .nv-leitura .nv-codigo textview > text { background: none; font-family: \"" NV_MD_FONTE_MONO "\"; font-size: %dpx; }\n",
                          NV_MD_CANTO, NV_MD_CANTO, NV_MD_CANTO, (int)NV_MD_CODIGO);
  g_string_append_printf (css,
                          ".nv-leitura .nv-tabela { border-top: 1px solid @nv_linha; border-left: 1px solid @nv_linha; }\n"
                          ".nv-leitura .nv-celula { border-right: 1px solid @nv_linha; border-bottom: 1px solid @nv_linha; padding: 6px 12px; }\n"
                          ".nv-leitura .nv-cabecalho { background-color: @nv_cartao; font-weight: 600; }\n"
                          ".nv-leitura .nv-detalhe { border: 1px solid @nv_linha; border-radius: %dpx; padding: 8px 12px; }\n"
                          ".nv-leitura .nv-marcador { min-width: %dpx; color: @nv_tinta2; }\n",
                          NV_MD_CANTO, NV_MD_RECUO_LISTA);
  g_string_append_printf (css,
                          ".nv-leitura checkbutton.nv-tarefa { padding: 0; margin-top: 4px; }\n"
                          ".nv-leitura checkbutton.nv-tarefa check { border-radius: 999px; min-width: %dpx; min-height: %dpx; -gtk-icon-size: 12px; padding: 0; }\n"
                          ".nv-leitura .nv-feita label.nv-texto { color: @nv_tinta2; }\n"
                          ".nv-leitura .nv-formula { font-size: 18px; font-style: italic; }\n"
                          ".nv-leitura .nv-rodape { font-size: 12.5px; color: @nv_tinta2; }\n"
                          ".nv-leitura .nv-imagem-vazia { border: 1px dashed @nv_linha_forte; border-radius: %dpx; padding: 26px 12px; }\n",
                          NV_MD_MARCA_TAREFA, NV_MD_MARCA_TAREFA, NV_MD_CANTO);

  g_string_append (css,
                   "popover.nv-barrinha > contents { padding: 4px; font-family: \"" NV_MD_FONTE_TEXTO "\"; }\n"
                   "popover.nv-barrinha button { min-height: 26px; padding: 0 10px; border-radius: 9px; font-weight: 400; }\n"
                   "popover.nv-barrinha label { padding: 0 4px; }\n");

  provider = gtk_css_provider_new ();
  gtk_css_provider_load_from_string (provider, css->str);
  gtk_style_context_add_provider_for_display (gdk_display_get_default (),
                                              GTK_STYLE_PROVIDER (provider),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}
