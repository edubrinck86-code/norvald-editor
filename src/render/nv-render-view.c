/* A vista de leitura: monta os blocos da árvore do nv-md e cuida da posição.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include "nv-render-private.h"

#define MAX_WIDGETS 6000

typedef struct
{
  GtkWidget  *widget;
  const char *kind;
  guint       offset;
} Anchor;

struct _NvRenderView
{
  AdwBin     parent_instance;

  GtkWidget *scroller;
  GtkWidget *column;
  GArray    *anchors;
  GFile     *base_dir;
  GtkWidget *footnotes;
  char      *text;

  guint      pending_offset;
  guint      pending_tick;
  guint      pending_frames;
  guint      n_widgets;
  guint      selecao_idle;
  double     clique_x, clique_y;
  guint      has_pending : 1;
  guint      building : 1;
};

G_DEFINE_FINAL_TYPE (NvRenderView, nv_render_view, ADW_TYPE_BIN)

enum { OPEN_LINK, TOGGLE_TASK, EDIT_AT, MOVED, SELECTED, N_SIGNALS };
static guint signals[N_SIGNALS];

static void build_block (NvRenderView *self, GtkBox *into, const nv_md_block *block, int depth);

static guint
add_anchor (NvRenderView *self,
            GtkWidget    *widget,
            const char   *kind,
            guint         offset)
{
  Anchor anchor = { widget, kind, offset };

  g_array_append_val (self->anchors, anchor);

  return self->anchors->len - 1;
}

void
nv_render_emit_link (NvRenderView *self,
                     int           kind,
                     const char   *target,
                     const char   *anchor)
{
  if (kind == NV_MD_FOOTNOTE_REF)
    {
      graphene_rect_t bounds;

      if (self->footnotes != NULL && gtk_widget_compute_bounds (self->footnotes, self->column, &bounds))
        gtk_adjustment_set_value (gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (self->scroller)),
                                  bounds.origin.y);
      return;
    }

  g_signal_emit (self, signals[OPEN_LINK], 0, kind, target, anchor);
}

static void
build_children (NvRenderView      *self,
                GtkBox            *into,
                const nv_md_block *block,
                int                depth)
{
  nv_md_block_info info;

  nv_md_block_get (block, &info);

  for (size_t i = 0; i < info.n_children && self->n_widgets < MAX_WIDGETS; i++)
    build_block (self, into, nv_md_block_child (block, i), depth + 1);
}

static void
on_task_toggled (GtkCheckButton *button,
                 NvRenderView   *self)
{
  if (!self->building)
    g_signal_emit (self, signals[TOGGLE_TASK], 0,
                   GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (button), "nv-mark")));
}

static GtkWidget *
build_list (NvRenderView           *self,
            const nv_md_block      *list,
            const nv_md_block_info *info,
            int                     depth)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, NV_MD_ESPACO_ITEM);
  int number = info->level;

  for (size_t i = 0; i < info->n_children && self->n_widgets < MAX_WIDGETS; i++, number++)
    {
      const nv_md_block *item = nv_md_block_child (list, i);
      GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
      GtkWidget *content = gtk_box_new (GTK_ORIENTATION_VERTICAL, NV_MD_ESPACO_ITEM);
      GtkWidget *mark;
      const char *kind = "item";
      nv_md_block_info item_info;

      nv_md_block_get (item, &item_info);
      self->n_widgets++;

      if (item_info.task != NV_MD_TASK_NONE)
        {
          mark = gtk_check_button_new ();
          gtk_check_button_set_active (GTK_CHECK_BUTTON (mark), item_info.task == NV_MD_TASK_DONE);
          gtk_widget_add_css_class (mark, "nv-tarefa");
          g_object_set_data (G_OBJECT (mark), "nv-mark", GUINT_TO_POINTER (item_info.task_mark));
          g_signal_connect (mark, "toggled", G_CALLBACK (on_task_toggled), self);
          kind = "tarefa";
          if (item_info.task == NV_MD_TASK_DONE)
            {
              gtk_widget_add_css_class (row, "nv-feita");
              kind = "tarefa-feita";
            }
        }
      else
        {
          g_autofree char *text = info->type == NV_MD_ORDERED_LIST
                                  ? g_strdup_printf ("%d.", number)
                                  : g_strdup ((depth / 2) % 2 ? "◦" : "•");

          mark = gtk_label_new (text);
          gtk_label_set_xalign (GTK_LABEL (mark), .3);
        }

      gtk_widget_add_css_class (mark, "nv-marcador");
      gtk_widget_set_valign (mark, GTK_ALIGN_START);
      gtk_widget_set_hexpand (content, TRUE);
      gtk_box_append (GTK_BOX (row), mark);
      gtk_box_append (GTK_BOX (row), content);
      gtk_box_append (GTK_BOX (box), row);
      add_anchor (self, row, kind, item_info.start);
      build_children (self, GTK_BOX (content), item, depth);
    }

  return box;
}

static const char *
callout_name (nv_md_callout callout)
{
  switch (callout)
    {
    case NV_MD_CALLOUT_DICA: return "dica";
    case NV_MD_CALLOUT_IMPORTANTE: return "importante";
    case NV_MD_CALLOUT_AVISO: return "aviso";
    case NV_MD_CALLOUT_PERIGO: return "perigo";
    case NV_MD_CALLOUT_NONE:
    case NV_MD_CALLOUT_NOTA:
    default: return "nota";
    }
}

static const char *
callout_icon (nv_md_callout callout)
{
  switch (callout)
    {
    case NV_MD_CALLOUT_DICA: return "💡";
    case NV_MD_CALLOUT_IMPORTANTE: return "❗";
    case NV_MD_CALLOUT_AVISO: return "⚠";
    case NV_MD_CALLOUT_PERIGO: return "⛔";
    case NV_MD_CALLOUT_NONE:
    case NV_MD_CALLOUT_NOTA:
    default: return "ℹ";
    }
}

/* Aviso e :::details: título e conteúdo, recolhível quando pedido. */
static GtkWidget *
build_titled (NvRenderView           *self,
              const nv_md_block      *block,
              const nv_md_block_info *info,
              int                     depth)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  GtkWidget *title = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *body = gtk_box_new (GTK_ORIENTATION_VERTICAL, NV_MD_ESPACO_ITEM + 2);

  if (info->type == NV_MD_CALLOUT)
    {
      g_autofree char *class_name = g_strdup_printf ("nv-aviso-%s", callout_name (info->callout));

      gtk_widget_add_css_class (box, "nv-aviso");
      gtk_widget_add_css_class (box, class_name);
      gtk_box_append (GTK_BOX (title), gtk_label_new (callout_icon (info->callout)));
    }
  else
    {
      gtk_widget_add_css_class (box, "nv-detalhe");
    }

  gtk_box_append (GTK_BOX (title), nv_render_label_new (self, block));
  gtk_widget_add_css_class (title, "nv-aviso-titulo");

  build_children (self, GTK_BOX (body), block, depth);

  if (info->folded)
    {
      GtkWidget *expander = gtk_expander_new (NULL);

      gtk_expander_set_label_widget (GTK_EXPANDER (expander), title);
      gtk_expander_set_child (GTK_EXPANDER (expander), body);
      gtk_box_append (GTK_BOX (box), expander);
    }
  else
    {
      gtk_box_append (GTK_BOX (box), title);
      gtk_box_append (GTK_BOX (box), body);
    }

  return box;
}

