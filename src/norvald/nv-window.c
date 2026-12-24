/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include "editor-application.h"
#include "editor-document.h"
#include "editor-page-private.h"
#include "editor-session.h"

#include "nv-app.h"
#include "nv-autosave.h"
#include "nv-backlinks.h"
#include "nv-index.h"
#include "nv-logic.h"
#include "nv-outline.h"
#include "nv-page.h"
#include "nv-settings.h"
#include "nv-sidebar.h"
#include "nv-window.h"

typedef struct
{
  EditorWindow *window;  /* dono */
  AdwTabView   *tab_view;
  GtkWidget    *header;
  GtkWidget    *title_stack;
  GtkWidget    *sidebar;
  GtkWidget    *outline;
  GtkWidget    *backlinks;
  GtkWidget    *statusbar;
  GtkWidget    *sidebar_button;
  GtkWidget    *eye_button;
  GtkWidget    *outline_button;
  GtkWidget    *state_label;
  guint         update_source;
  guint         close_source;
  guint         notes_mode : 1;
  guint         focus : 1;
  guint         statusbar_was_visible : 1;
  guint         flushed : 1;
} NvWindow;

static NvWindow *
get_data (EditorWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "nv-window");
}

static void
nv_window_free (gpointer data)
{
  NvWindow *self = data;

  g_clear_handle_id (&self->update_source, g_source_remove);
  g_clear_handle_id (&self->close_source, g_source_remove);
  g_free (self);
}

/* ---- estado da barra ---- */

static void
update_chrome (NvWindow *self)
{
  EditorPage *page = editor_window_get_visible_page (self->window);
  gboolean markdown = page != NULL && nv_page_is_markdown (page);
  gboolean reading = markdown && nv_page_is_reading (page);

  gtk_widget_set_visible (self->eye_button, markdown);
  gtk_button_set_icon_name (GTK_BUTTON (self->eye_button),
                            reading ? "view-reveal-symbolic" : "document-edit-symbolic");
  gtk_widget_set_tooltip_text (self->eye_button, reading ? "Editar (Ctrl+E)" : "Ler (Ctrl+E)");
  gtk_widget_set_visible (self->outline_button, markdown);
  gtk_widget_set_visible (self->state_label, markdown);
  if (markdown)
    gtk_label_set_label (GTK_LABEL (self->state_label), nv_page_save_state (page));

  gtk_widget_set_visible (self->sidebar, self->notes_mode && !self->focus);
  gtk_widget_set_visible (self->outline,
                          markdown && !self->focus &&
                          g_settings_get_boolean (nv_settings (), "show-outline"));
}

static gboolean
update_cb (gpointer data)
{
  NvWindow *self = data;
  EditorPage *page = editor_window_get_visible_page (self->window);
  GFile *file = page ? editor_document_get_file (editor_page_get_document (page)) : NULL;
  g_autofree char *path = file ? g_file_get_path (file) : NULL;

  self->update_source = 0;
  update_chrome (self);
  if (gtk_widget_get_visible (self->outline))
    nv_outline_update (self->outline, page);
  nv_backlinks_update (self->backlinks, self->focus ? NULL : page);
  nv_sidebar_set_current (self->sidebar, path);

  return G_SOURCE_REMOVE;
}

/* Junta várias mudanças seguidas numa atualização só. */
static void
queue_update (NvWindow *self)
{
  update_chrome (self);
  if (self->update_source == 0)
    self->update_source = g_timeout_add (150, update_cb, self);
}

void
nv_window_page_changed (EditorPage *page)
{
  EditorWindow *window = _editor_page_get_window (page);
  NvWindow *self = window ? get_data (window) : NULL;

  if (self != NULL && editor_window_get_visible_page (window) == page)
    queue_update (self);
}

void
nv_window_page_moved (EditorPage *page)
{
  EditorWindow *window = _editor_page_get_window (page);
  NvWindow *self = window ? get_data (window) : NULL;

  if (self != NULL && gtk_widget_get_visible (self->outline) &&
      editor_window_get_visible_page (window) == page)
    nv_outline_mark (self->outline, page);
}

static void
on_visible_page (NvWindow *self)
{
  queue_update (self);
}

static void
on_n_pages (NvWindow *self)
{
  /* uma barra só: as abas ocupam o lugar do título quando há mais de uma */
  gtk_stack_set_visible_child_name (GTK_STACK (self->title_stack),
                                    adw_tab_view_get_n_pages (self->tab_view) > 1 ? "tabs" : "title");
}

/* ---- ações ---- */

