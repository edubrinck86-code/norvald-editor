/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include <adwaita.h>

#include "editor-document.h"
#include "editor-page-private.h"
#include "editor-session.h"

#include "nv-autosave.h"
#include "nv-group.h"
#include "nv-index.h"
#include "nv-logic.h"
#include "nv-settings.h"
#include "nv-sidebar.h"
#include "nv-trash.h"
#include "nv-window.h"

/* Seleções que não são caderno. */
#define ALL    "\001todas"
#define RECENT "\001recentes"
#define AI     "\001ia"
#define TRASH  "\001lixeira"
#define N_RECENT 12

typedef struct
{
  EditorWindow    *window;
  AdwToastOverlay *toasts;
  GtkListBox      *notebooks;
  GtkListBox      *notes;
  GtkSearchEntry  *search;
  GtkLabel        *heading;
  GtkWidget       *empty_trash;
  GtkWidget       *tags;       /* etiquetas */
  GtkWidget       *tags_title;
  char            *tag;        /* filtro por etiqueta, ou NULL */
  char            *selected;
  char            *current;
  guint            filling : 1;
} Sidebar;


static void fill_notes (Sidebar *self);
static void fill_all (Sidebar *self);

static Sidebar *
get_data (GtkWidget *sidebar)
{
  return g_object_get_data (G_OBJECT (sidebar), "nv-sidebar");
}

static void
sidebar_free (gpointer data)
{
  Sidebar *self = data;

  g_free (self->selected);
  g_free (self->current);
  g_free (self->tag);
  g_free (self);
}

static void
toast (Sidebar    *self,
       const char *message)
{
  adw_toast_overlay_add_toast (self->toasts, adw_toast_new (message));
}

/* ---- lista ---- */

static char *
when (gint64 mtime)
{
  g_autoptr(GDateTime) then = g_date_time_new_from_unix_local (mtime);
  g_autoptr(GDateTime) now = g_date_time_new_now_local ();

  if (then == NULL)
    return g_strdup ("");
  if (g_date_time_get_year (then) == g_date_time_get_year (now) &&
      g_date_time_get_day_of_year (then) == g_date_time_get_day_of_year (now))
    return g_date_time_format (then, "%H:%M");
  return g_date_time_format (then, "%d/%m/%Y");
}

static GtkWidget *
text_label (const char *text,
            const char *css,
            int         lines)
{
  GtkWidget *label = gtk_label_new (text);

  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_label_set_max_width_chars (GTK_LABEL (label), 26);
  if (lines > 1)
    {
      gtk_label_set_wrap (GTK_LABEL (label), TRUE);
      gtk_label_set_wrap_mode (GTK_LABEL (label), PANGO_WRAP_WORD_CHAR);
      gtk_label_set_lines (GTK_LABEL (label), lines);
    }
  gtk_widget_add_css_class (label, css);

  return label;
}

/* ---- ações sobre uma nota ---- */

static EditorPage *
open_page (const char *path)
{
  g_autoptr(GFile) file = g_file_new_for_path (path);

  return editor_session_find_page_by_file (EDITOR_SESSION_DEFAULT, file);
}

/* Mexer no arquivo exige a aba fechada e gravada. */
static gboolean
release_page (Sidebar    *self,
              const char *path,
              gboolean   *was_open)
{
  EditorPage *page = open_page (path);

  *was_open = page != NULL;
  if (page == NULL)
    return TRUE;

  if (nv_autosave_flush (editor_page_get_document (page)) ||
      editor_document_get_busy (editor_page_get_document (page)) ||
      editor_page_get_is_modified (page))
    {
      toast (self, "A nota ainda está sendo salva; tente de novo");
      return FALSE;
    }

  editor_session_remove_page (EDITOR_SESSION_DEFAULT, page);

  return TRUE;
}

/* ---- ligações que seguem o novo nome ---- */

typedef struct
{
  char *path;
  char *before;
  char *after;
} Link;

static void on_undo_links (AdwToast  *t,
                           Sidebar   *self);

static void
link_free (gpointer data)
{
  Link *link = data;

  g_free (link->path);
  g_free (link->before);
  g_free (link->after);
  g_free (link);
}

