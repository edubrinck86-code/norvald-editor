// SPDX-License-Identifier: MIT
// Ligação com o md4c: eventos viram a árvore neutra.
#include "internal.hpp"

#include <md4c.h>

#include <algorithm>
#include <cstdlib>

namespace nv::md::detail {
namespace {

struct OpenLink {
  RunKind kind;
  std::string target, anchor;
};

struct Builder {
  const char* base = nullptr;
  std::size_t size = 0;
  std::uint32_t offset = 0;  // posição de base no texto inteiro
  const Limits* limits = nullptr;
  Counters* counters = nullptr;
  bool* truncated = nullptr;

  std::vector<Block*> stack;
  std::vector<int> skipped;  // blocos além do limite: 1 = ignorado
  std::vector<OpenLink> links;
  bool implicit_paragraph = false;
  bool header_row = false;
  int bold = 0, italic = 0, strike = 0, code = 0, math = 0, underline = 0, image = 0;
  std::uint32_t last_end = 0;

  bool position(const char* p, std::uint32_t& out) const {
    auto a = reinterpret_cast<std::uintptr_t>(p);
    auto b = reinterpret_cast<std::uintptr_t>(base);
    if (a < b || a >= b + size) return false;
    out = offset + static_cast<std::uint32_t>(a - b);
    return true;
  }

  std::uint16_t style() const {
    std::uint16_t s = 0;
    if (bold) s |= kBold;
    if (italic) s |= kItalic;
    if (strike) s |= kStrike;
    if (code) s |= kCode;
    if (math) s |= kMath;
    if (underline) s |= kUnderline;
    return s;
  }

  Block& top() { return *stack.back(); }

  void close_implicit() {
    if (implicit_paragraph) {
      stack.pop_back();
      implicit_paragraph = false;
    }
  }

  // Devolve nullptr quando um limite manda achatar: o conteúdo cai no bloco atual.
  Block* open(BlockType type) {
    close_implicit();
    if (static_cast<int>(stack.size()) > limits->max_depth || counters->blocks >= limits->max_blocks) {
      *truncated = true;
      skipped.push_back(1);
      return nullptr;
    }
    skipped.push_back(0);
    counters->blocks++;
    top().children.emplace_back();
    Block& b = top().children.back();
    b.type = type;
    stack.push_back(&b);
    return &b;
  }

  void close() {
    close_implicit();
    if (skipped.empty()) return;
    bool ignored = skipped.back() != 0;
    skipped.pop_back();
    if (!ignored) stack.pop_back();
  }

  // Texto solto em item de lista vira um parágrafo, para o desenhista ter uma forma só.
  Block& text_block() {
    BlockType t = top().type;
    bool holds_runs = t == BlockType::Paragraph || t == BlockType::Heading || t == BlockType::TableCell ||
                      t == BlockType::CodeBlock;
    if (!holds_runs && counters->blocks < limits->max_blocks) {
      counters->blocks++;
      top().children.emplace_back();
      Block& p = top().children.back();
      p.type = BlockType::Paragraph;
      stack.push_back(&p);
      implicit_paragraph = true;
    }
    return top();
  }

