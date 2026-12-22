/* A lista de notas em memória, relida quando a pasta muda por fora.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <glib-object.h>

#include "nv-notes.h"

G_BEGIN_DECLS

#define NV_TYPE_INDEX (nv_index_get_type ())
G_DECLARE_FINAL_TYPE (NvIndex, nv_index, NV, INDEX, GObject)

/* Sinal "changed": a lista foi relida. */
NvIndex       *nv_index_get     (void);
const NvNotes *nv_index_notes   (NvIndex *self);
/* Reler já, depois de uma mudança nossa. */
void           nv_index_refresh (NvIndex *self);

G_END_DECLS