/* O que mudaria em cada nota se `old_path` passasse a se chamar `title`. */
static GPtrArray *
plan_relink (const char *old_path,
             const char *new_path)
{
  const NvNotes *notes = nv_index_notes (nv_index_get ());
  GPtrArray *plan = g_ptr_array_new_with_free_func (link_free);
  g_autofree char *name = g_path_get_basename (new_path);
  char *dot = strrchr (name, '.');

  if (dot != NULL)
    *dot = 0;

  for (guint i = 0; i < notes->notes->len; i++)
    {
      const NvNote *note = g_ptr_array_index (notes->notes, i);
      const char *path = g_str_equal (note->path, old_path) ? new_path : note->path;
      g_autofree char *dir = g_path_get_dirname (note->path);
      g_autofree char *before = NULL;
      char *after;
      Link *link;

      /* o arquivo inteiro: o índice corta notas grandes */
      if (!g_file_get_contents (path, &before, NULL, NULL) || !g_utf8_validate (before, -1, NULL) ||
          !(after = nv_notes_relink (notes, before, dir, old_path, name)))
        continue;

      link = g_new0 (Link, 1);
      link->path = g_strdup (path);
      link->before = g_steal_pointer (&before);
      link->after = after;
      g_ptr_array_add (plan, link);
    }

  return plan;
}

/* Grava só se a nota ainda está como era e não há edição aberta por salvar. */
static gboolean
swap_contents (const char *path,
               const char *from,
               const char *to)
{
  EditorPage *page = open_page (path);
  g_autofree char *now = NULL;

  if (page != NULL &&
      (nv_autosave_flush (editor_page_get_document (page)) ||
       editor_document_get_busy (editor_page_get_document (page)) ||
       editor_page_get_is_modified (page)))
    return FALSE;

  return g_file_get_contents (path, &now, NULL, NULL) && g_str_equal (now, from) &&
         g_file_set_contents (path, to, -1, NULL);
}

static void
apply_plan (Sidebar   *self,
            GPtrArray *plan,
            gboolean   undo)
{
  guint done = 0;
  g_autofree char *message = NULL;
  AdwToast *t;

  for (guint i = 0; i < plan->len; i++)
    {
      const Link *link = g_ptr_array_index (plan, i);

      done += swap_contents (link->path, undo ? link->after : link->before, undo ? link->before : link->after);
    }

  nv_index_refresh (nv_index_get ());

  if (done < plan->len)
    message = g_strdup_printf ("%u de %u notas: as outras mudaram nesse meio-tempo", done, plan->len);
  else if (undo)
    message = g_strdup ("Ligações como antes");
  else
    message = g_strdup_printf (done == 1 ? "Ligações atualizadas em %u nota" : "Ligações atualizadas em %u notas", done);

  t = adw_toast_new (message);
  if (!undo && done > 0)
    {
      adw_toast_set_button_label (t, "Desfazer");
      adw_toast_set_timeout (t, 8);
      g_object_set_data_full (G_OBJECT (t), "nv-plan", g_ptr_array_ref (plan), (GDestroyNotify)g_ptr_array_unref);
      g_signal_connect (t, "button-clicked", G_CALLBACK (on_undo_links), self);
    }
  adw_toast_overlay_add_toast (self->toasts, t);
}

static void
on_undo_links (AdwToast *t,
               Sidebar  *self)
{
  apply_plan (self, g_object_get_data (G_OBJECT (t), "nv-plan"), TRUE);
}

static void
on_relink_response (AdwAlertDialog *dialog,
                    const char     *response,
                    Sidebar        *self)
{
  if (g_str_equal (response, "ok"))
    apply_plan (self, g_object_get_data (G_OBJECT (dialog), "nv-plan"), FALSE);
}

static void
ask_relink (Sidebar   *self,
            GPtrArray *plan)
{
  g_autofree char *body = g_strdup_printf (plan->len == 1 ? "%u nota aponta para o nome antigo."
                                                          : "%u notas apontam para o nome antigo.",
                                           plan->len);
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new ("Atualizar as ligações?", body));

  adw_alert_dialog_add_responses (dialog, "cancel", "Deixar como está", "ok", "Atualizar", NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  g_object_set_data_full (G_OBJECT (dialog), "nv-plan", g_ptr_array_ref (plan), (GDestroyNotify)g_ptr_array_unref);
  g_signal_connect (dialog, "response", G_CALLBACK (on_relink_response), self);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (self->window));
}

static void
on_name_response (AdwAlertDialog *dialog,
                  const char     *response,
                  Sidebar        *self)
{
  GtkEditable *entry = g_object_get_data (G_OBJECT (dialog), "nv-entry");
  const char *path = g_object_get_data (G_OBJECT (dialog), "nv-path");
  const char *title = gtk_editable_get_text (entry);
  g_autoptr(GError) error = NULL;
  g_autofree char *result = NULL;
  g_autoptr(GPtrArray) plan = NULL;
  gboolean was_open = FALSE;

  if (!g_str_equal (response, "ok") || title[0] == 0)
    return;

  if (path == NULL)
    result = nv_notes_create_notebook (nv_settings_notes_dir (), title, &error);
  else if (release_page (self, path, &was_open))
    result = nv_notes_rename (path, title, &error);

  if (error != NULL)
    toast (self, error->message);

  /* antes de reler o índice: é ele que sabe para onde cada [[ ]] apontava */
  if (path != NULL && result != NULL)
    plan = plan_relink (path, result);

  nv_index_refresh (nv_index_get ());
  if (was_open)
    nv_window_open_note (self->window, result ? result : path, NULL);
  if (plan != NULL && plan->len > 0)
    ask_relink (self, plan);
}

