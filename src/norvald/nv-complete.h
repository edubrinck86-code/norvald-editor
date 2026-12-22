/* Completar [[nota]] e [[nota#título]] ao digitar.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gtksourceview/gtksource.h>

#include "editor-document.h"

G_BEGIN_DECLS

void nv_complete_attach (GtkTextView    *view,
                         EditorDocument *document);

G_END_DECLS
