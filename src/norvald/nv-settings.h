/* Ajustes nossos: a pasta das notas e o índice aberto ou não.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define NV_SETTINGS_ID "br.com.norvald.editor"

GSettings  *nv_settings          (void);
const char *nv_settings_notes_dir (void);
gboolean    nv_settings_is_note  (GFile *file);

G_END_DECLS