static void
build_block (NvRenderView      *self,
             GtkBox            *into,
             const nv_md_block *block,
             int                depth)
{
  GtkWidget *widget = NULL;
  const char *kind = NULL;
  nv_md_block_info info;
  guint index;

  nv_md_block_get (block, &info);
  self->n_widgets++;

  if (info.type == NV_MD_DOCUMENT || info.type == NV_MD_LIST_ITEM ||
      info.type == NV_MD_TABLE_ROW || info.type == NV_MD_TABLE_CELL)
    {
      build_children (self, into, block, depth);
      return;
    }

  if (info.type == NV_MD_FOOTNOTE_LIST)
    {
      widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, NV_MD_ESPACO_ITEM);
      gtk_box_append (GTK_BOX (widget), gtk_separator_new (GTK_ORIENTATION_HORIZONTAL));
      gtk_widget_add_css_class (widget, "nv-rodape");
      self->footnotes = widget;
      build_children (self, GTK_BOX (widget), block, depth);
      gtk_box_append (into, widget);
      return;
    }

  /* A âncora do bloco entra antes das de dentro, para ficarem em ordem. */
  index = add_anchor (self, NULL, "", info.start);

  switch (info.type)
    {
    case NV_MD_PARAGRAPH:
      widget = nv_render_label_new (self, block);
      kind = "paragrafo";
      break;

    case NV_MD_HEADING:
      {
        static const char *names[] = { "h1", "h2", "h3", "h4", "h5", "h6" };
        static const char *classes[] = { "nv-h1", "nv-h2", "nv-h3", "nv-h4", "nv-h5", "nv-h6" };
        int level = CLAMP (info.level, 1, 6);

        widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
        gtk_box_append (GTK_BOX (widget), nv_render_label_new (self, block));
        gtk_widget_add_css_class (widget, classes[level - 1]);
        kind = names[level - 1];
      }
      break;

    case NV_MD_QUOTE:
      widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, NV_MD_ESPACO_ITEM);
      gtk_widget_add_css_class (widget, "nv-citacao");
      build_children (self, GTK_BOX (widget), block, depth);
      kind = "citacao";
      break;

    case NV_MD_CALLOUT:
      widget = build_titled (self, block, &info, depth);
      kind = callout_name (info.callout);
      break;

    case NV_MD_DETAILS:
      widget = build_titled (self, block, &info, depth);
      kind = "detalhes";
      break;

    case NV_MD_BULLET_LIST:
    case NV_MD_ORDERED_LIST:
      widget = build_list (self, block, &info, depth);
      kind = info.type == NV_MD_ORDERED_LIST ? "lista-numerada" : "lista";
      break;

    case NV_MD_CODE_BLOCK:
      widget = nv_render_code_new (block);
      kind = g_ascii_strcasecmp (info.info, "mermaid") == 0 ? "mermaid" : "codigo";
      break;

    case NV_MD_MATH_BLOCK:
      {
        char *math = nv_md_math_to_text (info.literal);

        widget = gtk_label_new (math);
        gtk_label_set_wrap (GTK_LABEL (widget), TRUE);
        gtk_label_set_selectable (GTK_LABEL (widget), TRUE);
        gtk_widget_add_css_class (widget, "nv-formula");
        nv_md_string_free (math);
        kind = "formula";
      }
      break;

    case NV_MD_RULE:
      widget = gtk_separator_new (GTK_ORIENTATION_HORIZONTAL);
      gtk_widget_set_margin_top (widget, 4);
      gtk_widget_set_margin_bottom (widget, 4);
      kind = "linha";
      break;

    case NV_MD_TABLE:
      widget = nv_render_table_new (self, block);
      kind = "tabela";
      break;

    case NV_MD_IMAGE:
      widget = nv_render_image_new (block, self->base_dir);
      kind = "imagem";
      break;

    case NV_MD_FOOTNOTE:
      {
        g_autofree char *number = g_strdup_printf ("%s.", info.info);
        GtkWidget *label = nv_render_label_new (self, block);
        GtkWidget *mark = gtk_label_new (number);

        widget = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_set_valign (mark, GTK_ALIGN_START);
        gtk_widget_set_hexpand (label, TRUE);
        gtk_box_append (GTK_BOX (widget), mark);
        gtk_box_append (GTK_BOX (widget), label);
        kind = "rodape";
      }
      break;

    case NV_MD_DOCUMENT:
    case NV_MD_LIST_ITEM:
    case NV_MD_TABLE_ROW:
    case NV_MD_TABLE_CELL:
    case NV_MD_FOOTNOTE_LIST:
    default:
      return;
    }

  g_array_index (self->anchors, Anchor, index).widget = widget;
  g_array_index (self->anchors, Anchor, index).kind = kind;
  gtk_box_append (into, widget);
}

