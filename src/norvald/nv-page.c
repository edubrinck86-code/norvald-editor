/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include <nv_md.h>
#include <nv_md_estilo.h>

#include "editor-document-private.h"
#include "editor-page-private.h"

#include "nv-autosave.h"
#include "nv-barrinha.h"
#include "nv-complete.h"
#include "nv-fidelity.h"
#include "nv-grifo.h"
#include "nv-grifo-texto.h"
#include "nv-live.h"
#include "nv-logic.h"
#include "nv-open.h"
#include "nv-page.h"
#include "nv-position.h"
#include "nv-render-view.h"
#include "nv-settings.h"
#include "nv-toolbar.h"
#include "nv-window.h"

typedef struct
{
  EditorPage   *page;  /* dono */
  GtkStack     *stack;
  NvRenderView *render;
  GtkWidget    *toolbar;
  NvBarrinha   *barrinha;
  char         *sel_texto;      /* o que está selecionado, e onde ele está no arquivo */
  guint         sel_ini, sel_fim;
  guint         sel_source;
  char         *heading;        /* [[nota#título]] esperando o texto chegar */
  guint         rerender_source;
  guint         live_source;
  guint         edit_top;       /* onde a edição estava ao ir para a leitura */
  int           cursor_line;
  guint         markdown : 1;
  guint         reading : 1;
} NvPage;

static NvPage *
get_data (EditorPage *page)
{
  return g_object_get_data (G_OBJECT (page), "nv-page");
}

static void
nv_page_free (gpointer data)
{
  NvPage *self = data;

  g_clear_handle_id (&self->rerender_source, g_source_remove);
  g_clear_handle_id (&self->live_source, g_source_remove);
  g_clear_handle_id (&self->sel_source, g_source_remove);
  g_free (self->sel_texto);
  g_free (self->heading);
  g_free (self);
}

static gboolean
document_is_markdown (EditorDocument *document)
{
  GFile *file = editor_document_get_file (document);
  g_autofree char *name = file ? g_file_get_basename (file) : NULL;

  return name != NULL && nv_is_markdown_name (name);
}

gboolean
nv_page_is_markdown (EditorPage *page)
{
  return page != NULL && get_data (page) != NULL && get_data (page)->markdown;
}

gboolean
nv_page_is_reading (EditorPage *page)
{
  return nv_page_is_markdown (page) && get_data (page)->reading;
}

char *
nv_page_get_text (EditorPage *page)
{
  return nv_buffer_text (GTK_TEXT_BUFFER (page->document));
}

const char *
nv_page_save_state (EditorPage *page)
{
  if (editor_document_get_busy (page->document))
    return "Salvando…";
  if (!gtk_text_buffer_get_modified (GTK_TEXT_BUFFER (page->document)))
    return "Salvo";
  return nv_settings_is_note (editor_document_get_file (page->document)) ? "Editando…" : "Não salvo";
}

static void
render_now (NvPage *self)
{
  g_autofree char *text = nv_page_get_text (self->page);
  GFile *file = editor_document_get_file (self->page->document);
  g_autoptr(GFile) dir = file ? g_file_get_parent (file) : NULL;

  g_clear_handle_id (&self->rerender_source, g_source_remove);
  nv_render_view_set_text (self->render, text, dir);
}

static gboolean
rerender_cb (gpointer data)
{
  NvPage *self = data;

  self->rerender_source = 0;
  render_now (self);
  if (self->heading != NULL && !gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (self->page->document)))
    {
      g_autofree char *heading = g_steal_pointer (&self->heading);

      nv_page_jump_to_heading (self->page, heading);
    }
  nv_window_page_changed (self->page);

  return G_SOURCE_REMOVE;
}

static void
queue_render (NvPage *self)
{
  if (self->rerender_source == 0)
    self->rerender_source = g_timeout_add (120, rerender_cb, self);
}

static gboolean
live_cb (gpointer data)
{
  NvPage *self = data;
  GtkTextBuffer *buffer = GTK_TEXT_BUFFER (self->page->document);
  GdkRGBA color, grifo;

  self->live_source = 0;

  if (!self->markdown || self->reading)
    return G_SOURCE_REMOVE;

  gtk_widget_get_color (GTK_WIDGET (self->page->view), &color);
  color.alpha = .38;
  gdk_rgba_parse (&grifo, NV_COR_GRIFO);
  grifo.alpha = .35;
  nv_live_apply (buffer, &color, &grifo);

  return G_SOURCE_REMOVE;
}