static void
mode_action (GSimpleAction *action,
             GVariant      *param,
             gpointer       data)
{
  NvWindow *self = data;
  EditorPage *page = editor_window_get_visible_page (self->window);

  if (page != NULL && nv_page_is_markdown (page))
    nv_page_set_reading (page, !nv_page_is_reading (page));
}

static void
outline_action (GSimpleAction *action,
                GVariant      *param,
                gpointer       data)
{
  g_settings_set_boolean (nv_settings (), "show-outline",
                          !g_settings_get_boolean (nv_settings (), "show-outline"));
}

static void
on_outline_setting (NvWindow *self)
{
  queue_update (self);
}

void
nv_window_set_notes_mode (EditorWindow *window,
                          gboolean      notes)
{
  NvWindow *self = get_data (window);
  int width, height;

  if (self->notes_mode == (guint)!!notes)
    return;

  self->notes_mode = !!notes;
  if (notes)
    {
      g_mkdir_with_parents (nv_settings_notes_dir (), 0700);
      nv_index_refresh (nv_index_get ());
      gtk_window_get_default_size (GTK_WINDOW (window), &width, &height);
      gtk_window_set_default_size (GTK_WINDOW (window), MAX (width, 1180), MAX (height, 760));
    }
  nv_app_identify (window);
  queue_update (self);
}

gboolean
nv_window_is_notes_mode (EditorWindow *window)
{
  return get_data (window)->notes_mode;
}

static void
sidebar_action (GSimpleAction *action,
                GVariant      *param,
                gpointer       data)
{
  NvWindow *self = data;

  nv_window_set_notes_mode (self->window, !self->notes_mode);
}

static void
set_focus_mode (NvWindow *self,
                gboolean  focus)
{
  if (self->focus == (guint)!!focus)
    return;

  self->focus = !!focus;
  if (focus)
    self->statusbar_was_visible = gtk_widget_get_visible (self->statusbar);
  gtk_widget_set_visible (self->statusbar, !focus && self->statusbar_was_visible);
  gtk_widget_set_visible (self->header, !focus);
  if (focus)
    gtk_widget_add_css_class (GTK_WIDGET (self->window), "nv-foco");
  else
    gtk_widget_remove_css_class (GTK_WIDGET (self->window), "nv-foco");
  queue_update (self);
}

static void
focus_action (GSimpleAction *action,
              GVariant      *param,
              gpointer       data)
{
  NvWindow *self = data;

  set_focus_mode (self, !self->focus);
}

static gboolean
on_escape (GtkWidget *widget,
           GVariant  *args,
           gpointer   data)
{
  NvWindow *self = data;

  if (!self->focus)
    return FALSE;

  set_focus_mode (self, FALSE);

  return TRUE;
}

/* ---- abrir ---- */

void
nv_window_open_note (EditorWindow *window,
                     const char   *path,
                     const char   *heading)
{
  g_autoptr(GFile) file = g_file_new_for_path (path);
  g_autoptr(EditorPage) previous = NULL;
  EditorPage *page = editor_window_get_visible_page (window);

  if (page != NULL)
    previous = g_object_ref (page);

  page = editor_session_open (EDITOR_SESSION_DEFAULT, window, file, NULL);
  if (page == NULL)
    return;

  /* nas Notas, uma nota por vez: a anterior sai se não há nada por salvar */
  if (nv_window_is_notes_mode (window) && previous != NULL && previous != page &&
      _editor_page_get_window (previous) == window && !editor_page_get_is_modified (previous))
    {
      GFile *old = editor_document_get_file (editor_page_get_document (previous));

      if (old != NULL && nv_settings_is_note (old))
        editor_session_remove_page (EDITOR_SESSION_DEFAULT, previous);
    }

  if (heading != NULL && heading[0])
    nv_page_jump_to_heading (page, heading);
}

static char *
dir_of_page (EditorPage *page)
{
  GFile *file = editor_document_get_file (editor_page_get_document (page));
  g_autofree char *path = file ? g_file_get_path (file) : NULL;

  return path ? g_path_get_dirname (path) : g_strdup (nv_settings_notes_dir ());
}

void
nv_window_open_wiki (EditorPage *page,
                     const char *target,
                     const char *heading)
{
  EditorWindow *window = _editor_page_get_window (page);
  g_autofree char *dir = dir_of_page (page);
  g_autofree char *path = NULL;
  const NvNote *note;

  if (window == NULL)
    return;

  /* [[#título]] é na própria nota */
  if (target == NULL || target[0] == 0)
    {
      nv_page_jump_to_heading (page, heading);
      return;
    }

  note = nv_notes_resolve (nv_index_notes (nv_index_get ()), target, dir);
  if (note != NULL)
    {
      path = g_strdup (note->path);
    }
  else
    {
      g_autoptr(GError) error = NULL;

      if (!(path = nv_notes_create (dir, target, &error)))
        {
          g_warning ("Nota não criada: %s", error->message);
          return;
        }
      g_object_set_data (G_OBJECT (g_application_get_default ()), "nv-edit-next", GINT_TO_POINTER (1));
      nv_index_refresh (nv_index_get ());
    }

  nv_window_open_note (window, path, heading);
}

