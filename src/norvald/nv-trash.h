/* As notas desta pasta que estão na Lixeira do sistema (especificação freedesktop).
 * Lida direto do disco: não depende do gvfs.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct
{
  char *path;     /* onde estava */
  char *file;     /* onde está, dentro da Lixeira */
  char *info;     /* o .trashinfo */
  char *deleted;  /* "2026-12-22T10:00:00" */
} NvTrashed;

/* Só os .md que saíram de dentro de `root`; o mais recente primeiro. */
GPtrArray *nv_trash_list    (const char       *root);
/* Nunca passa por cima de um arquivo que exista. */
gboolean   nv_trash_restore (const NvTrashed  *item,
                             GError          **error);
/* A última cópia apagada de `path`. */
gboolean   nv_trash_undo    (const char       *root,
                             const char       *path,
                             GError          **error);
/* Apaga de vez. */
gboolean   nv_trash_purge   (const NvTrashed  *item,
                             GError          **error);

G_END_DECLS
