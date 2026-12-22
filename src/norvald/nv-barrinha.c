/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-barrinha.h"

struct _NvBarrinha
{
  GtkPopover  parent_instance;

  GtkStack   *partes;   /* botoes | nota | recado */
  GtkWidget  *grifar;
  GtkWidget  *nota;
  GtkWidget  *recado;
  guint       some;
};

G_DEFINE_FINAL_TYPE (NvBarrinha, nv_barrinha, GTK_TYPE_POPOVER)

enum { GRIFAR, ANOTAR, COPIAR, N_SIGNALS };
static guint signals[N_SIGNALS];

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
  gtk_stack_set_visible_child_name (self->partes, "nota");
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

void
nv_barrinha_esconder (NvBarrinha *self)
{
  g_clear_handle_id (&self->some, g_source_remove);
  gtk_popover_popdown (GTK_POPOVER (self));
}

void
nv_barrinha_mostrar (NvBarrinha         *self,
                     const GdkRectangle *onde,
                     gboolean            grifado)
{
  g_clear_handle_id (&self->some, g_source_remove);
  gtk_button_set_label (GTK_BUTTON (self->grifar), grifado ? "Tirar grifo" : "Grifar");
  gtk_stack_set_visible_child_name (self->partes, "botoes");
  gtk_popover_set_pointing_to (GTK_POPOVER (self), onde);
  gtk_popover_popup (GTK_POPOVER (self));
}

void
nv_barrinha_recado (NvBarrinha *self,
                    const char *texto)
{
  gtk_label_set_label (GTK_LABEL (self->recado), texto);
  gtk_stack_set_visible_child_name (self->partes, "recado");
  gtk_popover_popup (GTK_POPOVER (self));
  g_clear_handle_id (&self->some, g_source_remove);
  self->some = g_timeout_add (2200, sumir_cb, self);
}

static void
nv_barrinha_dispose (GObject *object)
{
  g_clear_handle_id (&((NvBarrinha *)object)->some, g_source_remove);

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

static GtkWidget *
botao (NvBarrinha *self,
       GtkWidget  *fila,
       const char *rotulo,
       GCallback   acao)
{
  GtkWidget *b = gtk_button_new_with_label (rotulo);

  gtk_widget_add_css_class (b, "flat");
  /* sem pegar o foco: o texto selecionado continua aceso */
  gtk_widget_set_focus_on_click (b, FALSE);
  g_signal_connect_swapped (b, "clicked", acao, self);
  gtk_box_append (GTK_BOX (fila), b);

  return b;
}

static void
nv_barrinha_init (NvBarrinha *self)
{
  GtkWidget *fila = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 2);
  GtkEventController *teclas = gtk_event_controller_key_new ();

  self->partes = GTK_STACK (gtk_stack_new ());
  gtk_stack_set_hhomogeneous (self->partes, FALSE);

  self->grifar = botao (self, fila, "Grifar", G_CALLBACK (on_grifar));
  botao (self, fila, "Anotar", G_CALLBACK (on_anotar));
  botao (self, fila, "Copiar", G_CALLBACK (on_copiar));
  botao (self, fila, "Copiar citação", G_CALLBACK (on_citar));
  gtk_stack_add_named (self->partes, fila, "botoes");

  self->nota = gtk_entry_new ();
  gtk_entry_set_placeholder_text (GTK_ENTRY (self->nota), "Escreva a nota e aperte Enter");
  gtk_editable_set_width_chars (GTK_EDITABLE (self->nota), 36);
  g_signal_connect_swapped (self->nota, "activate", G_CALLBACK (on_nota), self);
  gtk_stack_add_named (self->partes, self->nota, "nota");

  self->recado = gtk_label_new (NULL);
  gtk_stack_add_named (self->partes, self->recado, "recado");

  gtk_popover_set_child (GTK_POPOVER (self), GTK_WIDGET (self->partes));
  gtk_popover_set_autohide (GTK_POPOVER (self), FALSE);
  gtk_popover_set_has_arrow (GTK_POPOVER (self), FALSE);
  gtk_popover_set_position (GTK_POPOVER (self), GTK_POS_TOP);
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
