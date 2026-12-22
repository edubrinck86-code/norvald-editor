/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include <nv_md.h>

#include "nv-complete.h"
#include "nv-logic.h"
#include "nv-notes.h"
#include "nv-settings.h"

#define MAX_ITEMS 8

typedef struct
{
  GtkTextView    *view;
  EditorDocument *document;
  GtkWidget      *popover;
  GtkListBox     *list;
  NvNotes        *notes;
  guint           typed : 1;
} Complete;

static void
complete_free (gpointer data)
{
  Complete *self = data;

  nv_notes_free (self->notes);
  g_free (self);
}

static void
hide (Complete *self)
{
  if (self->popover != NULL)
    gtk_popover_popdown (GTK_POPOVER (self->popover));
  g_clear_pointer (&self->notes, nv_notes_free);
}

static gboolean
is_open (Complete *self)
{
  return self->popover != NULL && gtk_widget_get_visible (self->popover);
}

/* Começo do texto digitado depois de "[[", e o que há antes do cursor na linha. */
static char *
partial_at_cursor (Complete    *self,
                   GtkTextIter *cursor)
{
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (self->view);
  g_autofree char *line = NULL;
  GtkTextIter begin;

  gtk_text_buffer_get_iter_at_mark (buffer, cursor, gtk_text_buffer_get_insert (buffer));
  begin = *cursor;
  gtk_text_iter_set_line_offset (&begin, 0);
  line = gtk_text_buffer_get_text (buffer, &begin, cursor, TRUE);

  return nv_wiki_partial (line);
}

static void
insert_choice (Complete   *self,
               const char *choice)
{
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (self->view);
  g_autofree char *partial = NULL;
  g_autofree char *after = NULL;
  GtkTextIter cursor, begin, end;

  if (!(partial = partial_at_cursor (self, &cursor)))
    return;

  begin = cursor;
  gtk_text_iter_backward_chars (&begin, g_utf8_strlen (partial, -1));
  end = cursor;
  gtk_text_iter_forward_chars (&end, 2);
  after = gtk_text_buffer_get_text (buffer, &cursor, &end, TRUE);

  gtk_text_buffer_begin_user_action (buffer);
  gtk_text_buffer_delete (buffer, &begin, &cursor);
  gtk_text_buffer_insert (buffer, &begin, choice, -1);
  if (!g_str_equal (after, "]]"))
    gtk_text_buffer_insert (buffer, &begin, "]]", -1);
  else
    gtk_text_iter_forward_chars (&begin, 2);
  gtk_text_buffer_place_cursor (buffer, &begin);
  gtk_text_buffer_end_user_action (buffer);

  hide (self);
}

static void
add_item (Complete   *self,
          const char *shown,
          const char *value)
{
  GtkWidget *label = gtk_label_new (shown);
  GtkWidget *row = gtk_list_box_row_new ();

  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_label_set_max_width_chars (GTK_LABEL (label), 40);
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), label);
  g_object_set_data_full (G_OBJECT (row), "nv-value", g_strdup (value), g_free);
  gtk_list_box_append (self->list, row);
}

static void
fill (Complete   *self,
      const char *partial)
{
  const char *hash = strchr (partial, '#');
  g_autofree char *name = hash ? g_strndup (partial, hash - partial) : g_strdup (partial);
  g_autofree char *folded = nv_fold (hash ? hash + 1 : name);
  GFile *file = editor_document_get_file (self->document);
  g_autofree char *current = file ? g_file_get_path (file) : NULL;
  g_autofree char *dir = current ? g_path_get_dirname (current) : NULL;
  GtkWidget *child;
  guint n = 0;

  while ((child = gtk_widget_get_first_child (GTK_WIDGET (self->list))))
    gtk_list_box_remove (self->list, child);

  if (self->notes == NULL)
    self->notes = nv_notes_scan (nv_settings_notes_dir ());

  if (hash != NULL)
    {
      const NvNote *note = nv_notes_resolve (self->notes, name, dir);

      if (note != NULL)
        {
          nv_md_doc *doc = nv_md_parse (note->content, strlen (note->content));

          for (size_t i = 0; i < nv_md_n_headings (doc) && n < MAX_ITEMS; i++)
            {
              g_autofree char *heading = NULL;
              g_autofree char *value = NULL;
              nv_md_heading h;

              nv_md_get_heading (doc, i, &h);
              heading = nv_fold (h.text);
              if (strstr (heading, folded) == NULL)
                continue;

              value = g_strdup_printf ("%s#%s", note->name, h.text);
              add_item (self, h.text, value);
              n++;
            }
          nv_md_free (doc);
        }
    }
  else
    {
      gboolean exact = FALSE;

      for (guint i = 0; i < self->notes->notes->len && n < MAX_ITEMS; i++)
        {
          const NvNote *note = g_ptr_array_index (self->notes->notes, i);
          g_autofree char *candidate = nv_fold (note->name);

          if (strstr (candidate, folded) == NULL || g_strcmp0 (note->path, current) == 0)
            continue;

          exact |= g_str_equal (candidate, folded);
          add_item (self, note->name, note->name);
          n++;
        }

      if (!exact && name[0])
        {
          g_autofree char *shown = g_strdup_printf ("Criar “%s”", name);

          add_item (self, shown, name);
          n++;
        }
    }

  if (n == 0)
    gtk_popover_popdown (GTK_POPOVER (self->popover));
  else
    {
      /* abre já com os itens: a altura sai certa */
      gtk_popover_popup (GTK_POPOVER (self->popover));
      gtk_list_box_select_row (self->list, gtk_list_box_get_row_at_index (self->list, 0));
    }
}

