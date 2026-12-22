/* SPDX-License-Identifier: MIT
 * Regras visuais do markdown do Norvald: só papéis e números, nenhuma cor.
 * Os dois desenhistas (GTK e casca) leem daqui para ficarem iguais. Medidas em px lógicos. */
#pragma once

#define NV_MD_FONTE_TEXTO   "IBM Plex Sans"
#define NV_MD_FONTE_MONO    "IBM Plex Mono"
#define NV_MD_FONTE_TITULO  "Libre Caslon Text"  /* só no título 1 */

#define NV_MD_CORPO          15.0
#define NV_MD_ENTRELINHA     1.6
#define NV_MD_MEDIDA_CHARS   72     /* largura confortável de leitura */
#define NV_MD_MEDIDA_PX      680
#define NV_MD_CODIGO         13.0

/* níveis 1 a 6 */
#define NV_MD_TITULO_TAMANHOS  { 28.0, 21.0, 17.0, 15.0, 13.0, 12.5 }
#define NV_MD_TITULO_PESOS     { 400, 650, 650, 650, 650, 600 }
#define NV_MD_TITULO_ACIMA     { 8, 22, 18, 14, 14, 12 }
#define NV_MD_TITULO_ABAIXO    { 12, 8, 6, 4, 4, 4 }

#define NV_MD_ESPACO_BLOCO   12
#define NV_MD_ESPACO_ITEM    4
#define NV_MD_RECUO_LISTA    26
#define NV_MD_RECUO_CITACAO  14
#define NV_MD_BARRA_CITACAO  3
#define NV_MD_CANTO          10
#define NV_MD_MARCA_TAREFA   16

/* Papéis de cor. Cada desenhista mapeia o nome para o token do tema. */
#define NV_MD_PAPEL_TEXTO       "on_surface"
#define NV_MD_PAPEL_TEXTO2      "on_surface_variant"
#define NV_MD_PAPEL_DESTAQUE    "accent"   /* links, [[nota]], tarefa feita */
#define NV_MD_PAPEL_ETIQUETA    "accent"
#define NV_MD_PAPEL_CITACAO     "accent"   /* link norvald://: marcado sobre o cartão */
#define NV_MD_PAPEL_LINHA       "outline_variant"
#define NV_MD_PAPEL_CARTAO      "surface_container"
#define NV_MD_PAPEL_GRIFO       "warning"  /* fundo, a 30% */
#define NV_MD_GRIFO_ALFA        0.30

/* Avisos: barra e título no papel, fundo no mesmo papel a NV_MD_AVISO_ALFA. */
#define NV_MD_AVISO_ALFA        0.11
#define NV_MD_PAPEL_NOTA        "accent"
#define NV_MD_PAPEL_DICA        "success"
#define NV_MD_PAPEL_IMPORTANTE  "tertiary"
#define NV_MD_PAPEL_AVISO       "warning"
#define NV_MD_PAPEL_PERIGO      "error"
