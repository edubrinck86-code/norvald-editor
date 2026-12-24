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

  provider = gtk_css_provider_new ();
  gtk_css_provider_load_from_string (provider, css->str);
  gtk_style_context_add_provider_for_display (gdk_display_get_default (),
                                              GTK_STYLE_PROVIDER (provider),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

  /* a barrinha vem depois do CSS do sistema: fundo cheio e aro de cobre inteiro, igual no Leitor e na Biblioteca */
  g_clear_object (&provider);
  provider = gtk_css_provider_new ();
  gtk_css_provider_load_from_string (provider,
                                     "popover.nv-barrinha > contents { padding: 4px; background-color: @popover_bg_color; border: 1px solid #c8834f; border-radius: 14px; font-family: \"" NV_MD_FONTE_TEXTO "\"; }\n"
                                     "popover.nv-barrinha button { min-height: 32px; min-width: 18px; padding: 0 8px; border-radius: 10px; font-weight: 400; color: @nv_tinta2; }\n"
                                     "popover.nv-barrinha button:hover { background-color: @nv_cartao; color: @nv_tinta; }\n"
                                     "popover.nv-barrinha .nv-amostra { min-width: 20px; min-height: 13px; border-radius: 2px; background-color: rgb(200, 131, 79); }\n"
                                     "popover.nv-barrinha separator { margin: 6px 4px; background-color: @nv_linha; }\n"
                                     "popover.nv-barrinha button.nv-onde { color: mix(#c8834f, @nv_tinta, 0.3); }\n"
                                     "popover.nv-barrinha .nv-baixo { border-top: 1px solid @nv_linha; margin-top: 4px; padding-top: 4px; }\n"
                                     "popover.nv-barrinha .nv-baixo button { min-height: 28px; }\n"
                                     "popover.nv-barrinha .nv-nome { font-family: \"Libre Caslon Text\", serif; font-size: 14px; font-weight: 400; }\n"
                                     "popover.nv-barrinha .nv-dado, popover.nv-barrinha .nv-detalhe { color: @nv_tinta3; font-size: 12px; }\n"
                                     "popover.nv-barrinha .nv-baixo box > label { padding: 4px 8px; }\n"
                                     "popover.nv-barrinha .nv-baixo button label { padding: 0; }\n"
                                     "popover.nv-barrinha entry { margin-top: 4px; min-height: 32px; border-top: 1px solid @nv_linha; border-radius: 0; background: none; box-shadow: none; outline: none; }\n");
  gtk_style_context_add_provider_for_display (gdk_display_get_default (),
                                              GTK_STYLE_PROVIDER (provider),
                                              GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
}