static void
queue_live (NvPage *self)
{
  if (self->markdown && !self->reading && self->live_source == 0 &&
      !gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (self->page->document)))
    self->live_source = g_timeout_add (90, live_cb, self);
}

static void
on_changed (NvPage *self)
{
  if (!self->markdown || gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (self->page->document)))
    return;

  if (self->reading)
    queue_render (self);
  else
    queue_live (self);

  nv_window_page_changed (self->page);
}

static void
on_cursor_moved (NvPage *self)
{
  GtkTextBuffer *buffer = GTK_TEXT_BUFFER (self->page->document);
  GtkTextIter iter;

  if (!self->reading && !gtk_text_buffer_get_has_selection (buffer))
    nv_barrinha_esconder (self->barrinha);

  gtk_text_buffer_get_iter_at_mark (buffer, &iter, gtk_text_buffer_get_insert (buffer));
  if (gtk_text_iter_get_line (&iter) != self->cursor_line)
    {
      self->cursor_line = gtk_text_iter_get_line (&iter);
      queue_live (self);
      nv_window_page_moved (self->page);
    }
}

static void
on_state_changed (NvPage *self)
{
  nv_window_page_changed (self->page);
}

static void
on_loading_changed (NvPage *self)
{
  if (gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (self->page->document)) || !self->markdown)
    return;

  if (self->reading)
    queue_render (self);
  else
    queue_live (self);
}

/* A fonte da nota é a do texto; código continua mono pela etiqueta. */
static void
apply_font (NvPage *self)
{
  g_autoptr(PangoFontDescription) wanted = NULL;
  PangoFontDescription *current = NULL;

  if (!self->markdown)
    return;

  wanted = pango_font_description_from_string (NV_MD_FONTE_TEXTO " 11.5");
  g_object_get (self->page->view, "font-desc", &current, NULL);
  if (current == NULL || !pango_font_description_equal (current, wanted))
    g_object_set (self->page->view, "font-desc", wanted, NULL);
  g_clear_pointer (&current, pango_font_description_free);
}

static void
show_mode (NvPage *self)
{
  gboolean reading = self->markdown && self->reading;

  gtk_stack_set_visible_child_name (self->stack, reading ? "read" : "edit");
  gtk_widget_set_visible (self->toolbar, self->markdown && !self->reading);
}

void
nv_page_set_reading (EditorPage *page,
                     gboolean    reading)
{
  NvPage *self = get_data (page);
  GtkTextView *view;

  if (self == NULL || !self->markdown || self->reading == (guint)!!reading)
    return;

  view = GTK_TEXT_VIEW (page->view);
  nv_barrinha_esconder (self->barrinha);

  if (reading)
    {
      /* o parágrafo que está no topo continua no topo */
      self->edit_top = nv_text_view_get_top_byte (view);
      self->reading = TRUE;
      nv_live_clear (GTK_TEXT_BUFFER (page->document));
      render_now (self);
      show_mode (self);
      nv_render_view_scroll_to_offset (self->render, self->edit_top);
      gtk_widget_child_focus (GTK_WIDGET (self->render), GTK_DIR_TAB_FORWARD);
    }
  else
    {
      guint top = nv_render_view_get_top_offset (self->render);
      GtkTextIter iter;

      self->reading = FALSE;
      show_mode (self);

      /* o cursor só muda se a pessoa rolou na leitura */
      nv_buffer_iter_at_byte (GTK_TEXT_BUFFER (page->document), top, &iter);
      if (top != self->edit_top)
        {
          GtkTextIter line = iter;
          gtk_text_buffer_place_cursor (GTK_TEXT_BUFFER (page->document), &line);
        }
      nv_text_view_scroll_to_byte (view, top);
      gtk_widget_grab_focus (GTK_WIDGET (view));
      queue_live (self);
    }

  nv_window_page_changed (page);
}

guint
nv_page_get_top (EditorPage *page)
{
  NvPage *self = get_data (page);

  if (self != NULL && self->reading)
    return nv_render_view_get_top_offset (self->render);

  return nv_text_view_get_top_byte (GTK_TEXT_VIEW (page->view));
}

void
nv_page_jump (EditorPage *page,
              guint       byte)
{
  NvPage *self = get_data (page);

  if (self == NULL || !self->markdown)
    return;

  nv_page_set_reading (page, TRUE);
  nv_render_view_scroll_to_offset (self->render, byte);
}

