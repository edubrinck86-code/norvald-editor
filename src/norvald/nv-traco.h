/* Os ícones de traço da barrinha, desenhados na cor do texto. O mesmo arquivo no Leitor e no Editor.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#include <cairo.h>

/* o caminho usa a escrita do SVG (M m L l H h V v C c z) numa caixa de 24; "O x y r" é um círculo */
#define NV_TRACO_ANOTAR "M5 19c6-1 11-6 14-14-8 2-13 7-14 14zM5 19l7-7"
#define NV_TRACO_COPIAR "M9 9h10v11H9zM15 9V4H5v11h4"
#define NV_TRACO_CITAR  "M5 15c3 0 4-2 4-5V7H5v5h4M14 15c3 0 4-2 4-5V7h-4v5h4"
#define NV_TRACO_TIRAR  "M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13"
#define NV_TRACO_FIOS   "M4 12c7 0 6-6 13-6M4 12c7 0 6 6 13 6O4 12 1.6O19 6 1.8O19 18 1.8"

void nv_traco_desenhar (cairo_t *cr, const char *caminho, double lado);