static void
ask_name (Sidebar    *self,
          const char *heading,
          const char *initial,
          const char *path)
{
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (heading, NULL));
  GtkWidget *entry = gtk_entry_new ();

  gtk_editable_set_text (GTK_EDITABLE (entry), initial);
  gtk_entry_set_activates_default (GTK_ENTRY (entry), TRUE);
  adw_alert_dialog_set_extra_child (dialog, entry);
  adw_alert_dialog_add_responses (dialog, "cancel", "Cancelar", "ok", "Confirmar", NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  g_object_set_data (G_OBJECT (dialog), "nv-entry", entry);
  g_object_set_data_full (G_OBJECT (dialog), "nv-path", g_strdup (path), g_free);
  g_signal_connect (dialog, "response", G_CALLBACK (on_name_response), self);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (self->window));
  gtk_widget_grab_focus (entry);
}

static void
on_move_response (AdwAlertDialog *dialog,
                  const char     *response,
                  Sidebar        *self)
{
  GtkDropDown *drop = g_object_get_data (G_OBJECT (dialog), "nv-drop");
  const char *path = g_object_get_data (G_OBJECT (dialog), "nv-path");
  GtkStringList *model = GTK_STRING_LIST (gtk_drop_down_get_model (drop));
  guint selected = gtk_drop_down_get_selected (drop);
  g_autoptr(GError) error = NULL;
  g_autofree char *dir = NULL;
  g_autofree char *result = NULL;
  gboolean was_open = FALSE;

  if (!g_str_equal (response, "ok"))
    return;

  dir = selected == 0 ? g_strdup (nv_settings_notes_dir ())
                      : g_build_filename (nv_settings_notes_dir (),
                                          gtk_string_list_get_string (model, selected), NULL);
  if (!release_page (self, path, &was_open))
    return;

  if (!(result = nv_notes_move (path, dir, &error)))
    toast (self, error->message);

  nv_index_refresh (nv_index_get ());
  if (was_open)
    nv_window_open_note (self->window, result ? result : path, NULL);
}

static void
ask_move (Sidebar    *self,
          const char *path)
{
  const NvNotes *notes = nv_index_notes (nv_index_get ());
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new ("Mover para", NULL));
  GtkStringList *model = gtk_string_list_new (NULL);
  GtkWidget *drop;

  gtk_string_list_append (model, "(raiz)");
  for (guint i = 0; i < notes->notebooks->len; i++)
    gtk_string_list_append (model, g_ptr_array_index (notes->notebooks, i));

  drop = gtk_drop_down_new (G_LIST_MODEL (model), NULL);
  adw_alert_dialog_set_extra_child (dialog, drop);
  adw_alert_dialog_add_responses (dialog, "cancel", "Cancelar", "ok", "Mover", NULL);
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  g_object_set_data (G_OBJECT (dialog), "nv-drop", drop);
  g_object_set_data_full (G_OBJECT (dialog), "nv-path", g_strdup (path), g_free);
  g_signal_connect (dialog, "response", G_CALLBACK (on_move_response), self);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (self->window));
}

static void
on_undo (AdwToast *t,
         Sidebar  *self)
{
  g_autoptr(GError) error = NULL;

  if (!nv_trash_undo (nv_settings_notes_dir (), g_object_get_data (G_OBJECT (t), "nv-path"), &error))
    toast (self, error->message);
  nv_index_refresh (nv_index_get ());
  fill_all (self);
}

static void
trash (Sidebar    *self,
       const char *path)
{
  g_autoptr(GError) error = NULL;
  gboolean was_open = FALSE;
  AdwToast *t;

  if (!release_page (self, path, &was_open))
    return;

  if (!nv_notes_trash (path, &error))
    {
      toast (self, error->message);
      return;
    }

  t = adw_toast_new ("Nota na Lixeira");
  adw_toast_set_button_label (t, "Desfazer");
  adw_toast_set_timeout (t, 8);
  g_object_set_data_full (G_OBJECT (t), "nv-path", g_strdup (path), g_free);
  g_signal_connect (t, "button-clicked", G_CALLBACK (on_undo), self);
  adw_toast_overlay_add_toast (self->toasts, t);
  nv_index_refresh (nv_index_get ());
}

