// SPDX-License-Identifier: MIT
// O md4c não diz onde cada bloco está; os intervalos saem dos textos e das linhas vizinhas.
#include "internal.hpp"

#include <algorithm>

namespace nv::md::detail {

std::uint32_t line_start(const std::string& text, std::uint32_t pos) {
  while (pos > 0 && text[pos - 1] != '\n') pos--;
  return pos;
}

std::uint32_t line_end(const std::string& text, std::uint32_t pos) {
  while (pos < text.size() && text[pos] != '\n') pos++;
  if (pos > 0 && pos <= text.size() && text[pos - 1] == '\r') pos--;
  return pos;
}

namespace {

void widen(Range& r, const Range& other) {
  if (other.empty()) return;
  if (r.empty()) {
    r = other;
    return;
  }
  r.start = std::min(r.start, other.start);
  r.end = std::max(r.end, other.end);
}

std::uint32_t next_line(const std::string& t, std::uint32_t end) {
  while (end < t.size() && t[end] != '\n') end++;
  return end < t.size() ? end + 1 : end;
}

// A linha sem os prefixos de citação e lista.
std::string_view stripped(const std::string& t, std::uint32_t start) {
  std::uint32_t end = line_end(t, start);
  while (start < end && (t[start] == ' ' || t[start] == '>' || t[start] == '\t')) start++;
  return std::string_view(t).substr(start, end - start);
}

bool is_fence(std::string_view s) {
  return s.substr(0, 3) == "```" || s.substr(0, 3) == "~~~";
}

bool is_underline(std::string_view s, const char* set) {
  return !s.empty() && s.find_first_not_of(set) == std::string_view::npos;
}

// De baixo para cima: o que o conteúdo já diz.
void from_content(const std::string& t, Block& b) {
  for (Block& c : b.children) {
    from_content(t, c);
    widen(b.range, c.range);
  }
  for (const Run& r : b.runs) widen(b.range, r.range);
  if (b.range.empty()) return;
  b.range.start = line_start(t, b.range.start);
  std::uint32_t last = b.range.end - 1;
  if (t[last] == '\n' && last > b.range.start) last--;
  b.range.end = std::max(line_end(t, last), b.range.start + 1);
}

// De cima para baixo: quem não tem texto fica na primeira linha com algo depois do vizinho.
void fill(const std::string& t, Block& b, std::uint32_t& cursor) {
  if (b.range.empty() && b.children.empty()) {
    std::uint32_t p = cursor;
    while (p < t.size()) {
      std::uint32_t e = line_end(t, p);
      std::string_view raw = std::string_view(t).substr(p, e - p);
      if (raw.find_first_not_of(" \t\r>") != std::string_view::npos) {
        b.range = {p, e};
        break;
      }
      p = next_line(t, e);
    }
  }

  if (b.type == BlockType::CodeBlock && !b.range.empty()) {
    if (b.range.start > 0 && !is_fence(stripped(t, b.range.start))) {
      std::uint32_t prev = line_start(t, b.range.start - 1);
      if (prev >= cursor && is_fence(stripped(t, prev))) b.range.start = prev;
    }
    std::uint32_t after = next_line(t, b.range.end);
    bool starts_with_fence = is_fence(stripped(t, b.range.start));
    if (starts_with_fence && after < t.size() && is_fence(stripped(t, after))) b.range.end = line_end(t, after);
  }
  // as linhas $$ de uma fórmula não têm texto
  if (b.type == BlockType::Paragraph && !b.range.empty() &&
      std::any_of(b.runs.begin(), b.runs.end(), [](const Run& r) { return (r.style & kMath) != 0; })) {
    if (b.range.start > 0 && stripped(t, b.range.start).substr(0, 2) != "$$") {
      std::uint32_t prev = line_start(t, b.range.start - 1);
      if (prev >= cursor && stripped(t, prev).substr(0, 2) == "$$") b.range.start = prev;
    }
    std::uint32_t after = next_line(t, b.range.end);
    if (after < t.size() && stripped(t, after).substr(0, 2) == "$$") b.range.end = line_end(t, after);
  }
  if (b.type == BlockType::Heading && !b.range.empty()) {
    std::uint32_t after = next_line(t, b.range.end);
    if (after < t.size() && stripped(t, b.range.start).substr(0, 1) != "#" && is_underline(stripped(t, after), "=- "))
      b.range.end = line_end(t, after);
  }
  if (b.type == BlockType::Table && !b.range.empty()) {
    std::uint32_t after = next_line(t, b.range.end);
    if (b.children.size() == 1 && after < t.size() && is_underline(stripped(t, after), "|-: "))
      b.range.end = line_end(t, after);
  }

  std::uint32_t inner = b.range.empty() ? cursor : b.range.start;
  for (Block& c : b.children) fill(t, c, inner);
  if (!b.children.empty()) {
    widen(b.range, b.children.front().range);
    widen(b.range, b.children.back().range);
  }
  if (!b.range.empty()) cursor = next_line(t, b.range.end);
}

}  // namespace

void assign_ranges(const std::string& text, Block& root) {
  for (Block& c : root.children) from_content(text, c);
  std::uint32_t cursor = 0;
  for (Block& c : root.children) fill(text, c, cursor);
  root.range = {0, static_cast<std::uint32_t>(text.size())};
}

}  // namespace nv::md::detail
