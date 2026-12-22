// SPDX-License-Identifier: MIT
// Peças internas do analisador.
#pragma once

#include "nv_md.hpp"

namespace nv::md::detail {

// Região :::details já retirada do texto entregue ao md4c.
struct Fold {
  std::uint32_t start = 0;  // byte da linha :::details
  std::uint32_t end = 0;    // byte da linha :::
  Range title;
};

struct FootnoteDef {
  std::string label;
  Range body;
  std::uint32_t line = 0;
};

// Texto do mesmo tamanho do original, com o que o md4c não entende trocado por espaços.
struct Source {
  std::string original;
  std::string text;
  std::vector<Fold> folds;
  std::vector<FootnoteDef> footnotes;
  Range front_matter;
};

Source prepare(std::string_view original);

struct Counters {
  std::size_t blocks = 0;
  std::size_t runs = 0;
};

// Passa o md4c em [from, to) e pendura os blocos em root.
void build_tree(const std::string& text, std::uint32_t from, std::uint32_t to, Block& root,
                const Limits& limits, Counters& counters, bool& truncated);

// Extensões nos trechos: ==grifo==, #etiqueta, [^rodapé].
void extend_runs(std::vector<Run>& runs);
// Citação que é aviso, parágrafo que é só imagem ou fórmula.
void extend_blocks(Block& block);

// Intervalos de bytes de cada bloco, em linhas inteiras.
void assign_ranges(const std::string& text, Block& root);

std::uint32_t line_start(const std::string& text, std::uint32_t pos);
std::uint32_t line_end(const std::string& text, std::uint32_t pos);

}  // namespace nv::md::detail
