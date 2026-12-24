/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-barrinha.h"
#include "nv-lugares.h"
#include "nv-traco.h"

struct _NvBarrinha
{
  GtkPopover  parent_instance;

  GtkWidget    *fila;
  GtkWidget    *grifar;       /* a amostra de cobre: o == da nota não guarda cor, então aqui é uma só */
  GtkWidget    *tirar;
  GtkWidget    *risco, *onde, *onde_rotulo;  /* "Em N lugares" */
  GtkWidget    *rolagem, *lista;
  GtkWidget    *nota;
  GtkWidget    *recado;
  guint         some, espera;
  GCancellable *pergunta;
  NvLugares    *lugares;
};

typedef enum { BOTOES, LUGARES, NOTA, RECADO } Parte;

G_DEFINE_FINAL_TYPE (NvBarrinha, nv_barrinha, GTK_TYPE_POPOVER)

enum { GRIFAR, ANOTAR, COPIAR, N_SIGNALS };
static guint signals[N_SIGNALS];

static void
mostrar (NvBarrinha *self,
         Parte       parte)
{
  g_clear_handle_id (&self->some, g_source_remove);
  gtk_widget_set_visible (self->fila, parte != RECADO);
  gtk_widget_set_visible (self->rolagem, parte == LUGARES);
  gtk_widget_set_visible (self->nota, parte == NOTA);
  gtk_widget_set_visible (self->recado, parte == RECADO);
  gtk_popover_popup (GTK_POPOVER (self));
}

static void
on_grifar (NvBarrinha *self)
{
  g_signal_emit (self, signals[GRIFAR], 0);
}

static void
on_copiar (NvBarrinha *self)
{
  g_signal_emit (self, signals[COPIAR], 0, FALSE);
}

static void
on_citar (NvBarrinha *self)
{
  g_signal_emit (self, signals[COPIAR], 0, TRUE);
}

static void
on_anotar (NvBarrinha *self)
{
  gtk_editable_set_text (GTK_EDITABLE (self->nota), "");
  mostrar (self, NOTA);
  gtk_widget_grab_focus (self->nota);
}

static void
on_nota (NvBarrinha *self)
{
  g_autofree char *nota = g_strstrip (g_strdup (gtk_editable_get_text (GTK_EDITABLE (self->nota))));

  if (nota[0] != 0)
    g_signal_emit (self, signals[ANOTAR], 0, nota);
}

static gboolean
on_key (NvBarrinha      *self,
        guint            key,
        guint            code,
        GdkModifierType  state)
{
  if (key != GDK_KEY_Escape)
    return FALSE;

  nv_barrinha_esconder (self);

  return TRUE;
}

static gboolean
sumir_cb (gpointer data)
{
  NvBarrinha *self = data;

  self->some = 0;
  gtk_popover_popdown (GTK_POPOVER (self));

  return G_SOURCE_REMOVE;
}

static void
esquecer_pergunta (NvBarrinha *self)
{
  g_clear_handle_id (&self->espera, g_source_remove);
  if (self->pergunta != NULL)
    g_cancellable_cancel (self->pergunta);
  g_clear_object (&self->pergunta);
}

void
nv_barrinha_esconder (NvBarrinha *self)
{
  g_clear_handle_id (&self->some, g_source_remove);
  esquecer_pergunta (self);
  gtk_popover_popdown (GTK_POPOVER (self));
}

/* ---- onde mais aparece ---- */
static GtkWidget *
rotulo (const char *texto,
        const char *classe)
{
  GtkWidget *w = gtk_label_new (texto);

  gtk_label_set_xalign (GTK_LABEL (w), 0);
  gtk_label_set_ellipsize (GTK_LABEL (w), PANGO_ELLIPSIZE_END);
  gtk_widget_add_css_class (w, classe);

  return w;
}

static void
abrir_lugar (GtkWidget  *botao,
             NvBarrinha *self)
{
  nv_lugar_abrir (g_object_get_data (G_OBJECT (botao), "nv-lugar"));
  nv_barrinha_esconder (self);
}

