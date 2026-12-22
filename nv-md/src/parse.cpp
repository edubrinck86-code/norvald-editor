// SPDX-License-Identifier: MIT
// Monta o documento: pré-passagem, árvore, intervalos, extensões, listas de títulos e ligações.
#include "internal.hpp"

#include <algorithm>

namespace nv::md {
namespace {

using detail::Counters;
using detail::Fold;
using detail::Source;

// Trechos de uma linha solta (título de :::details, corpo de rodapé).
std::vector<Run> inline_runs(const Source& src, Range r, const Limits& limits, Counters& counters,
                             bool& truncated) {
  std::vector<Run> out;
  if (r.empty()) return out;
  Block holder;
  detail::build_tree(src.original, r.start, r.end, holder, limits, counters, truncated);
  std::vector<const Block*> todo = {&holder};
  while (!todo.empty()) {
    const Block* b = todo.back();
    todo.pop_back();
    out.insert(out.end(), b->runs.begin(), b->runs.end());
    for (auto it = b->children.rbegin(); it != b->children.rend(); ++it) todo.push_back(&*it);
  }
  detail::extend_runs(out);
  return out;
}

void collect(const Block& b, Document& doc) {
  if (b.type == BlockType::Heading) doc.headings.push_back({b.level, plain_text(b.runs), b.range});
  for (const Run& r : b.runs)
    if (r.kind == RunKind::Link || r.kind == RunKind::WikiLink || r.kind == RunKind::Tag ||
        r.kind == RunKind::FootnoteRef || r.kind == RunKind::Image) {
      if (!doc.links.empty()) {
        Link& p = doc.links.back();
        if (p.kind == r.kind && p.target == r.target && p.anchor == r.anchor && p.range.end >= r.range.start &&
            p.range.start <= r.range.start)
          continue;
      }
      doc.links.push_back({r.kind, r.target, r.anchor, r.range, r.citation});
    }
  for (const Block& c : b.children) collect(c, doc);
}

void fold(Document& doc, const Source& src, const Limits& limits, Counters& counters) {
  std::vector<Fold> folds = src.folds;
  // os de dentro primeiro
  std::sort(folds.begin(), folds.end(), [](const Fold& a, const Fold& b) { return a.end - a.start < b.end - b.start; });
  if (folds.size() > 200) {
    folds.resize(200);
    doc.truncated = true;
  }
  auto& top = doc.root.children;
  for (const Fold& f : folds) {
    Block d;
    d.type = BlockType::Details;
    d.folded = true;
    d.range = {f.start, f.end};
    std::uint32_t end = f.end;
    while (end < src.original.size() && src.original[end] != '\n' && src.original[end] != '\r') end++;
    d.range.end = end;
    d.runs = inline_runs(src, f.title, limits, counters, doc.truncated);
    if (d.runs.empty()) {
      Run r;
      r.text = "Detalhes";
      d.runs.push_back(r);
    }
    auto first = std::find_if(top.begin(), top.end(), [&](const Block& b) { return b.range.start > f.start; });
    auto last = std::find_if(first, top.end(), [&](const Block& b) { return b.range.start >= f.end; });
    d.children.assign(std::make_move_iterator(first), std::make_move_iterator(last));
    auto at = top.erase(first, last);
    top.insert(at, std::move(d));
  }
}

}  // namespace

std::string plain_text(const std::vector<Run>& runs) {
  std::string out;
  for (const Run& r : runs) {
    if (r.kind == RunKind::SoftBreak || r.kind == RunKind::HardBreak)
      out += ' ';
    else
      out += r.text;
  }
  return out;
}

Document parse(std::string_view utf8, const Limits& limits) {
  Document doc;
  doc.root.type = BlockType::Document;
  if (utf8.size() > limits.max_bytes) {
    std::size_t cut = utf8.rfind('\n', limits.max_bytes);
    utf8 = utf8.substr(0, cut == std::string_view::npos ? limits.max_bytes : cut + 1);
    doc.truncated = true;
  }

  Source src = detail::prepare(utf8);
  doc.front_matter = src.front_matter;
  Counters counters;
  detail::build_tree(src.text, 0, static_cast<std::uint32_t>(src.text.size()), doc.root, limits, counters,
                     doc.truncated);
  detail::assign_ranges(src.text, doc.root);
  detail::extend_blocks(doc.root);
  if (!src.folds.empty()) fold(doc, src, limits, counters);

  if (!src.footnotes.empty()) {
    Block list;
    list.type = BlockType::FootnoteList;
    std::size_t n = std::min<std::size_t>(src.footnotes.size(), 500);
    if (n < src.footnotes.size()) doc.truncated = true;
    for (std::size_t i = 0; i < n; i++) {
      const auto& def = src.footnotes[i];
      Block f;
      f.type = BlockType::Footnote;
      f.info = def.label;
      f.runs = inline_runs(src, def.body, limits, counters, doc.truncated);
      f.range = {def.line, std::max(def.body.end, def.line + 1)};
      list.children.push_back(std::move(f));
    }
    list.range = {list.children.front().range.start, list.children.back().range.end};
    doc.root.children.push_back(std::move(list));
  }

  collect(doc.root, doc);
  return doc;
}

int block_at(const Document& doc, std::uint32_t offset) {
  const auto& top = doc.root.children;
  if (top.empty()) return -1;
  int found = 0;
  for (std::size_t i = 0; i < top.size(); i++) {
    // a lista de rodapés vai para o fim, mas as linhas dela podem estar no meio
    if (top[i].type == BlockType::FootnoteList) continue;
    if (top[i].range.start <= offset) found = static_cast<int>(i);
  }
  return found;
}

bool toggle_task(std::string& utf8, std::uint32_t task_mark) {
  if (task_mark == 0 || task_mark + 1 >= utf8.size() || utf8[task_mark - 1] != '[' || utf8[task_mark + 1] != ']')
    return false;
  char& c = utf8[task_mark];
  if (c == ' ')
    c = 'x';
  else if (c == 'x' || c == 'X')
    c = ' ';
  else
    return false;
  return true;
}

}  // namespace nv::md
