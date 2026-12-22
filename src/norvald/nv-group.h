/* O grupo de uma nota na lista: Fixadas, Hoje, Ontem, 7 dias ou o mês.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

char *nv_date_group (GDateTime *then,
                     GDateTime *now,
                     gboolean   pinned);

G_END_DECLS
