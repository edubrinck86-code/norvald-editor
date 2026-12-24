/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include <glib.h>

#include "nv-traco.h"

static int
numeros (const char **p, double *n, int quantos)
{
	for (int i = 0; i < quantos; i++) {
		char *fim;

		while (**p == ' ' || **p == ',')
			(*p)++;
		n[i] = g_ascii_strtod (*p, &fim);
		if (fim == *p)
			return i;
		*p = fim;
	}
	return quantos;
}

void
nv_traco_desenhar (cairo_t *cr, const char *caminho, double lado)
{
	const char *p = caminho;
	char passo = 0;

	cairo_save (cr);
	cairo_scale (cr, lado / 24, lado / 24);
	cairo_set_line_width (cr, 1.6);
	cairo_set_line_cap (cr, CAIRO_LINE_CAP_ROUND);
	cairo_set_line_join (cr, CAIRO_LINE_JOIN_ROUND);
	while (*p) {
		double n[6] = { 0 }, x = 0, y = 0;
		int quantos;

		if (*p == ' ') {
			p++;
			continue;
		}
		if (g_ascii_isalpha (*p))
			passo = *p++;
		if (passo == 'z') {
			cairo_close_path (cr);
			continue;
		}
		quantos = strchr ("Cc", passo) ? 6 : strchr ("O", passo) ? 3 : strchr ("HhVv", passo) ? 1 : 2;
		if (numeros (&p, n, quantos) < quantos)
			break;
		if (cairo_has_current_point (cr))
			cairo_get_current_point (cr, &x, &y);
		switch (passo) {
		case 'M': cairo_move_to (cr, n[0], n[1]); passo = 'L'; break;
		case 'm': cairo_rel_move_to (cr, n[0], n[1]); passo = 'l'; break;
		case 'L': cairo_line_to (cr, n[0], n[1]); break;
		case 'l': cairo_rel_line_to (cr, n[0], n[1]); break;
		case 'H': cairo_line_to (cr, n[0], y); break;
		case 'h': cairo_rel_line_to (cr, n[0], 0); break;
		case 'V': cairo_line_to (cr, x, n[0]); break;
		case 'v': cairo_rel_line_to (cr, 0, n[0]); break;
		case 'C': cairo_curve_to (cr, n[0], n[1], n[2], n[3], n[4], n[5]); break;
		case 'c': cairo_rel_curve_to (cr, n[0], n[1], n[2], n[3], n[4], n[5]); break;
		case 'O': cairo_new_sub_path (cr); cairo_arc (cr, n[0], n[1], n[2], 0, 2 * G_PI); cairo_close_path (cr); break;
		default: cairo_new_path (cr); cairo_restore (cr); return;
		}
	}
	cairo_stroke (cr);
	cairo_restore (cr);
}