void
nv_window_open_relative (EditorPage *page,
                         const char *href)
{
  EditorWindow *window = _editor_page_get_window (page);
  g_autofree char *dir = dir_of_page (page);
  g_autofree char *plain = g_strndup (href, strcspn (href, "#"));
  g_autofree char *decoded = g_uri_unescape_string (plain, NULL);
  g_autofree char *path = NULL;
  g_autoptr(GFile) file = NULL;

  if (window == NULL)
    return;

  if (decoded == NULL || decoded[0] == 0)
    {
      if (href[0] == '#')
        nv_page_jump_to_heading (page, href + 1);
      return;
    }

  path = g_canonicalize_filename (decoded, dir);
  if (!g_file_test (path, G_FILE_TEST_EXISTS))
    return;

  if (nv_is_markdown_name (path) || g_str_has_suffix (path, ".txt"))
    {
      nv_window_open_note (window, path, NULL);
    }
  else if (!g_str_has_suffix (path, ".desktop"))
    {
      g_autoptr(GtkFileLauncher) launcher = NULL;

      file = g_file_new_for_path (path);
      launcher = gtk_file_launcher_new (file);
      gtk_file_launcher_set_always_ask (launcher, g_file_test (path, G_FILE_TEST_IS_EXECUTABLE));
      gtk_file_launcher_launch (launcher, GTK_WINDOW (window), NULL, NULL, NULL);
    }
}

void
nv_window_search_notes (EditorPage *page,
                        const char *query)
{
  EditorWindow *window = _editor_page_get_window (page);

  if (window == NULL)
    return;

  nv_window_set_notes_mode (window, TRUE);
  nv_sidebar_search (get_data (window)->sidebar, query);
}

/* ---- fechar sem perder o que a nota ainda não gravou ---- */

static gboolean
still_saving (EditorPage *page)
{
  return editor_document_get_busy (editor_page_get_document (page));
}

static gboolean
close_cb (gpointer data)
{
  NvWindow *self = data;

  for (guint i = 0; i < editor_window_get_n_pages (self->window); i++)
    {
      if (still_saving (editor_window_get_nth_page (self->window, i)))
        return G_SOURCE_CONTINUE;
    }

  self->close_source = 0;
  gtk_window_close (GTK_WINDOW (self->window));

  return G_SOURCE_REMOVE;
}

gboolean
nv_window_hold_close (EditorWindow *window)
{
  NvWindow *self = get_data (window);
  gboolean started = FALSE;

  if (self->close_source != 0)
    return TRUE;

  /* uma tentativa só: se a gravação falhar, vale a pergunta original */
  if (self->flushed)
    return FALSE;

  for (guint i = 0; i < editor_window_get_n_pages (window); i++)
    started |= nv_autosave_flush (editor_page_get_document (editor_window_get_nth_page (window, i)));

  if (!started)
    return FALSE;

  self->flushed = TRUE;
  self->close_source = g_timeout_add (50, close_cb, self);

  return TRUE;
}

static gboolean
close_page_cb (gpointer data)
{
  EditorPage *page = data;
  EditorWindow *window = _editor_page_get_window (page);

  if (window != NULL && still_saving (page))
    return G_SOURCE_CONTINUE;

  if (window != NULL)
    {
      AdwTabView *view = get_data (window)->tab_view;

      adw_tab_view_close_page (view, adw_tab_view_get_page (view, GTK_WIDGET (page)));
    }

  return G_SOURCE_REMOVE;
}

gboolean
nv_window_hold_close_page (EditorWindow *window,
                           EditorPage   *page)
{
  if (!nv_autosave_flush (editor_page_get_document (page)))
    return FALSE;

  g_timeout_add_full (G_PRIORITY_DEFAULT, 50, close_page_cb, g_object_ref (page), g_object_unref);

  return TRUE;
}

/* ---- montagem ---- */

/* Sinais de objetos que duram mais que a janela: recebem a janela e morrem com ela. */
static void
on_outline_setting_trampoline (GSettings    *settings,
                               const char   *key,
                               EditorWindow *window)
{
  on_outline_setting (get_data (window));
}

