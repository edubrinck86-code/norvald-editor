// SPDX-License-Identifier: MIT
// O que o md4c não faz: ==grifo==, #etiqueta, [^rodapé], avisos, imagem e fórmula em bloco.
#include "internal.hpp"

#include <algorithm>

namespace nv::md::detail {
namespace {

bool plain(const Run& r) {
  return r.kind == RunKind::Text && !(r.style & (kCode | kMath));
}

// Divide o trecho i no byte k do texto. O intervalo acompanha quando texto e fonte têm o mesmo tamanho.
void split(std::vector<Run>& runs, std::size_t i, std::size_t k) {
  Run right = runs[i];
  Run& left = runs[i];
  bool exact = left.text.size() == left.range.end - left.range.start;
  right.text = left.text.substr(k);
  left.text.resize(k);
  if (exact) {
    right.range.start = left.range.start + static_cast<std::uint32_t>(k);
    left.range.end = right.range.start;
  }
  runs.insert(runs.begin() + static_cast<std::ptrdiff_t>(i) + 1, right);
}

void highlights(std::vector<Run>& runs) {
  struct Mark { std::size_t run, at; bool can_open, can_close; };
  std::vector<Mark> marks;
  for (std::size_t i = 0; i < runs.size(); i++) {
    if (!plain(runs[i])) continue;
    const std::string& t = runs[i].text;
    for (std::size_t p = t.find("=="); p != std::string::npos; p = t.find("==", p + 2)) {
      char before = p > 0 ? t[p - 1] : (i > 0 ? 'x' : ' ');
      char after = p + 2 < t.size() ? t[p + 2] : (i + 1 < runs.size() ? 'x' : ' ');
      marks.push_back({i, p, after != ' ', before != ' '});
    }
  }
  std::vector<std::pair<Mark, Mark>> pairs;
  for (std::size_t i = 0; i + 1 < marks.size(); i++) {
    if (!marks[i].can_open || !marks[i + 1].can_close) continue;
    pairs.push_back({marks[i], marks[i + 1]});
    i++;
  }
  // de trás para frente, para os índices anteriores continuarem valendo
  for (auto it = pairs.rbegin(); it != pairs.rend(); ++it) {
    auto [a, b] = *it;
    split(runs, b.run, b.at + 2);
    split(runs, b.run, b.at);
    std::size_t close = b.run + 1;
    split(runs, a.run, a.at + 2);
    split(runs, a.run, a.at);
    std::size_t open = a.run + 1;
    close += 2;
    for (std::size_t i = open + 1; i < close; i++) runs[i].style |= kHighlight;
    runs[close].text.clear();
    runs[open].text.clear();
  }
}

// Letras, para #etiqueta: ASCII, latim acentuado e o que não for pontuação geral.
std::size_t letter_at(const std::string& s, std::size_t i, bool digits) {
  unsigned char c = static_cast<unsigned char>(s[i]);
  if (c < 0x80) {
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (digits && ((c >= '0' && c <= '9') || c == '-' || c == '_' || c == '/'));
    return ok ? 1 : 0;
  }
  std::size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
  if (i + n > s.size()) return 0;
  unsigned cp = c & (0x7F >> n);
  for (std::size_t k = 1; k < n; k++) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
  if (cp < 0xC0 || cp == 0xD7 || cp == 0xF7) return 0;
  if ((cp >= 0x2000 && cp <= 0x2BFF) || (cp >= 0x3000 && cp <= 0x303F) || cp >= 0x1F000) return 0;
  return n;
}

// Acha a próxima etiqueta ou referência de rodapé a partir de `from`.
bool next_token(const std::string& t, bool at_line_start, std::size_t from, std::size_t& begin,
                std::size_t& end, RunKind& kind) {
  for (std::size_t p = from; p < t.size(); p++) {
    if (t[p] == '#' && (p == 0 ? at_line_start : (t[p - 1] == ' ' || t[p - 1] == '(' || t[p - 1] == '\t'))) {
      std::size_t q = p + 1, n = q < t.size() ? letter_at(t, q, false) : 0;
      if (!n) continue;
      for (q += n; q < t.size() && (n = letter_at(t, q, true)) != 0;) q += n;
      begin = p;
      end = q;
      kind = RunKind::Tag;
      return true;
    }
    if (t[p] == '[' && p + 2 < t.size() && t[p + 1] == '^') {
      std::size_t close = t.find(']', p + 2);
      if (close == std::string::npos || close == p + 2 || close - p > 80) continue;
      begin = p;
      end = close + 1;
      kind = RunKind::FootnoteRef;
      return true;
    }
  }
  return false;
}

void tokens(std::vector<Run>& runs) {
  for (std::size_t i = 0; i < runs.size(); i++) {
    if (!plain(runs[i])) continue;
    bool starts = i == 0 || runs[i - 1].kind == RunKind::SoftBreak || runs[i - 1].kind == RunKind::HardBreak;
    std::size_t begin = 0, end = 0;
    RunKind kind = RunKind::Text;
    if (!next_token(runs[i].text, starts, 0, begin, end, kind)) continue;
    if (end < runs[i].text.size()) split(runs, i, end);
    if (begin > 0) {
      split(runs, i, begin);
      i++;
    }
    Run& r = runs[i];
    r.kind = kind;
    if (kind == RunKind::Tag) {
      r.target = r.text.substr(1);
    } else {
      r.target = r.text.substr(2, r.text.size() - 3);
      r.text = r.target;
    }
  }
}

struct Kind { const char* name; Callout kind; const char* title; };
constexpr Kind kKinds[] = {
  {"nota", Callout::Nota, "Nota"},          {"note", Callout::Nota, "Nota"},
  {"dica", Callout::Dica, "Dica"},          {"tip", Callout::Dica, "Dica"},
  {"importante", Callout::Importante, "Importante"}, {"important", Callout::Importante, "Importante"},
  {"aviso", Callout::Aviso, "Aviso"},       {"warning", Callout::Aviso, "Aviso"},
  {"perigo", Callout::Perigo, "Perigo"},    {"danger", Callout::Perigo, "Perigo"}};

void callout(Block& q) {
  if (q.children.empty() || q.children.front().type != BlockType::Paragraph) return;
  Block& p = q.children.front();
  if (p.runs.empty() || p.runs.front().kind != RunKind::Text) return;

  // o "[!tipo]" pode vir partido em pedaços
  std::string head;
  for (const Run& r : p.runs) {
    if (r.kind != RunKind::Text || r.style || head.size() > 40) break;
    head += r.text;
  }
  if (head.size() < 4 || head[0] != '[' || head[1] != '!') return;
  std::size_t close = head.find(']');
  if (close == std::string::npos) return;
  std::string name = head.substr(2, close - 2);
  for (char& c : name)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');

  q.type = BlockType::Callout;
  q.callout = Callout::Nota;
  std::string title;
  for (const Kind& k : kKinds)
    if (name == k.name) {
      q.callout = k.kind;
      title = k.title;
    }
  if (title.empty()) title = name;

  std::size_t eat = close + 1;
  if (eat < head.size() && (head[eat] == '-' || head[eat] == '+')) {
    q.folded = head[eat] == '-';
    eat++;
  }
  while (eat < head.size() && head[eat] == ' ') eat++;
  while (eat > 0 && !p.runs.empty()) {
    Run& r = p.runs.front();
    if (r.text.size() <= eat) {
      eat -= r.text.size();
      p.runs.erase(p.runs.begin());
    } else {
      r.text.erase(0, eat);
      r.range.start = std::min(r.range.end, r.range.start + static_cast<std::uint32_t>(eat));
      eat = 0;
    }
  }
  while (!p.runs.empty()) {
    RunKind k = p.runs.front().kind;
    Run r = std::move(p.runs.front());
    p.runs.erase(p.runs.begin());
    if (k == RunKind::SoftBreak || k == RunKind::HardBreak) break;
    q.runs.push_back(std::move(r));
  }
  if (q.runs.empty()) {
    Run r;
    r.text = title;
    q.runs.push_back(r);
  }
  if (p.runs.empty()) q.children.erase(q.children.begin());
}

void lone_content(Block& p) {
  const Run* only = nullptr;
  for (const Run& r : p.runs) {
    if (r.kind == RunKind::SoftBreak || (r.kind == RunKind::Text && r.text.find_first_not_of(' ') == std::string::npos && !(r.style & kMath)))
      continue;
    if (only) {
      // fórmula em várias linhas continua sendo uma só
      if ((only->style & kMath) && (r.style & kMath)) continue;
      return;
    }
    only = &r;
  }
  if (!only) return;
  if (only->kind == RunKind::Image) {
    p.type = BlockType::Image;
    p.info = only->target;
    p.literal = only->text;
    return;
  }
  if ((only->style & kMath) && only->range.start >= 2) {
    std::string latex;
    for (const Run& r : p.runs)
      latex += r.kind == RunKind::SoftBreak ? std::string(" ") : r.text;
    p.type = BlockType::MathBlock;
    p.literal = latex;
  }
}

}  // namespace

void extend_runs(std::vector<Run>& runs) {
  highlights(runs);
  tokens(runs);
  std::erase_if(runs, [](const Run& r) {
    return r.kind == RunKind::Text && r.text.empty();
  });
}

void extend_blocks(Block& block) {
  if (block.type == BlockType::Quote) callout(block);
  for (Block& child : block.children) extend_blocks(child);
  if (block.type == BlockType::Paragraph) lone_content(block);
  if (!block.runs.empty()) extend_runs(block.runs);
}

}  // namespace nv::md::detail