static gboolean
anchor_y (NvRenderView *self,
          const Anchor *anchor,
          double       *y,
          double       *height)
{
  graphene_rect_t bounds;

  if (anchor->widget == NULL ||
      !gtk_widget_get_mapped (anchor->widget) ||
      !gtk_widget_compute_bounds (anchor->widget, self->column, &bounds))
    return FALSE;

  *y = bounds.origin.y + gtk_widget_get_margin_top (self->column);
  *height = bounds.size.height;

  return TRUE;
}

guint
nv_render_view_get_top_offset (NvRenderView *self)
{
  GtkAdjustment *adj;
  double value;

  g_return_val_if_fail (NV_IS_RENDER_VIEW (self), 0);

  if (self->has_pending)
    return self->pending_offset;

  adj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (self->scroller));
  value = gtk_adjustment_get_value (adj);

  if (value < 2)
    return 0;

  for (guint i = 0; i < self->anchors->len; i++)
    {
      const Anchor *anchor = &g_array_index (self->anchors, Anchor, i);
      double y, height;

      if (!anchor_y (self, anchor, &y, &height) || y + height <= value + 6)
        continue;

      /* Um bloco que começa acima e tem partes dentro (lista, citação): vale a parte. */
      if (y < value - 6 && i + 1 < self->anchors->len)
        {
          const Anchor *next = &g_array_index (self->anchors, Anchor, i + 1);
          double next_y, next_height;

          if (anchor_y (self, next, &next_y, &next_height) && next_y < y + height)
            continue;
        }

      return anchor->offset;
    }

  return 0;
}

