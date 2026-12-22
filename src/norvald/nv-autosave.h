/* Notas salvam sozinhas; os outros arquivos seguem o comportamento original.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "editor-document.h"

G_BEGIN_DECLS

void     nv_autosave_attach (EditorDocument *document);
/* Salva já, se for nota alterada; TRUE quando ela cuidou disso. */
gboolean nv_autosave_flush  (EditorDocument *document);

G_END_DECLS
