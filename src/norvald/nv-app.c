/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <gdk/wayland/gdkwayland.h>

#include "editor-document.h"
#include "editor-session.h"
#include "editor-window.h"
#include "editor-page.h"

#include "nv-app.h"
#include "nv-settings.h"
#include "nv-window.h"

void
nv_app_init_options (EditorApplication *app)
{
  g_application_add_main_option (G_APPLICATION (app), "notas", 0, G_OPTION_FLAG_NONE,
                                 G_OPTION_ARG_NONE, "Abrir as Notas", NULL);
}

static void
load_css (const char *resource,
          guint       priority)
{
  GtkCssProvider *provider = gtk_css_provider_new ();

  gtk_css_provider_load_from_resource (provider, resource);
  gtk_style_context_add_provider_for_display (gdk_display_get_default (),
                                              GTK_STYLE_PROVIDER (provider), priority);
  g_object_unref (provider);
}

static void
on_dark_changed (AdwStyleManager *manager,
                 GParamSpec      *pspec,
                 GtkCssProvider  *provider)
{
  gtk_css_provider_load_from_resource (provider,
                                       adw_style_manager_get_dark (manager)
                                         ? "/org/gnome/TextEditor/nv/escuro.css"
                                         : "/org/gnome/TextEditor/nv/claro.css");
}

void
nv_app_startup (EditorApplication *app)
{
  static const struct { const char *action; const char *accels[2]; } keys[] = {
    { "win.nv-mode", { "<Control>e", NULL } },
    { "win.nv-outline", { "<Control><Shift>o", NULL } },
    { "win.nv-sidebar", { "F8", NULL } },
    { "win.nv-focus", { "<Control><Shift>f", NULL } },
  };
  AdwStyleManager *manager = adw_style_manager_get_default ();
  GtkCssProvider *tokens = gtk_css_provider_new ();

  /* valores de reserva: o CSS do sistema, com prioridade de usuário, passa por cima */
  gtk_style_context_add_provider_for_display (gdk_display_get_default (),
                                              GTK_STYLE_PROVIDER (tokens),
                                              GTK_STYLE_PROVIDER_PRIORITY_THEME + 1);
  on_dark_changed (manager, NULL, tokens);
  g_signal_connect (manager, "notify::dark", G_CALLBACK (on_dark_changed), tokens);
  load_css ("/org/gnome/TextEditor/nv/norvald.css", GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

  /* 22/12: o CSS do sistema deixa a folha dos diálogos transparente (a regra de
   * ".background" vence a de "dialog sheet"); o teste de clique pegou. */
  {
    g_autoptr(GtkCssProvider) sheet = gtk_css_provider_new ();

    gtk_css_provider_load_from_string (sheet, "dialog sheet.background, floating-sheet > sheet.background "
                                              "{ background-color: @dialog_bg_color; }");
    gtk_style_context_add_provider_for_display (gdk_display_get_default (), GTK_STYLE_PROVIDER (sheet),
                                                GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
  }

  /* clicar num rótulo não deve selecionar o texto dele */
  g_object_set (gtk_settings_get_default (), "gtk-label-select-on-focus", FALSE, NULL);

  for (guint i = 0; i < G_N_ELEMENTS (keys); i++)
    gtk_application_set_accels_for_action (GTK_APPLICATION (app), keys[i].action, keys[i].accels);
}

/* O identificador no D-Bus precisa de pontos; a casca conhece "norvald-editor" e "norvald-notas" (24/12/2026: um
 * programa só, mas no dock cada janela tem o ícone do que está mostrando). */
void
nv_app_identify (EditorWindow *window)
{
  GdkSurface *surface = gtk_native_get_surface (GTK_NATIVE (window));

  if (surface != NULL && GDK_IS_WAYLAND_TOPLEVEL (surface))
    gdk_wayland_toplevel_set_application_id (GDK_TOPLEVEL (surface),
                                             nv_window_is_notes_mode (window) ? "norvald-notas" : APP_ID);
}

static void
on_realize (GtkWidget *window)
{
  nv_app_identify (EDITOR_WINDOW (window));
}

void
nv_app_window_added (GtkWindow *window)
{
  if (EDITOR_IS_WINDOW (window))
    {
      /* o GTK grava o identificador dele ao criar e ao mostrar: o nosso vem depois */
      g_signal_connect_after (window, "realize", G_CALLBACK (on_realize), NULL);
      g_signal_connect_after (window, "map", G_CALLBACK (on_realize), NULL);
    }
}

static EditorWindow *
notes_window (EditorApplication *app)
{
  for (const GList *l = gtk_application_get_windows (GTK_APPLICATION (app)); l; l = l->next)
    {
      if (EDITOR_IS_WINDOW (l->data) && nv_window_is_notes_mode (l->data))
        return l->data;
    }

  return NULL;
}

static void
show_notes (EditorApplication *app)
{
  EditorWindow *window = notes_window (app);

  if (window == NULL)
    {
      window = editor_application_get_current_window (app);
      if (window == NULL)
        window = editor_session_create_window (editor_application_get_session (app));
      nv_window_set_notes_mode (window, TRUE);
    }

  gtk_window_present (GTK_WINDOW (window));
}

/* Janela restaurada só com notas volta com os cadernos. */
static void
restore_notes_mode (EditorApplication *app)
{
  for (const GList *l = gtk_application_get_windows (GTK_APPLICATION (app)); l; l = l->next)
    {
      EditorWindow *window = l->data;
      guint n, notes = 0;

      if (!EDITOR_IS_WINDOW (window))
        continue;

      n = editor_window_get_n_pages (window);
      for (guint i = 0; i < n; i++)
        {
          EditorDocument *document = editor_page_get_document (editor_window_get_nth_page (window, i));
          GFile *file = editor_document_get_file (document);

          notes += file != NULL && nv_settings_is_note (file);
        }

      if (n > 0 && notes == n)
        nv_window_set_notes_mode (window, TRUE);
    }
}

void
nv_app_restored (EditorApplication *app)
{
  restore_notes_mode (app);

  if (g_object_get_data (G_OBJECT (app), "nv-want-notes"))
    {
      g_object_set_data (G_OBJECT (app), "nv-want-notes", NULL);
      show_notes (app);
    }
}

gboolean
nv_app_command_line (EditorApplication       *app,
                     GApplicationCommandLine *command_line,
                     guint                    n_files)
{
  GVariantDict *options = g_application_command_line_get_options_dict (command_line);
  EditorSession *session = editor_application_get_session (app);

  if (n_files > 0)
    return FALSE;

  if (!g_variant_dict_contains (options, "notas"))
    {
      /* "Editor" com só as Notas abertas ganha a sua própria janela */
      EditorWindow *current = editor_application_get_current_window (app);

      if (current != NULL && notes_window (app) == current &&
          g_application_command_line_get_is_remote (command_line))
        {
          editor_session_create_window (session);
          return TRUE;
        }
      return FALSE;
    }

  g_object_set_data (G_OBJECT (app), "nv-want-notes", GINT_TO_POINTER (1));
  if (gtk_application_get_windows (GTK_APPLICATION (app)) != NULL)
    nv_app_restored (app);
  else
    g_application_activate (G_APPLICATION (app));

  return TRUE;
}