static gboolean
apply_pending_cb (GtkWidget     *widget,
                  GdkFrameClock *clock,
                  gpointer       user_data)
{
  NvRenderView *self = NV_RENDER_VIEW (widget);
  const Anchor *best = NULL;
  GtkAdjustment *adj;
  double y = 0, height = 0;

  if (!gtk_widget_get_mapped (widget) || gtk_widget_get_height (self->column) <= 0 || ++self->pending_frames < 3)
    return G_SOURCE_CONTINUE;

  for (guint i = 0; i < self->anchors->len; i++)
    {
      const Anchor *anchor = &g_array_index (self->anchors, Anchor, i);

      if (anchor->offset <= self->pending_offset && (best == NULL || anchor->offset > best->offset))
        best = anchor;
    }

  adj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (self->scroller));

  if (self->pending_offset == 0 || best == NULL || !anchor_y (self, best, &y, &height))
    y = 0;

  /* a margem do fim ainda pode não ter sido aplicada */
  if (y + gtk_adjustment_get_page_size (adj) > gtk_adjustment_get_upper (adj) && self->pending_frames < 10)
    return G_SOURCE_CONTINUE;

  gtk_adjustment_set_value (adj, y);
  self->has_pending = FALSE;
  self->pending_tick = 0;
  g_signal_emit (self, signals[MOVED], 0);

  return G_SOURCE_REMOVE;
}

void
nv_render_view_scroll_to_offset (NvRenderView *self,
                                 guint         offset)
{
  g_return_if_fail (NV_IS_RENDER_VIEW (self));

  self->pending_offset = offset;
  self->pending_frames = 0;
  self->has_pending = TRUE;

  if (self->pending_tick == 0)
    self->pending_tick = gtk_widget_add_tick_callback (GTK_WIDGET (self), apply_pending_cb, NULL, NULL);
}