static void
montar_lista (NvBarrinha *self)
{
  GtkBox *lista = GTK_BOX (self->lista);
  const char *grupo = NULL;
  GtkWidget *velho;

  while ((velho = gtk_widget_get_first_child (self->lista)) != NULL)
    gtk_box_remove (lista, velho);

  for (guint i = 0; i < self->lugares->lugares->len; i++)
    {
      NvLugar *l = g_ptr_array_index (self->lugares->lugares, i);
      GtkWidget *b = gtk_button_new ();
      GtkWidget *linha = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
      GtkWidget *nome = rotulo (l->nome, "nv-nome");
      GtkWidget *detalhe = rotulo (l->detalhe, "nv-detalhe");

      if (grupo == NULL || !g_str_equal (grupo, l->dado))
        gtk_box_append (lista, rotulo (l->dado, "nv-dado"));
      grupo = l->dado;

      gtk_label_set_ellipsize (GTK_LABEL (detalhe), PANGO_ELLIPSIZE_NONE);
      gtk_label_set_max_width_chars (GTK_LABEL (nome), 30);
      gtk_widget_set_hexpand (nome, TRUE);
      gtk_widget_set_tooltip_text (nome, l->nome);
      gtk_box_append (GTK_BOX (linha), nome);
      gtk_box_append (GTK_BOX (linha), detalhe);
      gtk_button_set_child (GTK_BUTTON (b), linha);
      gtk_widget_add_css_class (b, "flat");
      gtk_widget_set_focus_on_click (b, FALSE);
      gtk_widget_set_sensitive (b, l->caminho != NULL || l->grifo != NULL);
      g_object_set_data (G_OBJECT (b), "nv-lugar", l);
      g_signal_connect (b, "clicked", G_CALLBACK (abrir_lugar), self);
      gtk_box_append (lista, b);
    }

  for (guint i = 0; i < self->lugares->sozinhos->len; i++)
    {
      gtk_box_append (lista, rotulo (g_ptr_array_index (self->lugares->sozinhos, i), "nv-dado"));
      gtk_box_append (lista, rotulo ("Só aparece aqui", "nv-detalhe"));
    }

  for (guint i = 0; i < self->lugares->fora->len; i++)
    {
      g_autofree char *s = g_strdup_printf ("Não deu para procurar em %s", (char *)g_ptr_array_index (self->lugares->fora, i));

      gtk_box_append (lista, rotulo (s, "nv-detalhe"));
    }
}

static void
por_onde (NvBarrinha *self,
          const char *texto,
          gboolean    clicavel)
{
  gtk_widget_set_visible (self->risco, texto != NULL);
  gtk_widget_set_visible (self->onde, texto != NULL);
  gtk_label_set_label (GTK_LABEL (self->onde_rotulo), texto != NULL ? texto : "");
  gtk_widget_set_sensitive (self->onde, clicavel);
}

static void
respondeu_cb (GObject      *source,
              GAsyncResult *result,
              gpointer      data)
{
  g_autoptr(GError) error = NULL;
  NvLugares *l = nv_lugares_resposta (result, &error);
  NvBarrinha *self = data;

  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return; /* a barrinha já fechou, e pode nem existir mais */

  esquecer_pergunta (self);
  if (l != NULL && (l->lugares->len > 0 || l->sozinhos->len > 0))
    {
      g_autofree char *s = g_strdup_printf ("Em %u lugar%s", l->lugares->len, l->lugares->len > 1 ? "es" : "");

      /* a lista velha aponta para os lugares velhos: troca os dois juntos */
      g_clear_pointer (&self->lugares, nv_lugares_liberar);
      self->lugares = l;
      montar_lista (self);
      por_onde (self, l->lugares->len > 0 ? s : "Só aparece aqui", TRUE);
    }
  else
    {
      g_clear_pointer (&l, nv_lugares_liberar);
      por_onde (self, NULL, FALSE);
    }

  /* quem já está escrevendo a nota não perde o lugar */
  if (!gtk_widget_get_visible (self->nota) || !gtk_widget_get_visible (GTK_WIDGET (self)))
    mostrar (self, BOTOES);
}

