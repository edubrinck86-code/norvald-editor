// SPDX-License-Identifier: MIT
// Pré-passagem por linhas: cabeçalho, rodapés e :::details.
#include "internal.hpp"

namespace nv::md::detail {
namespace {

std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
    s.remove_suffix(1);
  return s;
}

void blank(std::string& text, std::size_t from, std::size_t to) {
  for (std::size_t i = from; i < to && i < text.size(); i++)
    if (text[i] != '\n' && text[i] != '\r') text[i] = ' ';
}

struct Line {
  std::size_t start = 0, end = 0, next = 0;
};

Line line_at(std::string_view s, std::size_t pos) {
  Line l;
  l.start = pos;
  std::size_t nl = s.find('\n', pos);
  l.next = nl == std::string_view::npos ? s.size() : nl + 1;
  l.end = nl == std::string_view::npos ? s.size() : nl;
  if (l.end > l.start && s[l.end - 1] == '\r') l.end--;
  return l;
}

}  // namespace

Source prepare(std::string_view original) {
  Source src;
  src.original.assign(original);
  src.text.assign(original);
  std::size_t pos = 0;

  if (original.substr(0, 3) == "\xEF\xBB\xBF") {
    blank(src.text, 0, 3);
    pos = 3;
  }

  Line first = line_at(original, pos);
  if (trim(original.substr(first.start, first.end - first.start)) == "---") {
    for (std::size_t p = first.next; p < original.size();) {
      Line l = line_at(original, p);
      std::string_view t = trim(original.substr(l.start, l.end - l.start));
      if (t == "---" || t == "...") {
        blank(src.text, 0, l.end);
        src.front_matter = {0, static_cast<std::uint32_t>(l.next)};
        pos = l.next;
        break;
      }
      p = l.next;
    }
  }

  std::string fence;
  std::vector<Fold> open;
  while (pos < original.size()) {
    Line l = line_at(original, pos);
    std::string_view raw = original.substr(l.start, l.end - l.start);
    std::string_view t = trim(raw);
    std::size_t indent = raw.find_first_not_of(' ');

    if (!fence.empty()) {
      if (t.substr(0, fence.size()) == fence && t.find_first_not_of(fence[0]) == std::string_view::npos)
        fence.clear();
    } else if (t.substr(0, 3) == "```" || t.substr(0, 3) == "~~~") {
      std::size_t n = t.find_first_not_of(t[0]);
      fence.assign(t.substr(0, n == std::string_view::npos ? t.size() : n));
    } else if (indent != std::string_view::npos && indent < 4) {
      if (t.substr(0, 10) == ":::details") {
        Fold f;
        f.start = static_cast<std::uint32_t>(l.start);
        std::string_view title = trim(t.substr(10));
        if (!title.empty()) {
          std::size_t at = static_cast<std::size_t>(title.data() - original.data());
          f.title = {static_cast<std::uint32_t>(at), static_cast<std::uint32_t>(at + title.size())};
        }
        open.push_back(f);
        blank(src.text, l.start, l.end);
      } else if (t == ":::" && !open.empty()) {
        Fold f = open.back();
        open.pop_back();
        f.end = static_cast<std::uint32_t>(l.start);
        src.folds.push_back(f);
        blank(src.text, l.start, l.end);
      } else if (t.substr(0, 2) == "[^") {
        std::size_t close = t.find("]:");
        if (close != std::string_view::npos && close > 2 && close < 80) {
          FootnoteDef def;
          def.label.assign(t.substr(2, close - 2));
          std::string_view body = trim(t.substr(close + 2));
          std::size_t at = static_cast<std::size_t>((body.empty() ? t.data() : body.data()) - original.data());
          def.body = {static_cast<std::uint32_t>(at), static_cast<std::uint32_t>(at + body.size())};
          def.line = static_cast<std::uint32_t>(l.start);
          src.footnotes.push_back(def);
          blank(src.text, l.start, l.end);
        }
      }
    }
    pos = l.next;
  }
  // :::details sem fecho vai até o fim do arquivo.
  while (!open.empty()) {
    Fold f = open.back();
    open.pop_back();
    f.end = static_cast<std::uint32_t>(original.size());
    src.folds.push_back(f);
  }
  return src;
}

}  // namespace nv::md::detail