void
nv_render_view_set_text (NvRenderView *self,
                         const char   *utf8,
                         GFile        *base_dir)
{
  g_autofree char *copy = NULL;
  nv_md_doc *doc;
  GtkWidget *child;
  guint top;

  g_return_if_fail (NV_IS_RENDER_VIEW (self));
  g_return_if_fail (utf8 != NULL);

  top = self->anchors->len ? nv_render_view_get_top_offset (self) : 0;
  copy = g_strdup (utf8);

  self->building = TRUE;
  g_set_object (&self->base_dir, base_dir);
  g_free (self->text);
  self->text = g_steal_pointer (&copy);
  self->footnotes = NULL;
  self->n_widgets = 0;
  g_array_set_size (self->anchors, 0);

  /* o rótulo com o foco vai embora: sem isto o cursor saltava para o título depois de grifar */
  if (gtk_widget_get_focus_child (self->column) != NULL)
    gtk_widget_grab_focus (self->scroller);
  while ((child = gtk_widget_get_first_child (self->column)))
    gtk_box_remove (GTK_BOX (self->column), child);

  doc = nv_md_parse (self->text, strlen (self->text));
  build_children (self, GTK_BOX (self->column), nv_md_root (doc), 0);

  if (nv_md_truncated (doc) || self->n_widgets >= MAX_WIDGETS)
    {
      GtkWidget *label = gtk_label_new ("Documento grande demais para a leitura completa. A edição mostra tudo.");

      gtk_widget_add_css_class (label, "dim-label");
      gtk_box_append (GTK_BOX (self->column), label);
    }

  nv_md_free (doc);
  self->building = FALSE;

  nv_render_view_scroll_to_offset (self, top);
}

char *
nv_render_view_describe (NvRenderView *self)
{
  GString *out;

  g_return_val_if_fail (NV_IS_RENDER_VIEW (self), NULL);

  out = g_string_new (NULL);
  for (guint i = 0; i < self->anchors->len; i++)
    {
      const Anchor *anchor = &g_array_index (self->anchors, Anchor, i);

      g_string_append_printf (out, "%s@%u\n", anchor->kind, anchor->offset);
    }

  return g_string_free (out, FALSE);
}

/* Duplo clique num parágrafo pede a edição naquele ponto, com a palavra clicada. */
static void
on_pressed (GtkGestureClick *gesture,
            int              n_press,
            double           x,
            double           y,
            NvRenderView    *self)
{
  g_autofree char *word = NULL;
  GtkWidget *picked;

  if (n_press != 2)
    return;

  picked = gtk_widget_pick (self->scroller, x, y, GTK_PICK_DEFAULT);

  if (picked != NULL && GTK_IS_LABEL (picked))
    {
      PangoLayout *layout = gtk_label_get_layout (GTK_LABEL (picked));
      graphene_point_t in = GRAPHENE_POINT_INIT ((float)x, (float)y), out;
      int lx, ly, index, trailing;

      gtk_label_get_layout_offsets (GTK_LABEL (picked), &lx, &ly);

      if (gtk_widget_compute_point (self->scroller, picked, &in, &out) &&
          pango_layout_xy_to_index (layout, (out.x - lx) * PANGO_SCALE, (out.y - ly) * PANGO_SCALE,
                                    &index, &trailing))
        {
          const char *text = pango_layout_get_text (layout);
          const char *begin = text + index;
          const char *end = text + index;

          while (begin > text && g_unichar_isalnum (g_utf8_get_char (g_utf8_prev_char (begin))))
            begin = g_utf8_prev_char (begin);
          while (*end && g_unichar_isalnum (g_utf8_get_char (end)))
            end = g_utf8_next_char (end);
          if (end > begin)
            word = g_strndup (begin, end - begin);
        }
    }

  for (GtkWidget *w = picked; w != NULL && w != self->column; w = gtk_widget_get_parent (w))
    for (guint i = 0; i < self->anchors->len; i++)
      {
        const Anchor *anchor = &g_array_index (self->anchors, Anchor, i);

        if (anchor->widget == w)
          {
            gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
            g_signal_emit (self, signals[EDIT_AT], 0, anchor->offset, word);
            return;
          }
      }
}

