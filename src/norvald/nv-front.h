/* Cabeçalho YAML da nota ("chave: valor"), mexendo só na linha pedida.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

char *nv_front_get (const char *content,
                    const char *key);
/* `value` NULL tira a chave (e o cabeçalho, se ficar vazio). O resto fica byte a byte. */
char *nv_front_set (const char *content,
                    const char *key,
                    const char *value);

G_END_DECLS
