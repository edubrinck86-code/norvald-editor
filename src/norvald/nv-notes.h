/* As notas são arquivos .md numa pasta; caderno = subpasta. Só GIO e nv-md.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct
{
  char   *path;
  char   *notebook;  /* subpasta relativa; "" é a raiz */
  char   *name;      /* sem a extensão */
  char   *snippet;
  char   *content;
  char   *folded;    /* nome e conteúdo sem acento, para busca */
  gint64  mtime;
  gboolean   pinned;  /* "fixada: sim" no cabeçalho */
  gboolean   ai;      /* "origem: ia" no cabeçalho */
  GPtrArray *tags;    /* char*, com o "#" */
} NvNote;

typedef struct
{
  GPtrArray *notes;      /* NvNote, da mais recente para a mais antiga */
  GPtrArray *notebooks;  /* char*, caminhos relativos em ordem */
  char      *root;
} NvNotes;

/* Vai para a Lixeira do sistema; voltar é com nv-trash. */
gboolean    nv_notes_trash      (const char *path,
                                 GError    **error);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (NvNotes, nv_notes_free)

G_END_DECLS