static gboolean
demorou_cb (gpointer data)
{
  NvBarrinha *self = data;

  self->espera = 0;
  mostrar (self, BOTOES);

  return G_SOURCE_REMOVE;
}

static void
on_onde (NvBarrinha *self)
{
  mostrar (self, gtk_widget_get_visible (self->rolagem) ? BOTOES : LUGARES);
}

/* A barrinha sobe já com a resposta quando ela é rápida; se passar de um piscar, sobe com "Procurando…". */
void
nv_barrinha_mostrar (NvBarrinha         *self,
                     const GdkRectangle *onde,
                     gboolean            grifado,
                     const char         *trecho,
                     const char         *aqui)
{
  esquecer_pergunta (self);
  gtk_widget_set_visible (self->grifar, !grifado);
  gtk_widget_set_visible (self->tirar, grifado);
  gtk_popover_set_pointing_to (GTK_POPOVER (self), onde);

  if (trecho == NULL || trecho[0] == 0)
    {
      por_onde (self, NULL, FALSE);
      mostrar (self, BOTOES);
    }
  else if (g_utf8_strlen (trecho, -1) > NV_LUGARES_LIMITE)
    {
      por_onde (self, "Trecho longo demais", FALSE);
      mostrar (self, BOTOES);
    }
  else
    {
      por_onde (self, "Procurando…", FALSE);
      self->pergunta = g_cancellable_new ();
      self->espera = g_timeout_add (120, demorou_cb, self);
      nv_lugares_pedir (trecho, aqui, 0, self->pergunta, respondeu_cb, self);
    }
}

void
nv_barrinha_recado (NvBarrinha *self,
                    const char *texto)
{
  gtk_label_set_label (GTK_LABEL (self->recado), texto);
  mostrar (self, RECADO);
  self->some = g_timeout_add (2200, sumir_cb, self);
}

static void
nv_barrinha_dispose (GObject *object)
{
  NvBarrinha *self = NV_BARRINHA (object);

  g_clear_handle_id (&self->some, g_source_remove);
  esquecer_pergunta (self);
  g_clear_pointer (&self->lugares, nv_lugares_liberar);

  G_OBJECT_CLASS (nv_barrinha_parent_class)->dispose (object);
}