void
nv_page_jump_to_heading (EditorPage *page,
                         const char *heading)
{
  NvPage *self = get_data (page);
  g_autofree char *text = NULL;
  g_autofree char *wanted = NULL;
  nv_md_doc *doc;

  if (self == NULL || !self->markdown || heading == NULL || heading[0] == 0)
    return;

  text = nv_page_get_text (page);
  if (text[0] == 0 || gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (page->document)))
    {
      g_free (self->heading);
      self->heading = g_strdup (heading);
      return;
    }

  wanted = nv_fold (heading);
  doc = nv_md_parse (text, strlen (text));
  for (size_t i = 0; i < nv_md_n_headings (doc); i++)
    {
      g_autofree char *folded = NULL;
      nv_md_heading h;

      nv_md_get_heading (doc, i, &h);
      folded = nv_fold (h.text);
      if (g_str_equal (folded, wanted))
        {
          nv_page_jump (page, h.start);
          break;
        }
    }
  nv_md_free (doc);
}

static void
on_open_link (NvPage     *self,
              int         kind,
              const char *target,
              const char *anchor)
{
  GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (self->page));

  switch (kind)
    {
    case NV_MD_WIKILINK:
      nv_window_open_wiki (self->page, target, anchor);
      break;

    case NV_MD_TAG:
      {
        g_autofree char *tag = g_strconcat ("#", target, NULL);

        nv_window_search_notes (self->page, tag);
      }
      break;

    case NV_MD_LINK:
      {
        g_autofree char *scheme = g_uri_parse_scheme (target);

        if (scheme != NULL)
          nv_open_uri (GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL, target);
        else
          nv_window_open_relative (self->page, target);
      }
      break;

    default:
      break;
    }
}

/* Mudança feita na leitura, sem outras pendentes: já vai para o arquivo. */
static void
guardar (NvPage   *self,
         gboolean  was_modified)
{
  if (!was_modified && editor_document_get_file (self->page->document) != NULL)
    {
      if (!nv_autosave_flush (self->page->document))
        _editor_page_save (self->page);
    }
}

/* Marcar na leitura troca um caractere só. */
static void
on_toggle_task (NvPage *self,
                guint   mark)
{
  GtkTextBuffer *buffer = GTK_TEXT_BUFFER (self->page->document);
  gboolean was_modified = gtk_text_buffer_get_modified (buffer);
  GtkTextIter begin, end;
  gunichar c;

  if (gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (self->page->document)))
    return;

  nv_buffer_iter_at_byte (buffer, mark, &begin);
  end = begin;
  gtk_text_iter_forward_char (&end);
  c = gtk_text_iter_get_char (&begin);
  if (c != ' ' && c != 'x' && c != 'X')
    return;

  gtk_text_buffer_begin_user_action (buffer);
  gtk_text_buffer_delete (buffer, &begin, &end);
  gtk_text_buffer_insert (buffer, &begin, c == ' ' ? "x" : " ", 1);
  gtk_text_buffer_end_user_action (buffer);

  guardar (self, was_modified);
}

/* ---- a barrinha sobre o texto selecionado ---- */
static char *
trecho (NvPage *self)
{
  g_autofree char *text = NULL;

  if (self->sel_texto != NULL)
    return g_strdup (self->sel_texto);

  /* clique num grifo, sem seleção */
  text = nv_page_get_text (self->page);

  return g_strndup (text + self->sel_ini, self->sel_fim - self->sel_ini);
}

static void
mostrar_barrinha (NvPage             *self,
                  GtkWidget          *de,
                  const GdkRectangle *onde)
{
  g_autofree char *text = nv_page_get_text (self->page);
  g_autofree char *sel = NULL;
  g_autofree char *caminho = NULL;
  GFile *file = editor_document_get_file (self->page->document);
  graphene_point_t in = GRAPHENE_POINT_INIT (onde->x, onde->y), out;
  GdkRectangle aqui = *onde;

  if (!gtk_widget_compute_point (de, GTK_WIDGET (self->page), &in, &out))
    return;

  aqui.x = out.x;
  aqui.y = MAX (0, out.y);
  sel = trecho (self);
  caminho = file != NULL ? g_file_get_path (file) : NULL;
  nv_barrinha_mostrar (self->barrinha, &aqui, nv_grifo_tem (text, self->sel_ini, self->sel_fim), sel, caminho);
}

