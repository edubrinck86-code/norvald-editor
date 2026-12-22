/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <string.h>

#include <nv_md.h>

#include "nv-grifo.h"

/* Um pedaço de texto visível e de onde ele saiu no arquivo. */
typedef struct
{
  guint       bloco;
  int         kind;
  unsigned    style;
  guint       ini, fim;
  const char *texto;
  guint       visivel;  /* onde começa no texto visível */
} Trecho;

typedef struct
{
  nv_md_doc  *doc;
  const char *texto;
  guint       tamanho;
  GArray     *trechos;
  GString    *visivel;
  GByteArray *grifado;  /* 1 por byte visível */
  guint       n_blocos;
  guint       rodapes;
} Leitura;

static void
percorrer (Leitura           *l,
           const nv_md_block *bloco,
           gboolean           rodape)
{
  nv_md_block_info info;

  nv_md_block_get (bloco, &info);
  if (info.type == NV_MD_FOOTNOTE_LIST)
    {
      l->rodapes += info.n_children;
      if (!rodape)
        return;
    }

  l->n_blocos++;
  for (size_t i = 0; i < info.n_runs; i++)
    {
      nv_md_run run;
      Trecho t;
      guint8 marca;

      nv_md_block_run (bloco, i, &run);
      if (run.kind == NV_MD_FOOTNOTE_REF || run.kind == NV_MD_SOFT_BREAK || run.kind == NV_MD_HARD_BREAK ||
          run.end <= run.start || run.end > l->tamanho || run.text == NULL || run.text[0] == 0)
        continue;

      t = (Trecho) { l->n_blocos, run.kind, run.style, run.start, run.end, run.text, l->visivel->len };
      g_array_append_val (l->trechos, t);
      g_string_append (l->visivel, run.text);
      marca = (run.style & NV_MD_HIGHLIGHT) != 0;
      for (gsize b = strlen (run.text); b > 0; b--)
        g_byte_array_append (l->grifado, &marca, 1);
    }

  for (size_t i = 0; i < info.n_children; i++)
    percorrer (l, nv_md_block_child (bloco, i), rodape);
}

static Leitura *
ler (const char *texto,
     gboolean    rodape)
{
  Leitura *l = g_new0 (Leitura, 1);

  l->texto = texto;
  l->tamanho = strlen (texto);
  l->doc = nv_md_parse (texto, l->tamanho);
  l->trechos = g_array_new (FALSE, FALSE, sizeof (Trecho));
  l->visivel = g_string_new (NULL);
  l->grifado = g_byte_array_new ();
  percorrer (l, nv_md_root (l->doc), rodape);

  return l;
}

