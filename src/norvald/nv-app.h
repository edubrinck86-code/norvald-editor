/* O que acrescentamos ao programa: --notas, atalhos, estilo e a identidade.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "editor-application.h"

G_BEGIN_DECLS

void nv_app_init_options  (EditorApplication *app);
void nv_app_startup       (EditorApplication *app);
/* TRUE quando a linha de comando já foi tratada. */
gboolean nv_app_command_line (EditorApplication       *app,
                              GApplicationCommandLine *command_line,
                              guint                    n_files);
/* Depois de a sessão voltar. */
void nv_app_restored      (EditorApplication *app);
void nv_app_window_added  (GtkWindow         *window);
/* Diz à casca se a janela é o Editor ou as Notas. */
void nv_app_identify      (EditorWindow      *window);

G_END_DECLS