/* ---- Lixeira ---- */

static void
on_restore (GtkButton *button,
            Sidebar   *self)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GPtrArray) items = nv_trash_list (nv_settings_notes_dir ());
  const char *file = g_object_get_data (G_OBJECT (button), "nv-file");

  for (guint i = 0; i < items->len; i++)
    {
      const NvTrashed *item = g_ptr_array_index (items, i);

      if (g_str_equal (item->file, file) && !nv_trash_restore (item, &error))
        toast (self, error->message);
    }

  nv_index_refresh (nv_index_get ());
  fill_all (self);
}

static void
on_empty_response (AdwAlertDialog *dialog,
                   const char     *response,
                   Sidebar        *self)
{
  g_autoptr(GPtrArray) items = NULL;

  if (!g_str_equal (response, "ok"))
    return;

  items = nv_trash_list (nv_settings_notes_dir ());
  for (guint i = 0; i < items->len; i++)
    {
      g_autoptr(GError) error = NULL;

      if (!nv_trash_purge (g_ptr_array_index (items, i), &error))
        toast (self, error->message);
    }
  fill_all (self);
}

static void
on_empty_trash (GtkButton *button,
                Sidebar   *self)
{
  g_autoptr(GPtrArray) items = nv_trash_list (nv_settings_notes_dir ());
  g_autofree char *body = g_strdup_printf (items->len == 1 ? "%u nota desta pasta será apagada de vez."
                                                           : "%u notas desta pasta serão apagadas de vez.",
                                           items->len);
  AdwAlertDialog *dialog;

  if (items->len == 0)
    return;

  dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new ("Esvaziar a Lixeira?", body));
  adw_alert_dialog_add_responses (dialog, "cancel", "Cancelar", "ok", "Apagar de vez", NULL);
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_DESTRUCTIVE);
  g_signal_connect (dialog, "response", G_CALLBACK (on_empty_response), self);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (self->window));
}

static void
set_pinned (Sidebar    *self,
            const char *path)
{
  g_autoptr(GError) error = NULL;
  const NvNotes *notes = nv_index_notes (nv_index_get ());
  gboolean pinned = FALSE;
  gboolean was_open = FALSE;

  for (guint i = 0; i < notes->notes->len; i++)
    {
      const NvNote *note = g_ptr_array_index (notes->notes, i);

      if (g_str_equal (note->path, path))
        pinned = note->pinned;
    }

  if (!release_page (self, path, &was_open))
    return;

  if (!nv_notes_set_pinned (path, !pinned, &error))
    toast (self, error->message);

  nv_index_refresh (nv_index_get ());
  if (was_open)
    nv_window_open_note (self->window, path, NULL);
}

static void
on_menu_item (GtkButton *button,
              Sidebar   *self)
{
  const char *what = g_object_get_data (G_OBJECT (button), "nv-what");
  g_autofree char *path = g_strdup (g_object_get_data (G_OBJECT (button), "nv-path"));
  GtkWidget *popover = gtk_widget_get_ancestor (GTK_WIDGET (button), GTK_TYPE_POPOVER);

  if (popover != NULL)
    gtk_popover_popdown (GTK_POPOVER (popover));

  if (g_str_equal (what, "pin"))
    set_pinned (self, path);
  else if (g_str_equal (what, "rename"))
    {
      g_autofree char *base = g_path_get_basename (path);
      char *dot = strrchr (base, '.');

      if (dot != NULL)
        *dot = 0;
      ask_name (self, "Renomear nota", base, path);
    }
  else if (g_str_equal (what, "move"))
    ask_move (self, path);
  else
    trash (self, path);
}

static GtkWidget *
note_menu (Sidebar    *self,
           const char *path,
           gboolean    pinned)
{
  const struct { const char *what, *label; } items[] = {
    { "pin", pinned ? "Desafixar" : "Fixar" }, { "rename", "Renomear…" }, { "move", "Mover para…" }, { "trash", "Apagar (Lixeira)" },
  };
  GtkWidget *menu = gtk_menu_button_new ();
  GtkWidget *popover = gtk_popover_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);

  for (guint i = 0; i < G_N_ELEMENTS (items); i++)
    {
      GtkWidget *button = gtk_button_new_with_label (items[i].label);

      gtk_widget_add_css_class (button, "flat");
      g_object_set_data (G_OBJECT (button), "nv-what", (gpointer)items[i].what);
      g_object_set_data_full (G_OBJECT (button), "nv-path", g_strdup (path), g_free);
      g_signal_connect (button, "clicked", G_CALLBACK (on_menu_item), self);
      gtk_box_append (GTK_BOX (box), button);
    }

  gtk_popover_set_child (GTK_POPOVER (popover), box);
  gtk_menu_button_set_popover (GTK_MENU_BUTTON (menu), popover);
  gtk_menu_button_set_icon_name (GTK_MENU_BUTTON (menu), "view-more-symbolic");
  gtk_widget_add_css_class (menu, "flat");
  gtk_widget_add_css_class (menu, "nv-mais");
  gtk_widget_set_valign (menu, GTK_ALIGN_START);
  gtk_widget_set_tooltip_text (menu, "Renomear, mover, apagar");

  return menu;
}

