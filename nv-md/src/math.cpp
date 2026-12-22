// SPDX-License-Identifier: MIT
// Fórmula simples: símbolos, frações, raiz, índice e expoente em Unicode.
#include "nv_md.hpp"

namespace nv::md {
namespace {

struct Symbol { std::string_view name, value; };
constexpr Symbol kSymbols[] = {
  {"sum", "Σ"}, {"prod", "Π"}, {"int", "∫"}, {"times", "×"}, {"cdot", "·"}, {"le", "≤"}, {"leq", "≤"},
  {"ge", "≥"}, {"geq", "≥"}, {"neq", "≠"}, {"approx", "≈"}, {"pm", "±"}, {"infty", "∞"}, {"alpha", "α"},
  {"beta", "β"}, {"gamma", "γ"}, {"delta", "δ"}, {"Delta", "Δ"}, {"lambda", "λ"}, {"mu", "μ"},
  {"sigma", "σ"}, {"Sigma", "Σ"}, {"pi", "π"}, {"theta", "θ"}, {"phi", "φ"}, {"omega", "ω"},
  {"to", "→"}, {"rightarrow", "→"}, {"in", "∈"}, {"forall", "∀"}, {"exists", "∃"}, {"partial", "∂"}};

struct Script { char from; std::string_view sub, sup; };
constexpr Script kScripts[] = {
  {'0', "₀", "⁰"}, {'1', "₁", "¹"}, {'2', "₂", "²"}, {'3', "₃", "³"}, {'4', "₄", "⁴"}, {'5', "₅", "⁵"},
  {'6', "₆", "⁶"}, {'7', "₇", "⁷"}, {'8', "₈", "⁸"}, {'9', "₉", "⁹"}, {'+', "₊", "⁺"}, {'-', "₋", "⁻"},
  {'=', "₌", "⁼"}, {'(', "₍", "⁽"}, {')', "₎", "⁾"}, {'i', "ᵢ", "ⁱ"}, {'n', "ₙ", "ⁿ"}};

std::string convert(std::string_view s, int depth);

// Lê {…} ou um caractere a partir de i.
std::string_view group(std::string_view s, std::size_t& i) {
  if (i >= s.size()) return {};
  if (s[i] != '{') {
    std::size_t n = 1;
    while (i + n < s.size() && (static_cast<unsigned char>(s[i + n]) & 0xC0) == 0x80) n++;
    auto out = s.substr(i, n);
    i += n;
    return out;
  }
  int level = 0;
  std::size_t from = i + 1;
  for (; i < s.size(); i++) {
    if (s[i] == '{') level++;
    if (s[i] == '}' && --level == 0) {
      auto out = s.substr(from, i - from);
      i++;
      return out;
    }
  }
  return s.substr(from);
}

std::string wrapped(const std::string& s) {
  return s.size() <= 1 || s.find_first_of(" +-/") == std::string::npos ? s : "(" + s + ")";
}

std::string script(const std::string& s, bool sup) {
  std::string out;
  for (char c : s) {
    std::string_view found;
    for (const Script& k : kScripts)
      if (k.from == c) found = sup ? k.sup : k.sub;
    if (found.empty()) return (sup ? "^" : "_") + (s.size() > 1 ? "(" + s + ")" : s);
    out += found;
  }
  return out;
}

std::string convert(std::string_view s, int depth) {
  std::string out;
  if (depth > 8) return std::string(s);
  for (std::size_t i = 0; i < s.size() && out.size() < 4000;) {
    char c = s[i];
    if (c == '\\') {
      std::size_t j = i + 1;
      while (j < s.size() && ((s[j] >= 'a' && s[j] <= 'z') || (s[j] >= 'A' && s[j] <= 'Z'))) j++;
      std::string_view name = s.substr(i + 1, j - i - 1);
      i = j;
      if (name.empty()) {
        if (i < s.size()) out += s[i++];
        continue;
      }
      if (name == "frac") {
        std::string a = convert(group(s, i), depth + 1);
        std::string b = convert(group(s, i), depth + 1);
        out += wrapped(a) + "/" + wrapped(b);
      } else if (name == "sqrt") {
        out += "√" + wrapped(convert(group(s, i), depth + 1));
      } else if (name == "text" || name == "mathrm") {
        out += group(s, i);
      } else {
        bool known = false;
        for (const Symbol& k : kSymbols)
          if (k.name == name) {
            out += k.value;
            known = true;
          }
        if (!known) out += name;
      }
    } else if (c == '_' || c == '^') {
      i++;
      out += script(convert(group(s, i), depth + 1), c == '^');
    } else if (c == '{' || c == '}') {
      i++;
    } else {
      out += c;
      i++;
    }
  }
  return out;
}

}  // namespace

std::string math_to_text(std::string_view latex) {
  return convert(latex, 0);
}

}  // namespace nv::md