static void
on_selected (NvPage             *self,
             guint               ini,
             guint               fim,
             const char         *texto,
             const GdkRectangle *onde)
{
  if (ini == fim)
    {
      nv_barrinha_esconder (self->barrinha);
      return;
    }

  self->sel_ini = ini;
  self->sel_fim = fim;
  g_free (self->sel_texto);
  self->sel_texto = g_strdup (texto);
  mostrar_barrinha (self, GTK_WIDGET (self->render), onde);
}

static gboolean
selecao_na_edicao_cb (gpointer data)
{
  NvPage *self = data;
  GtkTextView *view = GTK_TEXT_VIEW (self->page->view);
  GtkTextBuffer *buffer = GTK_TEXT_BUFFER (self->page->document);
  GtkTextIter a, b;
  GdkRectangle p, u, onde;

  self->sel_source = 0;
  if (!self->markdown || self->reading || !gtk_text_buffer_get_selection_bounds (buffer, &a, &b))
    return G_SOURCE_REMOVE;

  self->sel_ini = nv_buffer_byte_at_iter (&a);
  self->sel_fim = nv_buffer_byte_at_iter (&b);
  g_free (self->sel_texto);
  self->sel_texto = gtk_text_buffer_get_text (buffer, &a, &b, FALSE);

  gtk_text_view_get_iter_location (view, &a, &p);
  gtk_text_view_get_iter_location (view, &b, &u);
  onde = p;
  onde.width = u.y == p.y ? MAX (1, u.x - p.x) : 1;
  gtk_text_view_buffer_to_window_coords (view, GTK_TEXT_WINDOW_WIDGET, p.x, p.y, &onde.x, &onde.y);
  mostrar_barrinha (self, GTK_WIDGET (view), &onde);

  return G_SOURCE_REMOVE;
}

/* Na edição a barrinha só sobe com o mouse: selecionar pelo teclado é parte de escrever. */
static gboolean
on_view_event (NvPage   *self,
               GdkEvent *event)
{
  GdkEventType type = gdk_event_get_event_type (event);

  if (type == GDK_BUTTON_PRESS || type == GDK_KEY_PRESS || type == GDK_SCROLL)
    nv_barrinha_esconder (self->barrinha);
  else if (type == GDK_BUTTON_RELEASE && gdk_button_event_get_button (event) == GDK_BUTTON_PRIMARY &&
           self->sel_source == 0)
    self->sel_source = g_idle_add (selecao_na_edicao_cb, self);

  return GDK_EVENT_PROPAGATE;
}

static void
escrever_grifo (NvPage     *self,
                const char *nota)
{
  GtkTextBuffer *buffer = GTK_TEXT_BUFFER (self->page->document);
  gboolean was_modified = gtk_text_buffer_get_modified (buffer);

  if (gtk_source_buffer_get_loading (GTK_SOURCE_BUFFER (self->page->document)))
    return;

  if (!gtk_text_view_get_editable (GTK_TEXT_VIEW (self->page->view)))
    {
      nv_barrinha_recado (self->barrinha, "Este arquivo é só de leitura");
      return;
    }
  if (!nv_grifo_no_texto (buffer, self->sel_ini, self->sel_fim, nota))
    {
      nv_barrinha_recado (self->barrinha, "Neste trecho não dá para grifar");
      return;
    }

  nv_barrinha_esconder (self->barrinha);
  if (self->reading)
    guardar (self, was_modified);
  else
    gtk_widget_grab_focus (GTK_WIDGET (self->page->view));
}

static void
on_grifar (NvPage *self)
{
  escrever_grifo (self, NULL);
}

static void
on_anotar (NvPage     *self,
           const char *nota)
{
  escrever_grifo (self, nota);
}

/* A citação sai pronta para colar noutra nota, com a ligação de volta. */
static void
on_copiar (NvPage   *self,
           gboolean  com_a_fonte)
{
  GFile *file = editor_document_get_file (self->page->document);
  g_autofree char *sel = trecho (self);
  g_autofree char *saida = NULL;

  if (com_a_fonte && file != NULL)
    {
      g_auto(GStrv) linhas = g_strsplit (g_strstrip (sel), "\n", -1);
      g_autofree char *corpo = g_strjoinv ("\n> ", linhas);
      g_autofree char *nome = g_file_get_basename (file);

      if (nv_settings_is_note (file))
        {
          char *ponto = strrchr (nome, '.');

          if (ponto != NULL)
            *ponto = 0;
          saida = g_strdup_printf ("> %s\n> — [[%s]]\n", corpo, nome);
        }
      else
        {
          saida = g_strdup_printf ("> %s\n> — %s\n", corpo, nome);
        }
    }
  else
    {
      saida = g_steal_pointer (&sel);
    }

  gdk_clipboard_set_text (gtk_widget_get_clipboard (GTK_WIDGET (self->page)), saida);
  nv_barrinha_recado (self->barrinha, com_a_fonte ? "Citação copiada" : "Copiado");
}