static void
add_note_row (Sidebar      *self,
              const NvNote *note)
{
  GtkWidget *row = gtk_list_box_row_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 4);
  GtkWidget *text = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
  g_autofree char *date = when (note->mtime);
  g_autoptr(GDateTime) then = g_date_time_new_from_unix_local (note->mtime);
  g_autoptr(GDateTime) now = g_date_time_new_now_local ();
  g_autofree char *place = note->notebook[0] ? g_strdup_printf ("%s · %s", date, note->notebook) : g_strdup (date);
  g_autofree char *foot = g_strconcat (place, note->ai ? " · escrita pela IA" : "", NULL);

  gtk_widget_set_hexpand (text, TRUE);
  gtk_box_append (GTK_BOX (text), text_label (note->name, "nv-nome", 1));
  if (note->snippet && note->snippet[0])
    gtk_box_append (GTK_BOX (text), text_label (note->snippet, "nv-resumo", 2));
  gtk_box_append (GTK_BOX (text), text_label (foot, "nv-data", 1));
  gtk_box_append (GTK_BOX (box), text);
  gtk_box_append (GTK_BOX (box), note_menu (self, note->path, note->pinned));
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), box);
  g_object_set_data_full (G_OBJECT (row), "nv-path", g_strdup (note->path), g_free);
  g_object_set_data_full (G_OBJECT (row), "nv-group", nv_date_group (then, now, note->pinned), g_free);
  gtk_list_box_append (self->notes, row);

  if (g_strcmp0 (note->path, self->current) == 0)
    gtk_list_box_select_row (self->notes, GTK_LIST_BOX_ROW (row));
}

static void
add_trash_row (Sidebar         *self,
               const NvTrashed *item)
{
  GtkWidget *row = gtk_list_box_row_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *text = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
  GtkWidget *restore = gtk_button_new_with_label ("Restaurar");
  g_autofree char *name = g_path_get_basename (item->path);
  g_autofree char *day = item->deleted && strlen (item->deleted) >= 10
    ? g_strdup_printf ("apagada em %.2s/%.2s/%.4s", item->deleted + 8, item->deleted + 5, item->deleted)
    : g_strdup ("apagada");
  char *dot = strrchr (name, '.');

  if (dot != NULL)
    *dot = 0;

  gtk_widget_set_hexpand (text, TRUE);
  gtk_box_append (GTK_BOX (text), text_label (name, "nv-nome", 1));
  gtk_box_append (GTK_BOX (text), text_label (day, "nv-data", 1));
  gtk_widget_add_css_class (restore, "flat");
  gtk_widget_set_valign (restore, GTK_ALIGN_CENTER);
  g_object_set_data_full (G_OBJECT (restore), "nv-file", g_strdup (item->file), g_free);
  g_signal_connect (restore, "clicked", G_CALLBACK (on_restore), self);
  gtk_box_append (GTK_BOX (box), text);
  gtk_box_append (GTK_BOX (box), restore);
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), box);
  gtk_list_box_row_set_activatable (GTK_LIST_BOX_ROW (row), FALSE);
  gtk_list_box_row_set_selectable (GTK_LIST_BOX_ROW (row), FALSE);
  gtk_list_box_append (self->notes, row);
}

static gboolean
in_notebook (const NvNote *note,
             const char   *notebook)
{
  gsize len = strlen (notebook);

  return g_str_equal (note->notebook, notebook) ||
         (strncmp (note->notebook, notebook, len) == 0 && note->notebook[len] == '/');
}

