/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "editor-document-private.h"

#include "nv-autosave.h"
#include "nv-settings.h"

#define DELAY_MS 800

static void schedule (EditorDocument *document);

static gboolean
wants_save (EditorDocument *document)
{
  GFile *file = editor_document_get_file (document);

  return file != NULL &&
         nv_settings_is_note (file) &&
         gtk_text_buffer_get_modified (GTK_TEXT_BUFFER (document)) &&
         !gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (document)) &&
         /* mudou por fora: quem decide é a pessoa, pela barra de aviso */
         !editor_document_get_externally_modified (document) &&
         g_file_query_exists (file, NULL);
}

static void
saved_cb (GObject      *object,
          GAsyncResult *result,
          gpointer      user_data)
{
  EditorDocument *document = EDITOR_DOCUMENT (object);
  g_autoptr(GError) error = NULL;

  if (!_editor_document_save_finish (document, result, &error))
    {
      if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_BUSY))
        schedule (document);
      else
        g_warning ("Nota não salva: %s", error->message);
    }

  g_application_release (g_application_get_default ());
}

gboolean
nv_autosave_flush (EditorDocument *document)
{
  g_object_set_data (G_OBJECT (document), "nv-autosave", NULL);

  if (!wants_save (document) || editor_document_get_busy (document))
    return FALSE;

  /* o app não pode sair no meio da gravação */
  g_application_hold (g_application_get_default ());
  _editor_document_save_async (document, NULL, NULL, saved_cb, NULL);
  /* a gravação de verdade já está a caminho; rascunho agora só sobraria */
  _editor_document_skip_draft (document);

  return TRUE;
}

static gboolean
timeout_cb (gpointer data)
{
  EditorDocument *document = data;

  g_object_steal_data (G_OBJECT (document), "nv-autosave");

  if (editor_document_get_busy (document))
    schedule (document);
  else
    nv_autosave_flush (document);

  return G_SOURCE_REMOVE;
}

static void
remove_source (gpointer data)
{
  g_source_remove (GPOINTER_TO_UINT (data));
}

static void
schedule (EditorDocument *document)
{
  guint id = g_timeout_add_full (G_PRIORITY_DEFAULT, DELAY_MS, timeout_cb,
                                 g_object_ref (document), g_object_unref);

  g_object_set_data_full (G_OBJECT (document), "nv-autosave", GUINT_TO_POINTER (id), remove_source);
}

static void
on_changed (EditorDocument *document)
{
  GFile *file = editor_document_get_file (document);

  if (file != NULL && !gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (document)) &&
      nv_settings_is_note (file))
    schedule (document);
}

void
nv_autosave_attach (EditorDocument *document)
{
  if (g_object_get_data (G_OBJECT (document), "nv-autosave-attached"))
    return;

  g_object_set_data (G_OBJECT (document), "nv-autosave-attached", GINT_TO_POINTER (1));
  g_signal_connect (document, "changed", G_CALLBACK (on_changed), NULL);
  /* rascunho restaurado de uma nota: salvar quando terminar de carregar */
  g_signal_connect (document, "notify::loading", G_CALLBACK (on_changed), NULL);
}
