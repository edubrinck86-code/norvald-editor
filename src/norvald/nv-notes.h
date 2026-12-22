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

NvNotes    *nv_notes_scan       (const char *root);
void        nv_notes_free       (NvNotes *notes);
/* Etiquetas de todas as notas, sem repetir, em ordem. */
GPtrArray  *nv_notes_tags       (const NvNotes *notes);
gboolean    nv_note_has_tag     (const NvNote *note,
                                 const char   *tag);
/* Regrava o cabeçalho sem mudar a data da nota. */
gboolean    nv_notes_set_pinned (const char *path,
                                 gboolean    pinned,
                                 GError    **error);
/* `folded_query` já passado por nv_fold(). */
gboolean    nv_note_matches     (const NvNote *note,
                                 const char   *folded_query);
/* Nota que [[alvo]] aponta, preferindo a pasta `near_dir`. */
const NvNote *nv_notes_resolve  (const NvNotes *notes,
                                 const char    *target,
                                 const char    *near_dir);
/* Notas que citam `name` com [[name]] ou [[name#…]]. */
GPtrArray  *nv_notes_backlinks  (const NvNotes *notes,
                                 const char    *path);
char       *nv_notes_create     (const char *dir,
                                 const char *title,
                                 GError    **error);
char       *nv_notes_create_notebook (const char *root,
                                      const char *title,
                                      GError    **error);
char       *nv_notes_rename     (const char *path,
                                 const char *title,
                                 GError    **error);
char       *nv_notes_move       (const char *path,
                                 const char *dir,
                                 GError    **error);
/* Vai para a Lixeira do sistema; voltar é com nv-trash. */
gboolean    nv_notes_trash      (const char *path,
                                 GError    **error);

/* O texto de uma nota da pasta `dir` com os [[ ]] que apontam para `old_path`
 * passando a dizer `new_name`; NULL se nenhum aponta. O resto fica byte a byte. */
char       *nv_notes_relink     (const NvNotes *notes,
                                 const char    *content,
                                 const char    *dir,
                                 const char    *old_path,
                                 const char    *new_name);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (NvNotes, nv_notes_free)

G_END_DECLS