static void
fill_notes (Sidebar *self)
{
  const NvNotes *notes = nv_index_notes (nv_index_get ());
  const char *query = gtk_editable_get_text (GTK_EDITABLE (self->search));
  g_autofree char *folded = nv_fold (query);
  GtkWidget *child;
  guint shown = 0;

  while ((child = gtk_widget_get_first_child (GTK_WIDGET (self->notes))) && GTK_IS_LIST_BOX_ROW (child))
    gtk_list_box_remove (self->notes, child);

  gtk_label_set_label (self->heading,
                       query[0] ? "Resultados" :
                       self->tag ? self->tag :
                       g_str_equal (self->selected, ALL) ? "Todas as notas" :
                       g_str_equal (self->selected, RECENT) ? "Recentes" :
                       g_str_equal (self->selected, AI) ? "Escritas pela IA" :
                       g_str_equal (self->selected, TRASH) ? "Lixeira" : self->selected);

  gtk_widget_set_visible (self->empty_trash, FALSE);
  if (g_str_equal (self->selected, TRASH) && !query[0] && !self->tag)
    {
      g_autoptr(GPtrArray) items = nv_trash_list (nv_settings_notes_dir ());

      gtk_widget_set_visible (self->empty_trash, items->len > 0);
      for (guint i = 0; i < items->len; i++)
        add_trash_row (self, g_ptr_array_index (items, i));
      return;
    }

  for (guint i = 0; i < notes->notes->len; i++)
    {
      const NvNote *note = g_ptr_array_index (notes->notes, i);

      if (self->tag != NULL && !nv_note_has_tag (note, self->tag))
        continue;

      if (query[0])
        {
          if (!nv_note_matches (note, folded))
            continue;
        }
      else if (g_str_equal (self->selected, RECENT))
        {
          if (shown >= N_RECENT)
            break;
        }
      else if (self->tag == NULL && g_str_equal (self->selected, AI))
        {
          if (!note->ai)
            continue;
        }
      else if (self->tag == NULL && self->selected[0] != '\001' && !in_notebook (note, self->selected))
        continue;

      add_note_row (self, note);
      shown++;
    }
}

static void
add_notebook_row (Sidebar    *self,
                  const char *id,
                  const char *label,
                  const char *icon,
                  int         depth)
{
  GtkWidget *row = gtk_list_box_row_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);

  gtk_widget_set_margin_start (box, depth * 14);
  gtk_box_append (GTK_BOX (box), gtk_image_new_from_icon_name (icon));
  gtk_box_append (GTK_BOX (box), text_label (label, "nv-caderno", 1));
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), box);
  g_object_set_data_full (G_OBJECT (row), "nv-id", g_strdup (id), g_free);
  gtk_list_box_append (self->notebooks, row);

  if (g_str_equal (id, self->selected))
    gtk_list_box_select_row (self->notebooks, GTK_LIST_BOX_ROW (row));
}

static void fill_tags (Sidebar *self);

/* Um clique filtra; outro clique tira o filtro. */
static void
on_tag_clicked (GtkButton *button,
                Sidebar   *self)
{
  const char *tag = gtk_button_get_label (button);
  gboolean same = g_strcmp0 (tag, self->tag) == 0;

  g_free (self->tag);
  self->tag = same ? NULL : g_strdup (tag);
  fill_tags (self);
  fill_notes (self);
}

static void
fill_tags (Sidebar *self)
{
  g_autoptr(GPtrArray) tags = nv_notes_tags (nv_index_notes (nv_index_get ()));
  GtkWidget *child;
  gboolean found = FALSE;

  while ((child = gtk_widget_get_first_child (self->tags)))
    gtk_flow_box_remove (GTK_FLOW_BOX (self->tags), child);

  for (guint i = 0; i < tags->len; i++)
    {
      const char *tag = g_ptr_array_index (tags, i);
      GtkWidget *chip = gtk_button_new_with_label (tag);

      gtk_widget_add_css_class (chip, "nv-ficha");
      if (g_strcmp0 (tag, self->tag) == 0)
        {
          gtk_widget_add_css_class (chip, "suggested-action");
          found = TRUE;
        }
      g_signal_connect (chip, "clicked", G_CALLBACK (on_tag_clicked), self);
      gtk_flow_box_append (GTK_FLOW_BOX (self->tags), chip);
    }

  if (!found)
    g_clear_pointer (&self->tag, g_free);
  gtk_widget_set_visible (self->tags_title, tags->len > 0);
}

static void
fill_all (Sidebar *self)
{
  const NvNotes *notes = nv_index_notes (nv_index_get ());
  GtkWidget *child;

  self->filling = TRUE;
  while ((child = gtk_widget_get_first_child (GTK_WIDGET (self->notebooks))))
    gtk_list_box_remove (self->notebooks, child);

  add_notebook_row (self, ALL, "Todas as notas", "view-grid-symbolic", 0);
  add_notebook_row (self, RECENT, "Recentes", "document-open-recent-symbolic", 0);
  for (guint i = 0; i < notes->notebooks->len; i++)
    {
      const char *notebook = g_ptr_array_index (notes->notebooks, i);
      const char *slash = strrchr (notebook, '/');
      int depth = 0;

      for (const char *p = notebook; *p; p++)
        depth += *p == '/';

      add_notebook_row (self, notebook, slash ? slash + 1 : notebook, "folder-symbolic", depth);
    }
  add_notebook_row (self, AI, "Escritas pela IA", "starred-symbolic", 0);
  add_notebook_row (self, TRASH, "Lixeira", "user-trash-symbolic", 0);
  self->filling = FALSE;

  fill_tags (self);
  fill_notes (self);
}

