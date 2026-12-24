/* Onde mais aparece o que está escrito num trecho: a pergunta ao motor, fora da tela.
 * O mesmo arquivo no Leitor e no Editor. SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <gio/gio.h>

G_BEGIN_DECLS

#define NV_LUGARES_LIMITE 4000 /* acima disto a pessoa selecionou páginas, não um trecho */

typedef struct {
	char *dado;     /* primeiro de cada grupo e repetido nos demais */
	char *nome, *detalhe;
	char *caminho;  /* documento */
	char *grifo;    /* ou grifo guardado no app Grifos */
	int   pagina;
} NvLugar;

typedef struct {
	GPtrArray *lugares;  /* NvLugar, na ordem do motor */
	GPtrArray *sozinhos; /* char*: dados que não aparecem em mais nenhum lugar */
	GPtrArray *fora;     /* char*: trabalhos em que não deu para procurar */
} NvLugares;

/* aqui, pagina_aqui: o que está aberto não conta como outro lugar; o resto do mesmo arquivo conta */
NvLugares *nv_lugares_ler      (const char *corpo, const char *texto, const char *aqui, int pagina_aqui);
void       nv_lugares_liberar  (NvLugares *l);
void       nv_lugares_pedir    (const char *texto, const char *aqui, int pagina_aqui,
                                GCancellable *cancelar, GAsyncReadyCallback pronto, gpointer dado);
/* NULL quando o motor está desligado: a barrinha segue sem os lugares */
NvLugares *nv_lugares_resposta (GAsyncResult *resultado, GError **erro);
void       nv_lugar_abrir      (const NvLugar *l);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (NvLugares, nv_lugares_liberar)

G_END_DECLS