/* Desfazer também na leitura: o grifo errado sai de onde foi feito. */
static gboolean
on_render_key (NvPage          *self,
               guint            key,
               guint            code,
               GdkModifierType  state)
{
  GtkTextBuffer *buffer = GTK_TEXT_BUFFER (self->page->document);
  gboolean was_modified = gtk_text_buffer_get_modified (buffer);
  gboolean refazer = (state & GDK_SHIFT_MASK) != 0;

  if (key == GDK_KEY_Escape && gtk_widget_get_visible (GTK_WIDGET (self->barrinha)))
    {
      nv_barrinha_esconder (self->barrinha);
      return TRUE;
    }
  if (!(state & GDK_CONTROL_MASK) || gdk_keyval_to_lower (key) != GDK_KEY_z)
    return FALSE;
  if (refazer ? !gtk_text_buffer_get_can_redo (buffer) : !gtk_text_buffer_get_can_undo (buffer))
    return TRUE;

  nv_barrinha_esconder (self->barrinha);
  if (refazer)
    gtk_text_buffer_redo (buffer);
  else
    gtk_text_buffer_undo (buffer);
  guardar (self, was_modified);

  return TRUE;
}

static void
on_edit_at (NvPage     *self,
            guint       offset,
            const char *word)
{
  GtkTextBuffer *buffer = GTK_TEXT_BUFFER (self->page->document);
  GtkTextIter iter, match, limit;

  nv_page_set_reading (self->page, FALSE);

  nv_buffer_iter_at_byte (buffer, offset, &iter);
  limit = iter;
  gtk_text_iter_forward_lines (&limit, 40);
  if (word != NULL && gtk_text_iter_forward_search (&iter, word, GTK_TEXT_SEARCH_TEXT_ONLY, &match, NULL, &limit))
    iter = match;
  gtk_text_buffer_place_cursor (buffer, &iter);
  nv_text_view_scroll_to_byte (GTK_TEXT_VIEW (self->page->view), offset);
}

static void
on_moved (NvPage *self)
{
  nv_barrinha_esconder (self->barrinha);
  nv_window_page_moved (self->page);
}

/* Ctrl+clique na edição abre [[nota]] e endereços. */
static void
on_view_pressed (GtkGestureClick *gesture,
                 int              n_press,
                 double           x,
                 double           y,
                 NvPage          *self)
{
  GtkTextView *view = GTK_TEXT_VIEW (self->page->view);
  GdkModifierType state = gtk_event_controller_get_current_event_state (GTK_EVENT_CONTROLLER (gesture));
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (view);
  g_autofree char *line = NULL;
  g_autofree char *target = NULL;
  g_autofree char *anchor = NULL;
  g_autofree char *url = NULL;
  GtkTextIter iter, begin, end;
  int bx, by;
  guint column;

  if (!self->markdown || !(state & GDK_CONTROL_MASK))
    return;

  gtk_text_view_window_to_buffer_coords (view, GTK_TEXT_WINDOW_WIDGET, x, y, &bx, &by);
  gtk_text_view_get_iter_at_location (view, &iter, bx, by);
  begin = end = iter;
  gtk_text_iter_set_line_offset (&begin, 0);
  if (!gtk_text_iter_ends_line (&end))
    gtk_text_iter_forward_to_line_end (&end);
  line = gtk_text_buffer_get_text (buffer, &begin, &end, TRUE);
  column = gtk_text_iter_get_line_offset (&iter);

  if (nv_wiki_at (line, column, &target, &anchor))
    on_open_link (self, NV_MD_WIKILINK, target, anchor);
  else if ((url = nv_link_at (line, column)))
    on_open_link (self, NV_MD_LINK, url, "");
  else
    return;

  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
}

