// SPDX-License-Identifier: MIT
// Interface C sobre a árvore C++.
#include "nv_md.h"
#include "nv_md.hpp"

#include <cstdlib>
#include <cstring>
#include <new>

struct nv_md_doc {
  nv::md::Document doc;
};

namespace {

const nv::md::Block& cpp(const nv_md_block* b) {
  return *reinterpret_cast<const nv::md::Block*>(b);
}

const nv_md_block* c(const nv::md::Block& b) {
  return reinterpret_cast<const nv_md_block*>(&b);
}

}  // namespace

extern "C" {

nv_md_doc* nv_md_parse(const char* utf8, size_t len) {
  try {
    return new nv_md_doc{nv::md::parse(std::string_view(utf8 ? utf8 : "", utf8 ? len : 0))};
  } catch (const std::bad_alloc&) {
    return new nv_md_doc{};
  }
}

void nv_md_free(nv_md_doc* doc) {
  delete doc;
}

const nv_md_block* nv_md_root(const nv_md_doc* doc) {
  return c(doc->doc.root);
}

void nv_md_block_get(const nv_md_block* block, nv_md_block_info* out) {
  const nv::md::Block& b = cpp(block);
  out->type = static_cast<nv_md_block_type>(b.type);
  out->level = b.level;
  out->align = static_cast<nv_md_align>(b.align);
  out->header = b.header;
  out->task = static_cast<nv_md_task>(b.task);
  out->task_mark = b.task_mark;
  out->callout = static_cast<nv_md_callout>(b.callout);
  out->folded = b.folded;
  out->info = b.info.c_str();
  out->literal = b.literal.c_str();
  out->start = b.range.start;
  out->end = b.range.end;
  out->n_runs = b.runs.size();
  out->n_children = b.children.size();
}

const nv_md_block* nv_md_block_child(const nv_md_block* block, size_t index) {
  return c(cpp(block).children.at(index));
}

void nv_md_block_run(const nv_md_block* block, size_t index, nv_md_run* out) {
  const nv::md::Run& r = cpp(block).runs.at(index);
  *out = {static_cast<nv_md_run_kind>(r.kind), r.style,       r.text.c_str(), r.target.c_str(),
          r.anchor.c_str(),                    r.range.start, r.range.end, r.citation};
}

size_t nv_md_n_headings(const nv_md_doc* doc) {
  return doc->doc.headings.size();
}

void nv_md_get_heading(const nv_md_doc* doc, size_t index, nv_md_heading* out) {
  const nv::md::Heading& h = doc->doc.headings.at(index);
  *out = {h.level, h.text.c_str(), h.range.start, h.range.end};
}

size_t nv_md_n_links(const nv_md_doc* doc) {
  return doc->doc.links.size();
}

void nv_md_get_link(const nv_md_doc* doc, size_t index, nv_md_run* out) {
  const nv::md::Link& l = doc->doc.links.at(index);
  *out = {static_cast<nv_md_run_kind>(l.kind), 0, "", l.target.c_str(), l.anchor.c_str(), l.range.start,
          l.range.end, l.citation};
}

int nv_md_block_at(const nv_md_doc* doc, uint32_t offset) {
  return nv::md::block_at(doc->doc, offset);
}

int nv_md_truncated(const nv_md_doc* doc) {
  return doc->doc.truncated;
}

char* nv_md_math_to_text(const char* latex) {
  return strdup(nv::md::math_to_text(latex ? latex : "").c_str());
}

void nv_md_string_free(char* text) {
  free(text);
}

}  // extern "C"
