/* SPDX-License-Identifier: MIT
 * Interface C fina sobre nv_md.hpp. Os valores dos enum são os mesmos do C++.
 * Ponteiros devolvidos valem até nv_md_free(). */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NV_MD_INTERFACE_VERSION 1

typedef enum {
  NV_MD_DOCUMENT, NV_MD_PARAGRAPH, NV_MD_HEADING, NV_MD_QUOTE, NV_MD_CALLOUT, NV_MD_BULLET_LIST,
  NV_MD_ORDERED_LIST, NV_MD_LIST_ITEM, NV_MD_CODE_BLOCK, NV_MD_MATH_BLOCK, NV_MD_RULE, NV_MD_TABLE,
  NV_MD_TABLE_ROW, NV_MD_TABLE_CELL, NV_MD_DETAILS, NV_MD_IMAGE, NV_MD_FOOTNOTE_LIST, NV_MD_FOOTNOTE
} nv_md_block_type;

typedef enum {
  NV_MD_TEXT, NV_MD_SOFT_BREAK, NV_MD_HARD_BREAK, NV_MD_LINK, NV_MD_WIKILINK, NV_MD_TAG,
  NV_MD_FOOTNOTE_REF, NV_MD_INLINE_IMAGE
} nv_md_run_kind;

enum {
  NV_MD_BOLD = 1, NV_MD_ITALIC = 2, NV_MD_STRIKE = 4, NV_MD_CODE = 8, NV_MD_HIGHLIGHT = 16,
  NV_MD_MATH = 32, NV_MD_UNDERLINE = 64
};

typedef enum { NV_MD_ALIGN_DEFAULT, NV_MD_ALIGN_LEFT, NV_MD_ALIGN_CENTER, NV_MD_ALIGN_RIGHT } nv_md_align;
typedef enum { NV_MD_TASK_NONE, NV_MD_TASK_OPEN, NV_MD_TASK_DONE } nv_md_task;
typedef enum {
  NV_MD_CALLOUT_NONE, NV_MD_CALLOUT_NOTA, NV_MD_CALLOUT_DICA, NV_MD_CALLOUT_IMPORTANTE,
  NV_MD_CALLOUT_AVISO, NV_MD_CALLOUT_PERIGO
} nv_md_callout;

typedef struct nv_md_doc nv_md_doc;
typedef struct nv_md_block nv_md_block;

typedef struct {
  nv_md_block_type type;
  int level;
  nv_md_align align;
  int header;
  nv_md_task task;
  uint32_t task_mark;
  nv_md_callout callout;
  int folded;
  const char *info;
  const char *literal;
  uint32_t start, end;
  size_t n_runs, n_children;
} nv_md_block_info;

typedef struct {
  nv_md_run_kind kind;
  unsigned style;
  const char *text;
  const char *target;
  const char *anchor;
  uint32_t start, end;
  int citation; /* ligação norvald:// (citação do motor) */
} nv_md_run;

typedef struct {
  int level;
  const char *text;
  uint32_t start, end;
} nv_md_heading;

nv_md_doc *nv_md_parse(const char *utf8, size_t len);
void nv_md_free(nv_md_doc *doc);

const nv_md_block *nv_md_root(const nv_md_doc *doc);
void nv_md_block_get(const nv_md_block *block, nv_md_block_info *out);
const nv_md_block *nv_md_block_child(const nv_md_block *block, size_t index);
void nv_md_block_run(const nv_md_block *block, size_t index, nv_md_run *out);

size_t nv_md_n_headings(const nv_md_doc *doc);
void nv_md_get_heading(const nv_md_doc *doc, size_t index, nv_md_heading *out);
size_t nv_md_n_links(const nv_md_doc *doc);
void nv_md_get_link(const nv_md_doc *doc, size_t index, nv_md_run *out);

int nv_md_block_at(const nv_md_doc *doc, uint32_t offset);
int nv_md_truncated(const nv_md_doc *doc);

/* Fórmula simples para Unicode; libere com nv_md_string_free(). */
char *nv_md_math_to_text(const char *latex);
void nv_md_string_free(char *text);

#ifdef __cplusplus
}
#endif