/* Busca e "ir para a linha" acontecem na edição. */
static void
on_revealed (NvPage      *self,
             GParamSpec  *pspec,
             GtkRevealer *revealer)
{
  if (gtk_revealer_get_reveal_child (revealer) && self->reading)
    {
      GtkWidget *focus = gtk_root_get_focus (gtk_widget_get_root (GTK_WIDGET (self->page)));
      g_autoptr(GtkWidget) keep = focus ? g_object_ref (focus) : NULL;

      nv_page_set_reading (self->page, FALSE);
      if (keep != NULL && gtk_widget_is_ancestor (keep, GTK_WIDGET (revealer)))
        gtk_widget_grab_focus (keep);
    }
}

static void
on_file_changed (NvPage *self)
{
  gboolean markdown = document_is_markdown (self->page->document);

  if (markdown != (gboolean)self->markdown)
    {
      self->markdown = markdown;
      self->reading = FALSE;
      if (!markdown)
        nv_live_clear (GTK_TEXT_BUFFER (self->page->document));
      apply_font (self);
      show_mode (self);
      queue_live (self);
    }

  nv_window_page_changed (self->page);
}

/* Mudou por fora e não há nada nosso por salvar: relê. */
static void
on_externally_modified (NvPage *self)
{
  if (self->markdown &&
      editor_document_get_externally_modified (self->page->document) &&
      !gtk_text_buffer_get_modified (GTK_TEXT_BUFFER (self->page->document)) &&
      nv_settings_is_note (editor_document_get_file (self->page->document)) &&
      g_file_query_exists (editor_document_get_file (self->page->document), NULL))
    _editor_page_discard_changes (self->page);
}

/* Arquivo com conteúdo abre lendo; vazio ou recém-criado abre escrevendo. */
static gboolean
starts_reading (EditorDocument *document)
{
  GFile *file = editor_document_get_file (document);
  g_autoptr(GFileInfo) info = NULL;

  if (file == NULL || g_object_get_data (G_OBJECT (g_application_get_default ()), "nv-edit-next"))
    {
      g_object_set_data (G_OBJECT (g_application_get_default ()), "nv-edit-next", NULL);
      return FALSE;
    }

  info = g_file_query_info (file, G_FILE_ATTRIBUTE_STANDARD_SIZE, G_FILE_QUERY_INFO_NONE, NULL, NULL);

  return info != NULL && g_file_info_get_size (info) > 0;
}

/* Os sinais do documento morrem com a aba: recebem o EditorPage e buscam os dados. */
static void
on_changed_trampoline (EditorDocument *document,
                       EditorPage     *page)
{
  on_changed (get_data (page));
}

static void
on_cursor_trampoline (EditorDocument *document,
                      EditorPage     *page)
{
  on_cursor_moved (get_data (page));
}

static void
on_state_trampoline (EditorDocument *document,
                     EditorPage     *page)
{
  on_state_changed (get_data (page));
}

#define NOTIFY_TRAMPOLINE(name, call)                  \
static void                                            \
name (GObject    *object,                              \
      GParamSpec *pspec,                               \
      EditorPage *page)                                \
{                                                      \
  call (get_data (page));                              \
}

NOTIFY_TRAMPOLINE (on_notify_busy_trampoline, on_state_changed)
NOTIFY_TRAMPOLINE (on_notify_loading_trampoline, on_loading_changed)
NOTIFY_TRAMPOLINE (on_notify_file_trampoline, on_file_changed)
NOTIFY_TRAMPOLINE (on_notify_external_trampoline, on_externally_modified)
NOTIFY_TRAMPOLINE (on_notify_font_trampoline, apply_font)

static void
on_revealed_trampoline (GtkRevealer *revealer,
                        GParamSpec  *pspec,
                        EditorPage  *page)
{
  on_revealed (get_data (page), pspec, revealer);
}

gboolean
nv_page_bind_newline (GBinding     *binding,
                      const GValue *from,
                      GValue       *to,
                      gpointer      document)
{
  g_value_set_boolean (to, nv_fidelity_implicit_newline (GTK_SOURCE_BUFFER (document),
                                                         editor_document_get_file (document),
                                                         g_value_get_boolean (from)));

  return TRUE;
}

