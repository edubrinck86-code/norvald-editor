/* O que acrescentamos à janela: barra, cadernos, índice, rodapé e modo foco.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "editor-window.h"
#include "editor-page.h"

G_BEGIN_DECLS

void     nv_window_attach          (EditorWindow *window,
                                    GtkWidget    *header_bar,
                                    GtkBox       *content,
                                    GtkBox       *middle,
                                    AdwTabView   *tab_view,
                                    GtkWidget    *tab_bar,
                                    GtkWidget    *statusbar);
void     nv_window_set_notes_mode  (EditorWindow *window,
                                    gboolean      notes);
gboolean nv_window_is_notes_mode   (EditorWindow *window);
void     nv_window_page_changed    (EditorPage   *page);
void     nv_window_page_moved      (EditorPage   *page);
void     nv_window_open_note       (EditorWindow *window,
                                    const char   *path,
                                    const char   *heading);
void     nv_window_open_wiki       (EditorPage   *page,
                                    const char   *target,
                                    const char   *heading);
void     nv_window_open_relative   (EditorPage   *page,
                                    const char   *href);
void     nv_window_search_notes    (EditorPage   *page,
                                    const char   *query);
/* Notas por salvar adiam o fechamento; TRUE quer dizer "fecho depois". */
gboolean nv_window_hold_close      (EditorWindow *window);
gboolean nv_window_hold_close_page (EditorWindow *window,
                                    EditorPage   *page);

G_END_DECLS