/* Onde, na vista, estão os bytes [a, b) do rótulo; seleção de várias linhas vale pela primeira. */
static gboolean
onde_no_rotulo (NvRenderView *self,
                GtkLabel     *label,
                guint         a,
                guint         b,
                GdkRectangle *onde)
{
  PangoLayout *layout = gtk_label_get_layout (label);
  PangoRectangle p, u;
  graphene_point_t in, out;
  int lx, ly, x0, x1, linha_a, linha_b, x;

  gtk_label_get_layout_offsets (label, &lx, &ly);
  pango_layout_index_to_pos (layout, a, &p);
  pango_layout_index_to_pos (layout, b, &u);
  x0 = p.x / PANGO_SCALE;
  /* pela linha, não pela altura: o número da nota fica mais alto que o texto */
  pango_layout_index_to_line_x (layout, a, FALSE, &linha_a, &x);
  pango_layout_index_to_line_x (layout, b, FALSE, &linha_b, &x);
  x1 = linha_a == linha_b ? u.x / PANGO_SCALE : pango_layout_get_width (layout) / PANGO_SCALE;
  in = GRAPHENE_POINT_INIT ((float)(lx + x0), (float)(ly + p.y / PANGO_SCALE));
  if (!gtk_widget_compute_point (GTK_WIDGET (label), GTK_WIDGET (self), &in, &out))
    return FALSE;

  *onde = (GdkRectangle) { out.x, out.y, MAX (1, x1 - x0), p.height / PANGO_SCALE };

  return TRUE;
}

static gboolean
selecao_cb (gpointer data)
{
  NvRenderView *self = data;
  GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (self));
  GtkWidget *foco = root ? gtk_root_get_focus (root) : NULL;
  g_autofree char *texto = NULL;
  GdkRectangle onde = { 0 };
  guint ini = 0, fim = 0;
  int a, b;

  self->selecao_idle = 0;

  if (foco != NULL && GTK_IS_LABEL (foco) && gtk_widget_is_ancestor (foco, self->column) &&
      gtk_label_get_selection_bounds (GTK_LABEL (foco), &a, &b))
    {
      const char *todo = gtk_label_get_text (GTK_LABEL (foco));
      guint de = g_utf8_offset_to_pointer (todo, a) - todo;
      guint ate = g_utf8_offset_to_pointer (todo, b) - todo;

      if (nv_render_label_origem (foco, de, ate, &ini, &fim) &&
          onde_no_rotulo (self, GTK_LABEL (foco), de, ate, &onde))
        texto = g_strndup (todo + de, ate - de);
      else
        ini = fim = 0;
    }
  else
    {
      GtkWidget *picked = gtk_widget_pick (GTK_WIDGET (self), self->clique_x, self->clique_y, GTK_PICK_DEFAULT);
      graphene_point_t in = GRAPHENE_POINT_INIT ((float)self->clique_x, (float)self->clique_y), out;
      int lx, ly, index, trailing;

      if (picked != NULL && GTK_IS_LABEL (picked) && gtk_label_get_current_uri (GTK_LABEL (picked)) == NULL &&
          gtk_widget_compute_point (GTK_WIDGET (self), picked, &in, &out))
        {
          gtk_label_get_layout_offsets (GTK_LABEL (picked), &lx, &ly);
          if (pango_layout_xy_to_index (gtk_label_get_layout (GTK_LABEL (picked)), (out.x - lx) * PANGO_SCALE,
                                        (out.y - ly) * PANGO_SCALE, &index, &trailing) &&
              (!nv_render_label_grifo (picked, index, &ini, &fim) ||
               !onde_no_rotulo (self, GTK_LABEL (picked), index, index, &onde)))
            ini = fim = 0;
        }
    }

  g_signal_emit (self, signals[SELECTED], 0, ini, fim, texto, &onde);

  return G_SOURCE_REMOVE;
}

