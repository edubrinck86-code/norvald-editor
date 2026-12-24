/* A barrinha que sobe sobre o texto selecionado. Só mostra e avisa; quem age é a aba.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define NV_TYPE_BARRINHA (nv_barrinha_get_type ())
G_DECLARE_FINAL_TYPE (NvBarrinha, nv_barrinha, NV, BARRINHA, GtkPopover)

/* Sinais: "grifar" (), "anotar" (char *nota), "copiar" (gboolean com_a_fonte) */
NvBarrinha *nv_barrinha_new      (GtkWidget          *dono);
void        nv_barrinha_mostrar  (NvBarrinha         *self,
                                  const GdkRectangle *onde,
                                  gboolean            grifado,
                                  const char         *trecho,  /* o motor diz onde mais ele aparece */
                                  const char         *aqui);   /* o arquivo aberto, ou NULL */
void        nv_barrinha_recado   (NvBarrinha         *self,
                                  const char         *texto);
void        nv_barrinha_esconder (NvBarrinha         *self);

G_END_DECLS