static void
leitura_free (Leitura *l)
{
  g_array_unref (l->trechos);
  g_string_free (l->visivel, TRUE);
  g_byte_array_unref (l->grifado);
  nv_md_free (l->doc);
  g_free (l);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (Leitura, leitura_free)

#define TRECHO(l, i) (&g_array_index ((l)->trechos, Trecho, (i)))

/* Ligação, código e fórmula entram inteiros: "==" no meio deles viraria texto. */
static gboolean
inteiro (const Leitura *l,
         const Trecho  *t)
{
  return t->kind != NV_MD_TEXT || (t->style & (NV_MD_CODE | NV_MD_MATH)) ||
         strlen (t->texto) != t->fim - t->ini || memcmp (t->texto, l->texto + t->ini, t->fim - t->ini) != 0;
}

/* A parte do trecho dentro da seleção, sem espaço nas pontas do grifo. */
static gboolean
cortar (const Leitura *l,
        const Trecho  *t,
        guint          ini,
        guint          fim,
        guint         *a,
        guint         *b)
{
  if (t->fim <= ini || t->ini >= fim || t->kind == NV_MD_INLINE_IMAGE)
    return FALSE;

  *a = t->ini;
  *b = t->fim;
  if (!inteiro (l, t))
    {
      *a = MAX (*a, ini);
      *b = MIN (*b, fim);
    }

  return TRUE;
}

static gboolean
so_espaco (const char *texto,
           guint       a,
           guint       b)
{
  while (a < b && g_ascii_isspace (texto[a]))
    a++;

  return a == b;
}

/* Um grifo que já existe: os trechos e onde estão os dois "==". */
typedef struct
{
  guint primeiro, ultimo;
  guint abre, fecha;
} Grifo;

static gboolean
achar_marcas (const Leitura *l,
              Grifo         *g)
{
  const Trecho *p = TRECHO (l, g->primeiro);
  const Trecho *u = TRECHO (l, g->ultimo);
  const Trecho *v = g->primeiro > 0 ? TRECHO (l, g->primeiro - 1) : NULL;
  const Trecho *n = g->ultimo + 1 < l->trechos->len ? TRECHO (l, g->ultimo + 1) : NULL;
  /* vizinho com entidade (&amp;) traz a marca dentro do intervalo dele; a mais perto é sempre a certa */
  guint piso = v == NULL || v->bloco != p->bloco ? 0 : inteiro (l, v) ? v->ini : v->fim;
  guint teto = n == NULL || n->bloco != u->bloco ? l->tamanho : inteiro (l, n) ? n->fim : n->ini;
  gboolean achou = FALSE;

  for (guint i = p->ini; i >= piso + 2 && l->texto[i - 1] != '\n'; i--)
    if (l->texto[i - 1] == '=' && l->texto[i - 2] == '=')
      {
        g->abre = i - 2;
        achou = TRUE;
        break;
      }
  if (!achou)
    return FALSE;

  for (guint i = u->fim; i + 2 <= teto && l->texto[i] != '\n'; i++)
    if (l->texto[i] == '=' && l->texto[i + 1] == '=')
      {
        g->fecha = i;
        return TRUE;
      }

  return FALSE;
}

static GArray *
achar_grifos (const Leitura *l)
{
  GArray *grifos = g_array_new (FALSE, FALSE, sizeof (Grifo));

  for (guint i = 0; i < l->trechos->len;)
    {
      Grifo g = { i, i, 0, 0 };

      if (!(TRECHO (l, i)->style & NV_MD_HIGHLIGHT))
        {
          i++;
          continue;
        }

      for (i++; i < l->trechos->len; i++)
        {
          const Trecho *antes = TRECHO (l, i - 1);
          const Trecho *t = TRECHO (l, i);

          if (!(t->style & NV_MD_HIGHLIGHT) || t->bloco != antes->bloco ||
              (t->ini > antes->fim && g_strstr_len (l->texto + antes->fim, t->ini - antes->fim, "==") != NULL))
            break;
          g.ultimo = i;
        }

      if (achar_marcas (l, &g))
        g_array_append_val (grifos, g);
    }

  return grifos;
}

/* As marcas que abraçam o trecho ficam dentro do grifo: ==**assim**==. */
static guint
abrir_folga (const Leitura *l,
             const Trecho  *t,
             guint          a,
             guint          piso)
{
  if (a != t->ini)
    return a;

  if (t->kind == NV_MD_LINK || t->kind == NV_MD_WIKILINK)
    {
      const char *abre = t->kind == NV_MD_WIKILINK ? "[[" : "[";
      const char *p = g_strrstr_len (l->texto + piso, a - piso, abre);

      if (p != NULL)
        a = p - l->texto;
      else if (a > piso && l->texto[a - 1] == '<')
        a--;
    }
  if (t->style != 0)
    while (a > piso && strchr ("*_~`$", l->texto[a - 1]))
      a--;

  return a;
}

static guint
fechar_folga (const Leitura *l,
              const Trecho  *t,
              guint          b,
              guint          teto)
{
  if (b != t->fim)
    return b;

  if (t->kind == NV_MD_WIKILINK)
    {
      const char *p = g_strstr_len (l->texto + b, teto - b, "]]");

      if (p != NULL)
        b = p + 2 - l->texto;
    }
  else if (t->kind == NV_MD_LINK && b + 1 < teto && l->texto[b] == ']')
    {
      char abre = l->texto[b + 1], fecha = abre == '(' ? ')' : ']';
      guint fundo = 0, i = b + 1;

      if (abre == '(' || abre == '[')
        {
          for (; i < teto; i++)
            {
              if (l->texto[i] == '\\')
                i++;
              else if (l->texto[i] == abre)
                fundo++;
              else if (l->texto[i] == fecha && --fundo == 0)
                break;
            }
          if (i < teto)
            b = i + 1;
        }
      else
        {
          b++;
        }
    }
  else if (t->kind == NV_MD_LINK && b < teto && l->texto[b] == '>')
    {
      b++;
    }
  if (t->style != 0)
    while (b < teto && strchr ("*_~`$", l->texto[b]))
      b++;

  return b;
}

static void
editar (GArray     *edicoes,
        guint       at,
        guint       remove,
        const char *insert)
{
  NvEdicao e = { at, remove, g_strdup (insert) };

  g_array_append_val (edicoes, e);
}

static void
edicao_clear (gpointer data)
{
  g_free (((NvEdicao *)data)->insert);
}

static GArray *
edicoes_new (void)
{
  GArray *edicoes = g_array_new (FALSE, FALSE, sizeof (NvEdicao));

  g_array_set_clear_func (edicoes, edicao_clear);

  return edicoes;
}

static int
do_fim (gconstpointer a,
        gconstpointer b)
{
  const NvEdicao *x = a, *y = b;

  return x->at < y->at ? 1 : x->at > y->at ? -1 : 0;
}

char *
nv_grifo_aplicar (const char   *texto,
                  const GArray *edicoes)
{
  GString *s = g_string_new (texto);

  for (guint i = 0; i < edicoes->len; i++)
    {
      const NvEdicao *e = &g_array_index (edicoes, NvEdicao, i);

      if (e->remove)
        g_string_erase (s, e->at, e->remove);
      if (e->insert)
        g_string_insert (s, e->at, e->insert);
    }

  return g_string_free (s, FALSE);
}

/* A prova: relê o resultado; o texto na tela tem de ser o mesmo, com o grifo exatamente onde se pediu. */
static gboolean
confere (const Leitura    *antes,
         const GByteArray *pedido,
         const GArray     *edicoes,
         gboolean          rodape)
{
  g_autofree char *novo = nv_grifo_aplicar (antes->texto, edicoes);
  g_autoptr(Leitura) depois = ler (novo, rodape);

  return depois->visivel->len == antes->visivel->len &&
         memcmp (depois->visivel->str, antes->visivel->str, antes->visivel->len) == 0 &&
         memcmp (depois->grifado->data, pedido->data, pedido->len) == 0;
}

static void
copiar_edicoes (GArray       *para,
                const GArray *de)
{
  for (guint i = 0; i < de->len; i++)
    {
      const NvEdicao *e = &g_array_index (de, NvEdicao, i);

      editar (para, e->at, e->remove, e->insert);
    }
}

static void
pintar (const Leitura *l,
        GByteArray    *pedido,
        const Trecho  *t,
        guint          a,
        guint          b,
        guint8         valor)
{
  gboolean todo = a == t->ini && b == t->fim;
  guint de = t->visivel + (todo ? 0 : a - t->ini);
  guint quantos = todo ? strlen (t->texto) : b - a;

  memset (pedido->data + de, valor, quantos);
}

/* Grifa num bloco, juntando com o que já houver de grifo encostado ou dentro. */
static gboolean
grifar_bloco (const Leitura *l,
              const GArray  *grifos,
              guint          de,
              guint          ate,
              guint          ini,
              guint          fim,
              gboolean       rodape,
              GArray        *saida,
              guint         *final)
{
  g_autoptr(GByteArray) pedido = g_byte_array_new ();
  const Trecho *p, *u;
  const Grifo *primeiro = NULL, *ultimo = NULL;
  guint a, b, lixo, piso, teto;

  /* espaço nas pontas: "== a ==" não é grifo */
  while (de <= ate && (!cortar (l, TRECHO (l, de), ini, fim, &a, &lixo) || so_espaco (l->texto, a, lixo)))
    de++;
  while (ate > de && (!cortar (l, TRECHO (l, ate), ini, fim, &lixo, &b) || so_espaco (l->texto, lixo, b)))
    ate--;
  if (de > ate)
    return FALSE;

  p = TRECHO (l, de);
  u = TRECHO (l, ate);
  cortar (l, p, ini, fim, &a, &lixo);
  cortar (l, u, ini, fim, &lixo, &b);
  if (!inteiro (l, p))
    while (g_ascii_isspace (l->texto[a]))
      a++;
  if (!inteiro (l, u))
    while (g_ascii_isspace (l->texto[b - 1]))
      b--;

  g_byte_array_append (pedido, l->grifado->data, l->grifado->len);
  for (guint i = de; i <= ate; i++)
    {
      const Trecho *t = TRECHO (l, i);

      if (t->kind != NV_MD_INLINE_IMAGE)
        pintar (l, pedido, t, i == de ? a : t->ini, i == ate ? b : t->fim, 1);
    }

  for (guint i = 0; i < grifos->len; i++)
    {
      const Grifo *g = &g_array_index (grifos, Grifo, i);

      if (g->ultimo >= de && g->primeiro <= ate && g->fecha > a && g->abre < b)
        {
          if (primeiro == NULL)
            primeiro = g;
          ultimo = g;
        }
    }

  piso = de > 0 && TRECHO (l, de - 1)->bloco == p->bloco ? TRECHO (l, de - 1)->fim : 0;
  teto = ate + 1 < l->trechos->len && TRECHO (l, ate + 1)->bloco == u->bloco ? TRECHO (l, ate + 1)->ini : l->tamanho;

  /* primeiro abraçando as marcas em volta; se a releitura não bater, rente ao texto */
  for (guint tentativa = de == ate && (a != p->ini || b != u->fim) ? 3 : 0; tentativa < 4; tentativa++)
    {
      g_autoptr(GArray) edicoes = edicoes_new ();
      guint x = tentativa & 1 ? a : abrir_folga (l, p, a, piso);
      guint y = tentativa & 2 ? b : fechar_folga (l, u, b, teto);
      gboolean guarda_abre = primeiro != NULL && primeiro->abre <= x;
      gboolean guarda_fecha = ultimo != NULL && ultimo->fecha >= y;

      if (!guarda_abre)
        editar (edicoes, x, 0, "==");
      for (guint i = 0; primeiro != NULL && i < grifos->len; i++)
        {
          const Grifo *g = &g_array_index (grifos, Grifo, i);

          if (g < primeiro || g > ultimo)
            continue;
          if (!(g == primeiro && guarda_abre))
            editar (edicoes, g->abre, 2, NULL);
          if (!(g == ultimo && guarda_fecha))
            editar (edicoes, g->fecha, 2, NULL);
        }
      if (!guarda_fecha)
        editar (edicoes, y, 0, "==");
      g_array_sort (edicoes, do_fim);

      if (confere (l, pedido, edicoes, rodape))
        {
          copiar_edicoes (saida, edicoes);
          *final = guarda_fecha ? ultimo->fecha + 2 : y;
          return TRUE;
        }
    }

  return FALSE;
}

/* [primeiro, último] trecho visível tocado pela seleção; FALSE se nenhum. */
static gboolean
tocados (const Leitura *l,
         guint          ini,
         guint          fim,
         guint         *de,
         guint         *ate,
         gboolean      *todo_grifado)
{
  gboolean achou = FALSE;

  *todo_grifado = TRUE;
  for (guint i = 0; i < l->trechos->len; i++)
    {
      const Trecho *t = TRECHO (l, i);
      guint a, b;

      if (!cortar (l, t, ini, fim, &a, &b) || (!inteiro (l, t) && so_espaco (l->texto, a, b)))
        continue;
      if (!achou)
        *de = i;
      *ate = i;
      achou = TRUE;
      if (!(t->style & NV_MD_HIGHLIGHT))
        *todo_grifado = FALSE;
    }

  return achou;
}

gboolean
nv_grifo_tem (const char *texto,
              guint       ini,
              guint       fim)
{
  g_autoptr(Leitura) l = ler (texto, TRUE);
  gboolean todo;
  guint de, ate;

  return tocados (l, ini, fim, &de, &ate, &todo) && todo;
}

/* Próximo número livre e o rodapé no fim do arquivo. */
static void
por_nota (const char *texto,
          guint       depois,
          const char *nota,
          GArray     *edicoes)
{
  g_autofree char *limpa = g_strdup (nota);
  g_autofree char *chamada = NULL;
  g_autofree char *rodape = NULL;
  gsize tamanho = strlen (texto);
  const char *quebra = strstr (texto, "\r\n") ? "\r\n" : "\n";
  const char *linha;
  gboolean termina = g_str_has_suffix (texto, "\n");
  gsize fim = tamanho;
  guint n = 1;

  g_strdelimit (limpa, "\r\n\t", ' ');
  g_strstrip (limpa);
  for (const char *p = texto; (p = strstr (p, "[^")) != NULL; p += 2)
    {
      guint64 v = g_ascii_strtoull (p + 2, NULL, 10);

      if (v >= n && v < 100000)
        n = v + 1;
    }

  /* já termina num rodapé: o novo cola nele; senão, uma linha em branco antes */
  while (fim > 0 && (texto[fim - 1] == '\n' || texto[fim - 1] == '\r'))
    fim--;
  for (linha = texto + fim; linha > texto && linha[-1] != '\n'; linha--);
  chamada = g_strdup_printf ("[^%u]", n);
  rodape = g_strdup_printf ("%s%s[^%u]: %s%s", termina ? "" : quebra,
                            g_str_has_prefix (linha, "[^") ? "" : quebra, n, limpa, termina ? quebra : "");
  editar (edicoes, tamanho, 0, rodape);
  editar (edicoes, depois, 0, chamada);
}

GArray *
nv_grifo_edicoes (const char *texto,
                  guint       ini,
                  guint       fim,
                  const char *nota)
{
  gboolean rodape = nota == NULL;
  g_autoptr(Leitura) l = ler (texto, rodape);
  g_autoptr(GArray) grifos = achar_grifos (l);
  g_autoptr(GArray) edicoes = edicoes_new ();
  gboolean todo;
  guint de, ate, final = 0;

  if (ini >= fim || !tocados (l, ini, fim, &de, &ate, &todo))
    return NULL;

  if (todo)
    {
      g_autoptr(GByteArray) pedido = g_byte_array_new ();

      g_byte_array_append (pedido, l->grifado->data, l->grifado->len);
      for (guint i = 0; i < grifos->len; i++)
        {
          const Grifo *g = &g_array_index (grifos, Grifo, i);

          if (g->ultimo < de || g->primeiro > ate)
            continue;
          final = g->fecha + 2;
          if (nota != NULL)
            continue;
          for (guint t = g->primeiro; t <= g->ultimo; t++)
            pintar (l, pedido, TRECHO (l, t), TRECHO (l, t)->ini, TRECHO (l, t)->fim, 0);
          editar (edicoes, g->abre, 2, NULL);
          editar (edicoes, g->fecha, 2, NULL);
        }
      g_array_sort (edicoes, do_fim);
      if (final == 0 || (nota == NULL && !confere (l, pedido, edicoes, rodape)))
        return NULL;
    }
  else
    {
      for (guint i = de; i <= ate;)
        {
          guint j = i, onde;

          while (j < ate && TRECHO (l, j + 1)->bloco == TRECHO (l, i)->bloco)
            j++;
          if (grifar_bloco (l, grifos, i, j, ini, fim, rodape, edicoes, &onde))
            final = onde;
          i = j + 1;
        }
      if (edicoes->len == 0)
        return NULL;
    }

  if (nota != NULL)
    {
      g_autofree char *novo = NULL;
      g_autoptr(Leitura) depois = NULL;
      g_autoptr(Leitura) so_grifo = NULL;
      g_autofree char *grifado = NULL;

      g_array_sort (edicoes, do_fim);
      grifado = nv_grifo_aplicar (texto, edicoes);
      so_grifo = ler (grifado, FALSE);
      /* a chamada vem depois do "==" que fecha, inclusive quando ele entra agora no mesmo ponto */
      for (guint i = 0; i < edicoes->len; i++)
        {
          NvEdicao *e = &g_array_index (edicoes, NvEdicao, i);

          if (e->at == final && e->insert != NULL)
            {
              g_autoptr(GArray) extra = edicoes_new ();
              g_autofree char *velho = e->insert;

              por_nota (texto, final, nota, extra);
              e->insert = g_strconcat (velho, g_array_index (extra, NvEdicao, 1).insert, NULL);
              editar (edicoes, g_array_index (extra, NvEdicao, 0).at, 0, g_array_index (extra, NvEdicao, 0).insert);
              final = G_MAXUINT;
              break;
            }
        }
      if (final != G_MAXUINT)
        por_nota (texto, final, nota, edicoes);
      g_array_sort (edicoes, do_fim);

      novo = nv_grifo_aplicar (texto, edicoes);
      depois = ler (novo, FALSE);
      /* sem o rodapé novo reconhecido, ele caiu dentro de um código sem fim */
      if (depois->rodapes != so_grifo->rodapes + 1 ||
          !g_string_equal (depois->visivel, so_grifo->visivel) ||
          depois->grifado->len != so_grifo->grifado->len ||
          memcmp (depois->grifado->data, so_grifo->grifado->data, depois->grifado->len) != 0)
        return NULL;
    }

  g_array_sort (edicoes, do_fim);

  return g_steal_pointer (&edicoes);
}
