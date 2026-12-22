// SPDX-License-Identifier: MIT
// nv-md: markdown do Norvald em árvore neutra (sem GTK, sem GLib, sem disco, sem rede).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nv::md {

inline constexpr int kInterfaceVersion = 1;

// Intervalo [start, end) em bytes no texto original.
struct Range {
  std::uint32_t start = 0;
  std::uint32_t end = 0;
  bool empty() const { return end <= start; }
};

enum class BlockType : std::uint8_t {
  Document, Paragraph, Heading, Quote, Callout, BulletList, OrderedList, ListItem,
  CodeBlock, MathBlock, Rule, Table, TableRow, TableCell, Details, Image, FootnoteList, Footnote
};

enum class RunKind : std::uint8_t { Text, SoftBreak, HardBreak, Link, WikiLink, Tag, FootnoteRef, Image };

// Estilos combináveis de um trecho.
enum Style : std::uint16_t {
  kBold = 1, kItalic = 2, kStrike = 4, kCode = 8, kHighlight = 16, kMath = 32, kUnderline = 64
};

enum class Align : std::uint8_t { Default, Left, Center, Right };
enum class Task : std::uint8_t { None, Open, Done };
enum class Callout : std::uint8_t { None, Nota, Dica, Importante, Aviso, Perigo };

struct Run {
  RunKind kind = RunKind::Text;
  std::uint16_t style = 0;
  std::string text;    // o que se lê
  std::string target;  // URL, nota, etiqueta, rótulo do rodapé ou caminho da imagem
  std::string anchor;  // [[nota#título]]
  bool citation = false;  // ligação norvald:// (citação do motor); target fica byte a byte
  Range range;
};

struct Block {
  BlockType type = BlockType::Paragraph;
  int level = 0;                  // título 1-6; número inicial da lista ordenada
  Align align = Align::Default;   // célula
  bool header = false;            // célula de cabeçalho
  Task task = Task::None;         // item de lista
  std::uint32_t task_mark = 0;    // byte do ' ' ou 'x' de [ ]
  Callout callout = Callout::None;
  bool folded = false;            // Details/Callout começam recolhidos
  std::string info;               // linguagem do código, rótulo do rodapé, src da imagem
  std::string literal;            // conteúdo do código ou da fórmula; texto alternativo da imagem
  std::vector<Run> runs;          // texto do bloco (em Callout e Details: o título)
  std::vector<Block> children;
  Range range;
};

struct Heading {
  int level = 1;
  std::string text;
  Range range;
};

struct Link {
  RunKind kind = RunKind::Link;
  std::string target;
  std::string anchor;
  Range range;
  bool citation = false;
};

struct Document {
  Block root;
  std::vector<Heading> headings;
  std::vector<Link> links;
  Range front_matter;
  bool truncated = false;  // algum limite foi atingido
};

struct Limits {
  std::size_t max_bytes = 4u * 1024 * 1024;
  int max_depth = 24;
  std::size_t max_blocks = 60000;
  std::size_t max_runs = 200000;
};

Document parse(std::string_view utf8, const Limits& limits = {});

// Índice do filho de root que contém o byte (ou o anterior mais próximo); -1 se não há blocos.
int block_at(const Document& doc, std::uint32_t offset);

std::string plain_text(const std::vector<Run>& runs);

// Fórmula simples em LaTeX para texto Unicode.
std::string math_to_text(std::string_view latex);

// Troca só o byte da marca de tarefa; devolve false se ali não há [ ] ou [x].
bool toggle_task(std::string& utf8, std::uint32_t task_mark);

}  // namespace nv::md