static void
on_notebook_selected (GtkListBox    *list,
                      GtkListBoxRow *row,
                      Sidebar       *self)
{
  if (row == NULL || self->filling)
    return;

  g_free (self->selected);
  self->selected = g_strdup (g_object_get_data (G_OBJECT (row), "nv-id"));
  gtk_editable_set_text (GTK_EDITABLE (self->search), "");
  g_clear_pointer (&self->tag, g_free);
  fill_tags (self);
  fill_notes (self);
}

static void
group_header (GtkListBoxRow *row,
              GtkListBoxRow *before,
              gpointer       data)
{
  const char *group = g_object_get_data (G_OBJECT (row), "nv-group");
  const char *previous = before ? g_object_get_data (G_OBJECT (before), "nv-group") : NULL;

  if (group == NULL || g_strcmp0 (group, previous) == 0)
    {
      gtk_list_box_row_set_header (row, NULL);
    }
  else
    {
      GtkWidget *label = gtk_label_new (group);

      gtk_label_set_xalign (GTK_LABEL (label), 0);
      gtk_widget_add_css_class (label, "nv-grupo");
      gtk_list_box_row_set_header (row, label);
    }
}

static void
on_note_activated (GtkListBox    *list,
                   GtkListBoxRow *row,
                   Sidebar       *self)
{
  g_autofree char *path = g_strdup (g_object_get_data (G_OBJECT (row), "nv-path"));

  nv_window_open_note (self->window, path, NULL);
}

static void
on_new_note (GtkButton *button,
             Sidebar   *self)
{
  g_autoptr(GError) error = NULL;
  g_autofree char *dir = NULL;
  g_autofree char *path = NULL;

  if (self->selected[0] == '\001')
    dir = g_strdup (nv_settings_notes_dir ());
  else
    dir = g_build_filename (nv_settings_notes_dir (), self->selected, NULL);

  if (!(path = nv_notes_create (dir, "Nota sem título", &error)))
    {
      toast (self, error->message);
      return;
    }

  if (g_str_equal (self->selected, TRASH))
    {
      g_free (self->selected);
      self->selected = g_strdup (ALL);
    }

  g_object_set_data (G_OBJECT (g_application_get_default ()), "nv-edit-next", GINT_TO_POINTER (1));
  gtk_editable_set_text (GTK_EDITABLE (self->search), "");
  nv_index_refresh (nv_index_get ());
  nv_window_open_note (self->window, path, NULL);
}

static void
on_new_notebook (GtkButton *button,
                 Sidebar   *self)
{
  ask_name (self, "Novo caderno", "", NULL);
}

static void
on_index_changed (NvIndex   *index,
                  GtkWidget *sidebar)
{
  fill_all (get_data (sidebar));
}

void
nv_sidebar_set_current (GtkWidget  *sidebar,
                        const char *path)
{
  Sidebar *self = get_data (sidebar);
  GtkListBoxRow *row;

  if (g_strcmp0 (path, self->current) == 0)
    return;

  g_free (self->current);
  self->current = g_strdup (path);

  gtk_list_box_unselect_all (self->notes);
  for (int i = 0; (row = gtk_list_box_get_row_at_index (self->notes, i)); i++)
    {
      if (g_strcmp0 (g_object_get_data (G_OBJECT (row), "nv-path"), path) == 0)
        gtk_list_box_select_row (self->notes, row);
    }
}

void
nv_sidebar_search (GtkWidget  *sidebar,
                   const char *query)
{
  gtk_editable_set_text (GTK_EDITABLE (get_data (sidebar)->search), query);
}

static GtkWidget *
scrolled (GtkWidget *child)
{
  GtkWidget *scroller = gtk_scrolled_window_new ();

  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), child);
  gtk_widget_set_vexpand (scroller, TRUE);

  return scroller;
}