static void
nv_barrinha_class_init (NvBarrinhaClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = nv_barrinha_dispose;

  signals[GRIFAR] = g_signal_new ("grifar", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                  0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[ANOTAR] = g_signal_new ("anotar", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                  0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
  signals[COPIAR] = g_signal_new ("copiar", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                  0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN);
}

static void
desenhar (GtkDrawingArea *area,
          cairo_t        *cr,
          int             width,
          int             height,
          gpointer        traco)
{
  GdkRGBA cor;

  gtk_widget_get_color (GTK_WIDGET (area), &cor);
  gdk_cairo_set_source_rgba (cr, &cor);
  nv_traco_desenhar (cr, traco, MIN (width, height));
}

static GtkWidget *
icone (const char *traco)
{
  GtkWidget *w = gtk_drawing_area_new ();

  gtk_drawing_area_set_content_width (GTK_DRAWING_AREA (w), 18);
  gtk_drawing_area_set_content_height (GTK_DRAWING_AREA (w), 18);
  gtk_drawing_area_set_draw_func (GTK_DRAWING_AREA (w), desenhar, (gpointer)traco, NULL);
  gtk_widget_set_valign (w, GTK_ALIGN_CENTER);

  return w;
}

static GtkWidget *
botao (NvBarrinha *self,
       GtkWidget  *dentro,
       const char *nome,
       GCallback   acao)
{
  GtkWidget *b = gtk_button_new ();

  gtk_button_set_child (GTK_BUTTON (b), dentro);
  gtk_widget_add_css_class (b, "flat");
  /* sem pegar o foco: o texto selecionado continua aceso */
  gtk_widget_set_focus_on_click (b, FALSE);
  if (nome != NULL)
    {
      gtk_widget_set_tooltip_text (b, nome);
      gtk_accessible_update_property (GTK_ACCESSIBLE (b), GTK_ACCESSIBLE_PROPERTY_LABEL, nome, -1);
    }
  g_signal_connect_swapped (b, "clicked", acao, self);
  gtk_box_append (GTK_BOX (self->fila), b);

  return b;
}

static void
nv_barrinha_init (NvBarrinha *self)
{
  GtkWidget *tudo = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *amostra = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *onde = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkEventController *teclas = gtk_event_controller_key_new ();

  self->fila = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 2);
  gtk_widget_add_css_class (amostra, "nv-amostra");
  gtk_widget_set_halign (amostra, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (amostra, GTK_ALIGN_CENTER);
  self->grifar = botao (self, amostra, "Grifar", G_CALLBACK (on_grifar));
  self->tirar = botao (self, icone (NV_TRACO_TIRAR), "Tirar grifo", G_CALLBACK (on_grifar));
  gtk_box_append (GTK_BOX (self->fila), gtk_separator_new (GTK_ORIENTATION_VERTICAL));
  botao (self, icone (NV_TRACO_ANOTAR), "Anotar", G_CALLBACK (on_anotar));
  botao (self, icone (NV_TRACO_COPIAR), "Copiar", G_CALLBACK (on_copiar));
  botao (self, icone (NV_TRACO_CITAR), "Copiar citação", G_CALLBACK (on_citar));
  self->risco = gtk_separator_new (GTK_ORIENTATION_VERTICAL);
  gtk_box_append (GTK_BOX (self->fila), self->risco);
  self->onde_rotulo = gtk_label_new (NULL);
  gtk_box_append (GTK_BOX (onde), icone (NV_TRACO_FIOS));
  gtk_box_append (GTK_BOX (onde), self->onde_rotulo);
  self->onde = botao (self, onde, NULL, G_CALLBACK (on_onde));
  gtk_widget_add_css_class (self->onde, "nv-onde");
  gtk_box_append (GTK_BOX (tudo), self->fila);

  self->lista = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  self->rolagem = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (self->rolagem), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (self->rolagem), TRUE);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (self->rolagem), 240);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (self->rolagem), self->lista);
  gtk_widget_add_css_class (self->rolagem, "nv-baixo");
  gtk_box_append (GTK_BOX (tudo), self->rolagem);

  self->nota = gtk_entry_new ();
  gtk_entry_set_placeholder_text (GTK_ENTRY (self->nota), "Escreva a nota e aperte Enter");
  gtk_editable_set_width_chars (GTK_EDITABLE (self->nota), 30);
  g_signal_connect_swapped (self->nota, "activate", G_CALLBACK (on_nota), self);
  gtk_box_append (GTK_BOX (tudo), self->nota);

  self->recado = gtk_label_new (NULL);
  gtk_box_append (GTK_BOX (tudo), self->recado);

  gtk_popover_set_child (GTK_POPOVER (self), tudo);
  gtk_popover_set_autohide (GTK_POPOVER (self), FALSE);
  gtk_popover_set_has_arrow (GTK_POPOVER (self), FALSE);
  gtk_popover_set_position (GTK_POPOVER (self), GTK_POS_BOTTOM);
  gtk_popover_set_offset (GTK_POPOVER (self), 0, 8);
  gtk_widget_add_css_class (GTK_WIDGET (self), "nv-barrinha");

  gtk_event_controller_set_propagation_phase (teclas, GTK_PHASE_CAPTURE);
  g_signal_connect_swapped (teclas, "key-pressed", G_CALLBACK (on_key), self);
  gtk_widget_add_controller (GTK_WIDGET (self), teclas);
}

NvBarrinha *
nv_barrinha_new (GtkWidget *dono)
{
  NvBarrinha *self = g_object_new (NV_TYPE_BARRINHA, NULL);

  gtk_widget_set_parent (GTK_WIDGET (self), dono);
  g_signal_connect_swapped (dono, "destroy", G_CALLBACK (gtk_widget_unparent), self);

  return self;
}