static void
queue_selecao (NvRenderView *self)
{
  if (self->selecao_idle == 0)
    self->selecao_idle = g_idle_add (selecao_cb, self);
}

/* O rótulo resolve a seleção dele primeiro: aqui só se nota que o botão (ou o Shift) soltou. */
static gboolean
on_evento (NvRenderView             *self,
           GdkEvent                 *evento,
           GtkEventControllerLegacy *controle)
{
  GdkEventType tipo = gdk_event_get_event_type (evento);

  if (tipo == GDK_BUTTON_PRESS)
    {
      GdkRectangle nada = { 0 };

      g_signal_emit (self, signals[SELECTED], 0, 0, 0, NULL, &nada);
    }
  else if (tipo == GDK_BUTTON_RELEASE && gdk_button_event_get_button (evento) == GDK_BUTTON_PRIMARY)
    {
      GtkNative *native = gtk_widget_get_native (GTK_WIDGET (self));
      graphene_point_t in, out;
      double x, y, sx, sy;

      if (native != NULL && gdk_event_get_position (evento, &x, &y))
        {
          gtk_native_get_surface_transform (native, &sx, &sy);
          in = GRAPHENE_POINT_INIT ((float)(x - sx), (float)(y - sy));
          if (gtk_widget_compute_point (GTK_WIDGET (native), GTK_WIDGET (self), &in, &out))
            {
              self->clique_x = out.x;
              self->clique_y = out.y;
              queue_selecao (self);
            }
        }
    }
  else if (tipo == GDK_KEY_RELEASE &&
           (gdk_key_event_get_keyval (evento) == GDK_KEY_Shift_L || gdk_key_event_get_keyval (evento) == GDK_KEY_Shift_R))
    {
      self->clique_x = self->clique_y = -1;
      queue_selecao (self);
    }

  return GDK_EVENT_PROPAGATE;
}

static void
on_value_changed (NvRenderView *self)
{
  g_signal_emit (self, signals[MOVED], 0);
}

/* Espaço no fim para qualquer parágrafo poder ficar no topo, como no editor. */
static void
on_page_size_changed (NvRenderView *self)
{
  GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (self->scroller));
  int bottom = gtk_adjustment_get_page_size (adj) * .7;

  if (ABS (gtk_widget_get_margin_bottom (self->column) - bottom) > 8)
    gtk_widget_set_margin_bottom (self->column, bottom);
}

static void
on_dark_changed (NvRenderView *self)
{
  if (self->text != NULL)
    {
      g_autofree char *text = g_strdup (self->text);
      g_autoptr(GFile) dir = self->base_dir ? g_object_ref (self->base_dir) : NULL;

      nv_render_view_set_text (self, text, dir);
    }
}

static void
nv_render_view_dispose (GObject *object)
{
  NvRenderView *self = (NvRenderView *)object;

  if (self->pending_tick)
    gtk_widget_remove_tick_callback (GTK_WIDGET (self), self->pending_tick);
  g_clear_handle_id (&self->selecao_idle, g_source_remove);
  self->pending_tick = 0;
  g_array_set_size (self->anchors, 0);
  g_clear_object (&self->base_dir);

  G_OBJECT_CLASS (nv_render_view_parent_class)->dispose (object);
}

static void
nv_render_view_finalize (GObject *object)
{
  NvRenderView *self = (NvRenderView *)object;

  g_clear_pointer (&self->anchors, g_array_unref);
  g_clear_pointer (&self->text, g_free);

  G_OBJECT_CLASS (nv_render_view_parent_class)->finalize (object);
}