void
nv_page_attach (EditorPage *page)
{
  NvPage *self = g_new0 (NvPage, 1);
  GtkWidget *overlay = GTK_WIDGET (page->overlay);
  GtkWidget *edit = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkGesture *click = gtk_gesture_click_new ();
  GtkEventController *control;

  self->page = page;
  self->cursor_line = -1;
  self->markdown = document_is_markdown (page->document);
  self->reading = self->markdown && starts_reading (page->document);
  self->stack = GTK_STACK (gtk_stack_new ());
  self->render = nv_render_view_new ();
  self->toolbar = nv_toolbar_new (GTK_TEXT_VIEW (page->view));
  /* filha da aba, não do GtkStack: ele se desfaz tirando os filhos um a um e giraria para sempre no que não é página dele */
  self->barrinha = nv_barrinha_new (GTK_WIDGET (page));

  g_object_ref (overlay);
  adw_toolbar_view_set_content (page->toolbar_view, NULL);
  gtk_box_append (GTK_BOX (edit), self->toolbar);
  gtk_box_append (GTK_BOX (edit), overlay);
  gtk_stack_add_named (self->stack, edit, "edit");
  gtk_stack_add_named (self->stack, GTK_WIDGET (self->render), "read");
  adw_toolbar_view_set_content (page->toolbar_view, GTK_WIDGET (self->stack));
  g_object_unref (overlay);

  g_object_set_data_full (G_OBJECT (page), "nv-page", self, nv_page_free);
  show_mode (self);

  g_signal_connect_swapped (self->render, "open-link", G_CALLBACK (on_open_link), self);
  g_signal_connect_swapped (self->render, "toggle-task", G_CALLBACK (on_toggle_task), self);
  g_signal_connect_swapped (self->render, "edit-at", G_CALLBACK (on_edit_at), self);
  g_signal_connect_swapped (self->render, "moved", G_CALLBACK (on_moved), self);

  g_signal_connect_swapped (self->render, "selected", G_CALLBACK (on_selected), self);
  g_signal_connect_swapped (self->barrinha, "grifar", G_CALLBACK (on_grifar), self);
  g_signal_connect_swapped (self->barrinha, "anotar", G_CALLBACK (on_anotar), self);
  g_signal_connect_swapped (self->barrinha, "copiar", G_CALLBACK (on_copiar), self);

  control = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (control, GTK_PHASE_CAPTURE);
  g_signal_connect_swapped (control, "key-pressed", G_CALLBACK (on_render_key), self);
  gtk_widget_add_controller (GTK_WIDGET (self->render), control);

  control = gtk_event_controller_legacy_new ();
  gtk_event_controller_set_propagation_phase (control, GTK_PHASE_CAPTURE);
  g_signal_connect_swapped (control, "event", G_CALLBACK (on_view_event), self);
  gtk_widget_add_controller (GTK_WIDGET (page->view), control);

  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (click), GTK_PHASE_CAPTURE);
  g_signal_connect (click, "pressed", G_CALLBACK (on_view_pressed), self);
  gtk_widget_add_controller (GTK_WIDGET (page->view), GTK_EVENT_CONTROLLER (click));

  g_signal_connect_object (page->search_revealer, "notify::reveal-child",
                           G_CALLBACK (on_revealed_trampoline), page, 0);
  g_signal_connect_object (page->goto_line_revealer, "notify::reveal-child",
                           G_CALLBACK (on_revealed_trampoline), page, 0);

  g_signal_connect_object (page->document, "changed",
                           G_CALLBACK (on_changed_trampoline), page, G_CONNECT_AFTER);
  g_signal_connect_object (page->document, "cursor-moved",
                           G_CALLBACK (on_cursor_trampoline), page, 0);
  g_signal_connect_object (page->document, "modified-changed",
                           G_CALLBACK (on_state_trampoline), page, 0);
  g_signal_connect_object (page->document, "notify::busy",
                           G_CALLBACK (on_notify_busy_trampoline), page, 0);
  g_signal_connect_object (page->document, "notify::loading",
                           G_CALLBACK (on_notify_loading_trampoline), page, 0);
  g_signal_connect_object (page->document, "notify::file",
                           G_CALLBACK (on_notify_file_trampoline), page, 0);
  g_signal_connect_object (page->document, "notify::externally-modified",
                           G_CALLBACK (on_notify_external_trampoline), page, 0);
  g_signal_connect_object (page->view, "notify::font-desc",
                           G_CALLBACK (on_notify_font_trampoline), page, 0);

  apply_font (self);
  nv_complete_attach (GTK_TEXT_VIEW (page->view), page->document);
  nv_autosave_attach (page->document);
}