static void
on_row_activated (GtkListBox    *list,
                  GtkListBoxRow *row,
                  Complete      *self)
{
  insert_choice (self, g_object_get_data (G_OBJECT (row), "nv-value"));
  gtk_widget_grab_focus (GTK_WIDGET (self->view));
}

static void
ensure_popover (Complete *self)
{
  if (self->popover != NULL)
    return;

  self->popover = gtk_popover_new ();
  self->list = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_widget_set_size_request (GTK_WIDGET (self->list), 260, -1);
  {
    /* uma caixa com fundo cheio: o texto de baixo não atravessa a lista */
    GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

    gtk_widget_add_css_class (box, "nv-completar");
    gtk_box_append (GTK_BOX (box), GTK_WIDGET (self->list));
    gtk_popover_set_child (GTK_POPOVER (self->popover), box);
  }
  gtk_popover_set_autohide (GTK_POPOVER (self->popover), FALSE);
  gtk_popover_set_position (GTK_POPOVER (self->popover), GTK_POS_BOTTOM);
  gtk_popover_set_has_arrow (GTK_POPOVER (self->popover), FALSE);
  gtk_widget_set_halign (self->popover, GTK_ALIGN_START);
  /* o foco fica no texto: continua-se digitando */
  gtk_widget_set_can_focus (self->popover, FALSE);
  gtk_widget_set_parent (self->popover, GTK_WIDGET (self->view));
  g_signal_connect (self->list, "row-activated", G_CALLBACK (on_row_activated), self);
}

static gboolean
update_idle (gpointer data)
{
  GtkTextView *view = data;
  Complete *self = g_object_get_data (G_OBJECT (view), "nv-complete");
  g_autofree char *partial = NULL;
  GtkTextIter cursor;
  GdkRectangle rect;

  if (self == NULL || !gtk_widget_get_mapped (GTK_WIDGET (view)))
    return G_SOURCE_REMOVE;

  partial = partial_at_cursor (self, &cursor);
  if (partial == NULL || !gtk_widget_has_focus (GTK_WIDGET (view)))
    {
      hide (self);
      return G_SOURCE_REMOVE;
    }

  ensure_popover (self);
  gtk_text_view_get_iter_location (view, &cursor, &rect);
  gtk_text_view_buffer_to_window_coords (view, GTK_TEXT_WINDOW_WIDGET, rect.x, rect.y, &rect.x, &rect.y);
  rect.width = 1;
  gtk_popover_set_pointing_to (GTK_POPOVER (self->popover), &rect);
  fill (self, partial);

  return G_SOURCE_REMOVE;
}

static void
on_changed (GtkTextBuffer *buffer,
            GtkTextView   *view)
{
  if (gtk_widget_has_focus (GTK_WIDGET (view)) &&
      !gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (buffer)))
    g_idle_add_full (G_PRIORITY_DEFAULT_IDLE, update_idle, g_object_ref (view), g_object_unref);
}

static gboolean
on_key (GtkEventControllerKey *controller,
        guint                  keyval,
        guint                  keycode,
        GdkModifierType        state,
        Complete              *self)
{
  GtkListBoxRow *row;
  int pos;

  if (!is_open (self) || (state & (GDK_CONTROL_MASK | GDK_ALT_MASK)))
    return FALSE;

  row = gtk_list_box_get_selected_row (self->list);
  pos = row ? gtk_list_box_row_get_index (row) : 0;

  switch (keyval)
    {
    case GDK_KEY_Escape:
      hide (self);
      return TRUE;

    case GDK_KEY_Down:
    case GDK_KEY_Up:
      {
        GtkListBoxRow *next = gtk_list_box_get_row_at_index (self->list, pos + (keyval == GDK_KEY_Down ? 1 : -1));

        if (next)
          gtk_list_box_select_row (self->list, next);
      }
      return TRUE;

    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:
    case GDK_KEY_Tab:
      if (row)
        insert_choice (self, g_object_get_data (G_OBJECT (row), "nv-value"));
      return TRUE;

    case GDK_KEY_Left:
    case GDK_KEY_Right:
    case GDK_KEY_Home:
    case GDK_KEY_End:
      hide (self);
      return FALSE;

    default:
      return FALSE;
    }
}

static void
on_view_destroy (GtkWidget *view,
                 Complete  *self)
{
  if (self->popover != NULL)
    gtk_widget_unparent (self->popover);
  self->popover = NULL;
}

void
nv_complete_attach (GtkTextView    *view,
                    EditorDocument *document)
{
  Complete *self = g_new0 (Complete, 1);
  GtkEventController *keys = gtk_event_controller_key_new ();
  GtkEventController *focus = gtk_event_controller_focus_new ();

  self->view = view;
  self->document = document;
  g_object_set_data_full (G_OBJECT (view), "nv-complete", self, complete_free);

  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect (keys, "key-pressed", G_CALLBACK (on_key), self);
  gtk_widget_add_controller (GTK_WIDGET (view), keys);
  g_signal_connect_swapped (focus, "leave", G_CALLBACK (hide), self);
  gtk_widget_add_controller (GTK_WIDGET (view), focus);

  g_signal_connect_object (document, "changed", G_CALLBACK (on_changed), view, 0);
  g_signal_connect (view, "destroy", G_CALLBACK (on_view_destroy), self);
}