GtkWidget *
nv_sidebar_new (EditorWindow *window)
{
  Sidebar *self = g_new0 (Sidebar, 1);
  GtkWidget *toasts = adw_toast_overlay_new ();
  GtkWidget *columns = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *left = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *right = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *top = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *label = gtk_label_new ("Cadernos");
  GtkWidget *notebooks = gtk_list_box_new ();
  GtkWidget *notes = gtk_list_box_new ();
  GtkWidget *search = gtk_search_entry_new ();
  GtkWidget *heading = gtk_label_new (NULL);
  GtkWidget *new_note = gtk_button_new_from_icon_name ("list-add-symbolic");
  GtkWidget *new_notebook = gtk_button_new_with_label ("Novo caderno");
  GtkWidget *empty = gtk_label_new ("Nada aqui ainda");
  GtkWidget *tags = gtk_flow_box_new ();
  GtkWidget *tags_title = gtk_label_new ("Etiquetas");
  GtkWidget *column = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *title = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);

  self->window = window;
  self->toasts = ADW_TOAST_OVERLAY (toasts);
  self->notebooks = GTK_LIST_BOX (notebooks);
  self->notes = GTK_LIST_BOX (notes);
  self->search = GTK_SEARCH_ENTRY (search);
  self->heading = GTK_LABEL (heading);
  self->selected = g_strdup (ALL);
  g_object_set_data_full (G_OBJECT (toasts), "nv-sidebar", self, sidebar_free);

  gtk_widget_add_css_class (left, "nv-cadernos");
  gtk_widget_set_size_request (left, 186, -1);
  gtk_widget_add_css_class (right, "nv-notas");
  gtk_widget_set_size_request (right, 270, -1);

  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_widget_add_css_class (label, "nv-rotulo");
  gtk_widget_add_css_class (notebooks, "navigation-sidebar");
  gtk_widget_add_css_class (new_notebook, "flat");
  gtk_box_append (GTK_BOX (left), label);
  self->tags = tags;
  self->tags_title = tags_title;
  gtk_flow_box_set_selection_mode (GTK_FLOW_BOX (tags), GTK_SELECTION_NONE);
  gtk_flow_box_set_max_children_per_line (GTK_FLOW_BOX (tags), 4);
  gtk_widget_set_valign (tags, GTK_ALIGN_START);
  gtk_label_set_xalign (GTK_LABEL (tags_title), 0);
  gtk_widget_add_css_class (tags_title, "nv-rotulo");
  gtk_box_append (GTK_BOX (column), notebooks);
  gtk_box_append (GTK_BOX (column), tags_title);
  gtk_box_append (GTK_BOX (column), tags);
  gtk_box_append (GTK_BOX (left), scrolled (column));
  gtk_box_append (GTK_BOX (left), new_notebook);

  gtk_search_entry_set_placeholder_text (GTK_SEARCH_ENTRY (search), "Buscar em todas");
  gtk_widget_set_hexpand (search, TRUE);
  gtk_widget_set_tooltip_text (new_note, "Nova nota");
  gtk_box_append (GTK_BOX (top), search);
  gtk_box_append (GTK_BOX (top), new_note);
  gtk_label_set_xalign (GTK_LABEL (heading), 0);
  gtk_label_set_ellipsize (GTK_LABEL (heading), PANGO_ELLIPSIZE_END);
  gtk_widget_add_css_class (heading, "nv-rotulo");
  gtk_widget_add_css_class (notes, "nv-lista");
  gtk_widget_add_css_class (empty, "nv-data");
  gtk_list_box_set_placeholder (GTK_LIST_BOX (notes), empty);
  self->empty_trash = gtk_button_new_with_label ("Esvaziar");
  gtk_widget_add_css_class (self->empty_trash, "flat");
  gtk_widget_set_visible (self->empty_trash, FALSE);
  g_signal_connect (self->empty_trash, "clicked", G_CALLBACK (on_empty_trash), self);
  gtk_widget_set_hexpand (heading, TRUE);
  gtk_box_append (GTK_BOX (title), heading);
  gtk_box_append (GTK_BOX (title), self->empty_trash);
  gtk_list_box_set_header_func (GTK_LIST_BOX (notes), group_header, NULL, NULL);
  gtk_box_append (GTK_BOX (right), top);
  gtk_box_append (GTK_BOX (right), title);
  gtk_box_append (GTK_BOX (right), scrolled (notes));

  gtk_box_append (GTK_BOX (columns), left);
  gtk_box_append (GTK_BOX (columns), right);
  adw_toast_overlay_set_child (ADW_TOAST_OVERLAY (toasts), columns);
  gtk_widget_set_visible (toasts, FALSE);

  g_signal_connect (notebooks, "row-selected", G_CALLBACK (on_notebook_selected), self);
  g_signal_connect (notes, "row-activated", G_CALLBACK (on_note_activated), self);
  g_signal_connect_swapped (search, "search-changed", G_CALLBACK (fill_notes), self);
  g_signal_connect (new_note, "clicked", G_CALLBACK (on_new_note), self);
  g_signal_connect (new_notebook, "clicked", G_CALLBACK (on_new_notebook), self);
  g_signal_connect_object (nv_index_get (), "changed", G_CALLBACK (on_index_changed), toasts, 0);

  fill_all (self);

  return toasts;
}