static void
nv_render_view_class_init (NvRenderViewClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->dispose = nv_render_view_dispose;
  object_class->finalize = nv_render_view_finalize;

  signals[OPEN_LINK] = g_signal_new ("open-link", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                     0, NULL, NULL, NULL, G_TYPE_NONE, 3,
                                     G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING);
  signals[TOGGLE_TASK] = g_signal_new ("toggle-task", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                       0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_UINT);
  signals[EDIT_AT] = g_signal_new ("edit-at", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                   0, NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_UINT, G_TYPE_STRING);
  signals[SELECTED] = g_signal_new ("selected", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                    0, NULL, NULL, NULL, G_TYPE_NONE, 4,
                                    G_TYPE_UINT, G_TYPE_UINT, G_TYPE_STRING, GDK_TYPE_RECTANGLE);
  signals[MOVED] = g_signal_new ("moved", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
nv_render_view_init (NvRenderView *self)
{
  GtkWidget *clamp = adw_clamp_new ();
  GtkWidget *viewport = gtk_viewport_new (NULL, NULL);
  GtkEventController *click;
  GtkAdjustment *adj;

  nv_render_style_ensure ();

  self->anchors = g_array_new (FALSE, FALSE, sizeof (Anchor));
  self->scroller = gtk_scrolled_window_new ();
  self->column = gtk_box_new (GTK_ORIENTATION_VERTICAL, NV_MD_ESPACO_BLOCO);

  gtk_widget_set_margin_start (self->column, 32);
  gtk_widget_set_margin_end (self->column, 32);
  gtk_widget_set_margin_top (self->column, 22);

  adw_clamp_set_maximum_size (ADW_CLAMP (clamp), NV_MD_MEDIDA_PX + 64);
  adw_clamp_set_tightening_threshold (ADW_CLAMP (clamp), NV_MD_MEDIDA_PX);
  adw_clamp_set_child (ADW_CLAMP (clamp), self->column);
  /* Focar um rótulo não pode rolar a página por conta própria. */
  gtk_viewport_set_scroll_to_focus (GTK_VIEWPORT (viewport), FALSE);
  gtk_viewport_set_child (GTK_VIEWPORT (viewport), clamp);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (self->scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (self->scroller), viewport);
  adw_bin_set_child (ADW_BIN (self), self->scroller);
  gtk_widget_add_css_class (GTK_WIDGET (self), "nv-leitura");
  gtk_widget_set_hexpand (GTK_WIDGET (self), TRUE);
  gtk_widget_set_vexpand (GTK_WIDGET (self), TRUE);
  gtk_widget_set_focusable (self->scroller, TRUE);

  click = GTK_EVENT_CONTROLLER (gtk_gesture_click_new ());
  gtk_event_controller_set_propagation_phase (click, GTK_PHASE_CAPTURE);
  g_signal_connect (click, "pressed", G_CALLBACK (on_pressed), self);
  gtk_widget_add_controller (self->scroller, click);

  click = gtk_event_controller_legacy_new ();
  gtk_event_controller_set_propagation_phase (click, GTK_PHASE_CAPTURE);
  g_signal_connect_swapped (click, "event", G_CALLBACK (on_evento), self);
  gtk_widget_add_controller (self->scroller, click);

  adj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (self->scroller));
  g_signal_connect_swapped (adj, "value-changed", G_CALLBACK (on_value_changed), self);
  g_signal_connect_swapped (adj, "notify::page-size", G_CALLBACK (on_page_size_changed), self);
  g_signal_connect_object (adw_style_manager_get_default (), "notify::dark",
                           G_CALLBACK (on_dark_changed), self, G_CONNECT_SWAPPED);
}

NvRenderView *
nv_render_view_new (void)
{
  return g_object_new (NV_TYPE_RENDER_VIEW, NULL);
}