static void
on_index_changed_trampoline (NvIndex      *index,
                             EditorWindow *window)
{
  queue_update (get_data (window));
}

static GtkWidget *
header_button (const char *icon,
               const char *tip,
               const char *action)
{
  GtkWidget *button = gtk_button_new_from_icon_name (icon);

  gtk_widget_set_tooltip_text (button, tip);
  gtk_actionable_set_action_name (GTK_ACTIONABLE (button), action);
  gtk_widget_add_css_class (button, "flat");

  return button;
}

void
nv_window_attach (EditorWindow *window,
                  GtkWidget    *header_bar,
                  GtkBox       *content,
                  GtkBox       *middle,
                  AdwTabView   *tab_view,
                  GtkWidget    *tab_bar,
                  GtkWidget    *statusbar)
{
  static const GActionEntry actions[] = {
    { "nv-mode", mode_action },
    { "nv-outline", outline_action },
    { "nv-sidebar", sidebar_action },
    { "nv-focus", focus_action },
  };
  AdwHeaderBar *header = ADW_HEADER_BAR (header_bar);
  NvWindow *self = g_new0 (NvWindow, 1);
  GtkWidget *title = adw_header_bar_get_title_widget (header);
  GtkWidget *tabs = GTK_WIDGET (adw_tab_bar_new ());
  GtkEventController *shortcuts = gtk_shortcut_controller_new ();

  self->window = window;
  self->tab_view = tab_view;
  self->header = header_bar;
  self->statusbar = statusbar;
  g_object_set_data_full (G_OBJECT (window), "nv-window", self, nv_window_free);
  g_action_map_add_action_entries (G_ACTION_MAP (window), actions, G_N_ELEMENTS (actions), self);

  /* barra única; os botões da janela seguem o sistema (button-layout), um lugar só para mudar em todo app */
  gtk_widget_set_visible (tab_bar, FALSE);
  self->title_stack = gtk_stack_new ();
  gtk_widget_set_hexpand (self->title_stack, TRUE);
  g_object_ref (title);
  adw_header_bar_set_title_widget (header, NULL);
  gtk_stack_add_named (GTK_STACK (self->title_stack), title, "title");
  g_object_unref (title);
  adw_tab_bar_set_view (ADW_TAB_BAR (tabs), tab_view);
  adw_tab_bar_set_autohide (ADW_TAB_BAR (tabs), FALSE);
  gtk_widget_add_css_class (tabs, "inline");
  gtk_stack_add_named (GTK_STACK (self->title_stack), tabs, "tabs");
  adw_header_bar_set_title_widget (header, self->title_stack);

  self->sidebar_button = header_button ("sidebar-show-symbolic", "Cadernos e notas (F8)", "win.nv-sidebar");
  self->eye_button = header_button ("view-reveal-symbolic", "Editar (Ctrl+E)", "win.nv-mode");
  self->outline_button = header_button ("view-list-bullet-symbolic", "Índice (Ctrl+Shift+O)", "win.nv-outline");
  self->state_label = gtk_label_new (NULL);
  gtk_widget_add_css_class (self->state_label, "nv-estado");
  adw_header_bar_pack_start (header, self->sidebar_button);
  adw_header_bar_pack_end (header, self->outline_button);
  adw_header_bar_pack_end (header, self->eye_button);
  adw_header_bar_pack_end (header, self->state_label);

  self->sidebar = nv_sidebar_new (window);
  self->outline = nv_outline_new ();
  self->backlinks = nv_backlinks_new ();
  gtk_box_prepend (content, self->sidebar);
  gtk_box_append (content, self->outline);
  gtk_box_append (middle, self->backlinks);

  gtk_shortcut_controller_add_shortcut (GTK_SHORTCUT_CONTROLLER (shortcuts),
                                        gtk_shortcut_new (gtk_keyval_trigger_new (GDK_KEY_Escape, 0),
                                                          gtk_callback_action_new (on_escape, self, NULL)));
  gtk_widget_add_controller (GTK_WIDGET (window), shortcuts);

  g_signal_connect_swapped (window, "notify::visible-page", G_CALLBACK (on_visible_page), self);
  g_signal_connect_swapped (tab_view, "notify::n-pages", G_CALLBACK (on_n_pages), self);
  g_signal_connect_object (nv_settings (), "changed::show-outline",
                           G_CALLBACK (on_outline_setting_trampoline), window, 0);
  g_signal_connect_object (nv_index_get (), "changed",
                           G_CALLBACK (on_index_changed_trampoline), window, 0);

  queue_update (self);
}