  void add_run(Run run) {
    if (counters->runs >= limits->max_runs) {
      *truncated = true;
      return;
    }
    counters->runs++;
    text_block().runs.push_back(std::move(run));
  }
};

std::string attribute(const MD_ATTRIBUTE& a) {
  return a.text ? std::string(a.text, a.size) : std::string();
}

void utf8_append(std::string& out, unsigned long cp) {
  if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

std::string entity(const std::string& e) {
  struct Named { const char* name; const char* value; };
  static constexpr Named table[] = {
    {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"},
    {"&nbsp;", "\xC2\xA0"}, {"&mdash;", "\xE2\x80\x94"}, {"&ndash;", "\xE2\x80\x93"},
    {"&hellip;", "\xE2\x80\xA6"}, {"&copy;", "\xC2\xA9"}};
  for (const auto& n : table)
    if (e == n.name) return n.value;
  if (e.size() > 3 && e[1] == '#') {
    bool hex = e[2] == 'x' || e[2] == 'X';
    std::string out;
    utf8_append(out, std::strtoul(e.c_str() + (hex ? 3 : 2), nullptr, hex ? 16 : 10));
    return out;
  }
  return e;
}

int enter_block(MD_BLOCKTYPE type, void* detail, void* user) {
  auto& b = *static_cast<Builder*>(user);
  switch (type) {
    case MD_BLOCK_DOC:
    case MD_BLOCK_HTML:
    case MD_BLOCK_TBODY:
      break;
    case MD_BLOCK_THEAD: b.header_row = true; break;
    case MD_BLOCK_QUOTE: b.open(BlockType::Quote); break;
    case MD_BLOCK_UL: b.open(BlockType::BulletList); break;
    case MD_BLOCK_OL:
      if (Block* k = b.open(BlockType::OrderedList))
        k->level = static_cast<int>(static_cast<MD_BLOCK_OL_DETAIL*>(detail)->start);
      break;
    case MD_BLOCK_LI: {
      auto* d = static_cast<MD_BLOCK_LI_DETAIL*>(detail);
      Block* k = b.open(BlockType::ListItem);
      if (k && d->is_task) {
        k->task = d->task_mark == ' ' ? Task::Open : Task::Done;
        k->task_mark = b.offset + static_cast<std::uint32_t>(d->task_mark_offset);
        k->range = {k->task_mark, k->task_mark + 1};
      }
      break;
    }
    case MD_BLOCK_HR: b.open(BlockType::Rule); break;
    case MD_BLOCK_H:
      if (Block* k = b.open(BlockType::Heading))
        k->level = static_cast<int>(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level);
      break;
    case MD_BLOCK_CODE:
      if (Block* k = b.open(BlockType::CodeBlock))
        k->info = attribute(static_cast<MD_BLOCK_CODE_DETAIL*>(detail)->lang);
      break;
    case MD_BLOCK_P: b.open(BlockType::Paragraph); break;
    case MD_BLOCK_TABLE: b.open(BlockType::Table); break;
    case MD_BLOCK_TR: b.open(BlockType::TableRow); break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD: {
      MD_ALIGN a = static_cast<MD_BLOCK_TD_DETAIL*>(detail)->align;
      if (Block* k = b.open(BlockType::TableCell)) {
        k->header = type == MD_BLOCK_TH;
        k->align = a == MD_ALIGN_LEFT     ? Align::Left
                   : a == MD_ALIGN_CENTER ? Align::Center
                   : a == MD_ALIGN_RIGHT  ? Align::Right
                                          : Align::Default;
      }
      break;
    }
  }
  return 0;
}

int leave_block(MD_BLOCKTYPE type, void*, void* user) {
  auto& b = *static_cast<Builder*>(user);
  switch (type) {
    case MD_BLOCK_DOC: b.close_implicit(); break;
    case MD_BLOCK_HTML:
    case MD_BLOCK_TBODY: break;
    case MD_BLOCK_THEAD: b.header_row = false; break;
    default: b.close(); break;
  }
  return 0;
}

int enter_span(MD_SPANTYPE type, void* detail, void* user) {
  auto& b = *static_cast<Builder*>(user);
  switch (type) {
    case MD_SPAN_EM: b.italic++; break;
    case MD_SPAN_STRONG: b.bold++; break;
    case MD_SPAN_DEL: b.strike++; break;
    case MD_SPAN_CODE: b.code++; break;
    case MD_SPAN_U: b.underline++; break;
    case MD_SPAN_LATEXMATH:
    case MD_SPAN_LATEXMATH_DISPLAY: b.math++; break;
    case MD_SPAN_A:
      b.links.push_back({RunKind::Link, attribute(static_cast<MD_SPAN_A_DETAIL*>(detail)->href), ""});
      break;
    case MD_SPAN_IMG:
      if (b.image++ == 0)
        b.links.push_back({RunKind::Image, attribute(static_cast<MD_SPAN_IMG_DETAIL*>(detail)->src), ""});
      break;
    case MD_SPAN_WIKILINK: {
      std::string t = attribute(static_cast<MD_SPAN_WIKILINK_DETAIL*>(detail)->target);
      std::string anchor;
      std::size_t hash = t.find('#');
      if (hash != std::string::npos) {
        anchor = t.substr(hash + 1);
        t.resize(hash);
      }
      b.links.push_back({RunKind::WikiLink, t, anchor});
      break;
    }
  }
  return 0;
}

int leave_span(MD_SPANTYPE type, void*, void* user) {
  auto& b = *static_cast<Builder*>(user);
  switch (type) {
    case MD_SPAN_EM: b.italic--; break;
    case MD_SPAN_STRONG: b.bold--; break;
    case MD_SPAN_DEL: b.strike--; break;
    case MD_SPAN_CODE: b.code--; break;
    case MD_SPAN_U: b.underline--; break;
    case MD_SPAN_LATEXMATH:
    case MD_SPAN_LATEXMATH_DISPLAY: b.math--; break;
    case MD_SPAN_A:
    case MD_SPAN_WIKILINK:
      if (!b.links.empty()) b.links.pop_back();
      break;
    case MD_SPAN_IMG:
      if (--b.image == 0 && !b.links.empty()) {
        // imagem sem texto alternativo ainda precisa existir como trecho
        Block& t = b.text_block();
        if (t.runs.empty() || t.runs.back().kind != RunKind::Image || t.runs.back().target != b.links.back().target) {
          Run r;
          r.kind = RunKind::Image;
          r.target = b.links.back().target;
          r.range = {b.last_end, b.last_end};
          b.add_run(std::move(r));
        }
        b.links.pop_back();
      }
      break;
  }
  return 0;
}

int on_text(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* user) {
  auto& b = *static_cast<Builder*>(user);
  std::uint32_t at = 0;
  bool inside = b.position(text, at);

  if (!b.stack.empty() && b.top().type == BlockType::CodeBlock) {
    Block& k = b.top();
    if (type == MD_TEXT_NULLCHAR)
      k.literal += "\xEF\xBF\xBD";
    else
      k.literal.append(text, size);
    if (inside) {
      if (k.range.empty())
        k.range = {at, at + size};
      else
        k.range.end = std::max(k.range.end, at + size);
    }
    return 0;
  }

  Run r;
  r.style = b.style();
  r.range = inside ? Range{at, at + size} : Range{b.last_end, b.last_end};
  switch (type) {
    case MD_TEXT_BR: r.kind = RunKind::HardBreak; break;
    case MD_TEXT_SOFTBR: r.kind = RunKind::SoftBreak; break;
    case MD_TEXT_NULLCHAR: r.text = "\xEF\xBF\xBD"; break;
    case MD_TEXT_ENTITY: r.text = entity(std::string(text, size)); break;
    default: r.text.assign(text, size); break;
  }
  if (!b.links.empty() && r.kind == RunKind::Text) {
    r.kind = b.links.back().kind;
    r.target = b.links.back().target;
    r.anchor = b.links.back().anchor;
    r.citation = r.kind == RunKind::Link && r.target.rfind("norvald://", 0) == 0;
  }
  if (inside) b.last_end = at + size;

  // O md4c parte o texto em pedaços; pedaços contíguos iguais viram um só.
  Block& t = b.text_block();
  if (!t.runs.empty() && inside) {
    Run& p = t.runs.back();
    if (p.kind == r.kind && p.style == r.style && p.target == r.target && p.anchor == r.anchor &&
        p.range.end == r.range.start && p.kind != RunKind::SoftBreak && p.kind != RunKind::HardBreak &&
        p.text.size() == p.range.end - p.range.start) {
      p.text += r.text;
      p.range.end = r.range.end;
      return 0;
    }
  }
  b.add_run(std::move(r));
  return 0;
}

}  // namespace

void build_tree(const std::string& text, std::uint32_t from, std::uint32_t to, Block& root,
                const Limits& limits, Counters& counters, bool& truncated) {
  Builder b;
  b.base = text.data() + from;
  b.size = to - from;
  b.offset = from;
  b.limits = &limits;
  b.counters = &counters;
  b.truncated = &truncated;
  b.stack.push_back(&root);
  b.last_end = from;

  MD_PARSER parser = {};
  parser.flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_WIKILINKS |
                 MD_FLAG_LATEXMATHSPANS | MD_FLAG_NOHTML | MD_FLAG_PERMISSIVEAUTOLINKS;
  parser.enter_block = enter_block;
  parser.leave_block = leave_block;
  parser.enter_span = enter_span;
  parser.leave_span = leave_span;
  parser.text = on_text;
  if (md_parse(b.base, static_cast<MD_SIZE>(b.size), &parser, &b) != 0) truncated = true;
}

}  // namespace nv::md::detail
