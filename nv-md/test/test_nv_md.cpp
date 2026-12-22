// SPDX-License-Identifier: MIT
// Estrutura gerada sobre a amostra e casos de borda.
#include "nv_md.h"
#include "nv_md.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>

using namespace nv::md;

static int failures = 0;
#define CHECK(c)                                                  \
  do {                                                            \
    if (!(c)) {                                                   \
      failures++;                                                 \
      std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c);  \
    }                                                             \
  } while (0)

static void all(const Block& b, std::vector<const Block*>& out) {
  out.push_back(&b);
  for (const Block& c : b.children) all(c, out);
}

static std::vector<const Block*> of_type(const Document& d, BlockType t) {
  std::vector<const Block*> every, out;
  all(d.root, every);
  for (const Block* b : every)
    if (b->type == t) out.push_back(b);
  return out;
}

static const Run* find_run(const Document& d, const std::string& text) {
  std::vector<const Block*> every;
  all(d.root, every);
  for (const Block* b : every)
    for (const Run& r : b->runs)
      if (r.text == text) return &r;
  return nullptr;
}

static std::string slice(const std::string& s, Range r) {
  return s.substr(r.start, r.end - r.start);
}

static void sample(const std::string& src) {
  Document d = parse(src);
  CHECK(!d.truncated);
  CHECK(slice(src, d.front_matter).find("titulo: Amostra") != std::string::npos);

  CHECK(d.headings.size() == 6);
  if (d.headings.size() == 6) {
    for (int i = 0; i < 6; i++) CHECK(d.headings[i].level == i + 1);
    CHECK(d.headings[0].text == "Título um com Outra nota#Parte" || d.headings[0].text.find("Título um") == 0);
    CHECK(slice(src, d.headings[1].range) == "## Dois");
  }

  const Run* r = find_run(d, "negrito");
  CHECK(r && r->style == kBold && slice(src, r->range) == "negrito");
  r = find_run(d, "itálico");
  CHECK(r && r->style == kItalic);
  r = find_run(d, "riscado");
  CHECK(r && r->style == kStrike);
  r = find_run(d, "grifo com ");
  CHECK(r && r->style == kHighlight && slice(src, r->range) == "grifo com ");
  r = find_run(d, "força");
  CHECK(r && r->style == (kHighlight | kBold));
  r = find_run(d, "código ==cru== #nao");
  CHECK(r && r->style == kCode && r->kind == RunKind::Text);
  r = find_run(d, "#etiqueta");
  CHECK(r && r->kind == RunKind::Tag && r->target == "etiqueta" && slice(src, r->range) == "#etiqueta");
  r = find_run(d, "link");
  CHECK(r && r->kind == RunKind::Link && r->target == "https://example.org/a");

  int wiki = 0, anchored = 0, refs = 0, tags = 0;
  for (const Link& l : d.links) {
    if (l.kind == RunKind::WikiLink) wiki++;
    if (l.kind == RunKind::WikiLink && l.anchor == "Parte" && l.target == "Outra nota") anchored++;
    if (l.kind == RunKind::FootnoteRef) refs++;
    if (l.kind == RunKind::Tag) tags++;
  }
  CHECK(wiki == 2);
  CHECK(anchored == 1);
  CHECK(refs == 1);
  CHECK(tags == 1);

  auto quotes = of_type(d, BlockType::Quote);
  CHECK(quotes.size() == 1);
  auto calls = of_type(d, BlockType::Callout);
  CHECK(calls.size() == 5);
  if (calls.size() == 5) {
    CHECK(calls[0]->callout == Callout::Nota && plain_text(calls[0]->runs) == "Uma nota");
    CHECK(calls[0]->children.size() == 1 && plain_text(calls[0]->children[0].runs) == "Corpo da nota.");
    CHECK(calls[1]->callout == Callout::Dica && plain_text(calls[1]->runs) == "Dica");
    CHECK(calls[2]->callout == Callout::Importante && calls[2]->folded);
    CHECK(calls[3]->callout == Callout::Aviso);
    CHECK(calls[4]->callout == Callout::Perigo);
  }

  auto items = of_type(d, BlockType::ListItem);
  CHECK(items.size() == 9);
  int open = 0, done = 0;
  for (const Block* it : items) {
    if (it->task == Task::None) continue;
    CHECK(src[it->task_mark - 1] == '[' && src[it->task_mark + 1] == ']');
    CHECK(slice(src, it->range).find("tarefa") != std::string::npos);
    (it->task == Task::Open ? open : done)++;
  }
  CHECK(open == 1 && done == 1);
  CHECK(of_type(d, BlockType::OrderedList).size() == 2);
  CHECK(of_type(d, BlockType::BulletList).size() >= 2);

  auto cells = of_type(d, BlockType::TableCell);
  CHECK(cells.size() == 6);
  if (cells.size() == 6) {
    CHECK(cells[0]->header && cells[0]->align == Align::Left);
    CHECK(cells[1]->align == Align::Center);
    CHECK(cells[2]->align == Align::Right);
    CHECK(!cells[3]->header);
  }

  auto code = of_type(d, BlockType::CodeBlock);
  CHECK(code.size() == 2);
  if (code.size() == 2) {
    CHECK(code[0]->info == "python" && code[0]->literal.find("return \"olá\"") != std::string::npos);
    CHECK(slice(src, code[0]->range).find("```python") == 0);
    CHECK(slice(src, code[0]->range).rfind("```") == slice(src, code[0]->range).size() - 3);
    CHECK(code[1]->info == "mermaid");
  }
  auto math = of_type(d, BlockType::MathBlock);
  CHECK(math.size() == 1 && slice(src, math[0]->range).find("$$") == 0);
  auto rules = of_type(d, BlockType::Rule);
  CHECK(rules.size() == 1 && slice(src, rules[0]->range) == "---");
  auto images = of_type(d, BlockType::Image);
  CHECK(images.size() == 1 && images[0]->info == "fig/desenho.png" && images[0]->literal == "uma imagem");

  // HTML é texto, nunca bloco interpretado
  std::string text;
  std::vector<const Block*> every;
  all(d.root, every);
  for (const Block* b : every) text += plain_text(b->runs);
  CHECK(text.find("<script>alert(1)</script>") != std::string::npos);

  auto details = of_type(d, BlockType::Details);
  CHECK(details.size() == 1);
  if (details.size() == 1) {
    CHECK(plain_text(details[0]->runs) == "Mais detalhes");
    CHECK(details[0]->children.size() == 2);
  }
  auto notes = of_type(d, BlockType::Footnote);
  CHECK(notes.size() == 1 && notes[0]->info == "1" && plain_text(notes[0]->runs) == "O texto do rodapé, com ênfase.");

  // posição: o byte de início de cada bloco de topo volta para o próprio bloco
  for (std::size_t i = 0; i < d.root.children.size(); i++) {
    const Block& b = d.root.children[i];
    if (b.type == BlockType::FootnoteList) continue;
    CHECK(!b.range.empty());
    CHECK(block_at(d, b.range.start) == static_cast<int>(i));
    if (i > 0) CHECK(b.range.start >= d.root.children[i - 1].range.end);
  }
}

static void task_one_byte() {
  for (std::string src : {"- [ ] a\n- [x] b\n", "\xEF\xBB\xBF- [ ] a\r\n- [x] b\r\n", "> - [ ] a\n> - [x] b"}) {
    Document d = parse(src);
    auto items = of_type(d, BlockType::ListItem);
    CHECK(items.size() == 2);
    if (items.size() != 2) continue;
    std::string copy = src;
    CHECK(toggle_task(copy, items[0]->task_mark));
    int diff = 0;
    for (std::size_t i = 0; i < src.size(); i++) diff += src[i] != copy[i];
    CHECK(diff == 1 && copy.size() == src.size() && copy[items[0]->task_mark] == 'x');
    CHECK(toggle_task(copy, items[0]->task_mark) && copy == src);
  }
  std::string nothing = "abc";
  CHECK(!toggle_task(nothing, 1));
  CHECK(!toggle_task(nothing, 99));
}

static void edges() {
  CHECK(parse("").root.children.empty());
  CHECK(block_at(parse(""), 0) == -1);
  Limits small;
  small.max_depth = 4;
  CHECK(parse(std::string(200, '>') + " fundo\n", small).truncated);
  small = Limits{};
  small.max_bytes = 16;
  CHECK(parse("uma linha\noutra linha\nmais uma\n", small).truncated);
  small = Limits{};
  small.max_blocks = 10;
  std::string many;
  for (int i = 0; i < 100; i++) many += "p\n\n";
  Document d = parse(many, small);
  CHECK(d.truncated && d.root.children.size() <= 10);
  // nada de quebrar com marcas soltas
  for (const char* s : {"==", "== a", "[^", "[!nota]", "> [!", ":::details", ":::", "[[", "$$", "```", "---", "---\n",
                        "![](x)", "#", "- [ ]", "\xEF\xBB\xBF", "a\r\n\r\nb", "*==a*==", "|a|\n|-|"})
    parse(s);
  CHECK(math_to_text("\\frac{a+b}{2} \\approx x_1^2") == "(a+b)/2 ≈ x₁²");
  CHECK(math_to_text("\\sqrt{x}") == "√x");
}

// Link do motor (contrato v1): entra e sai byte a byte, sem resolver nem recodificar.
static void engine_link() {
  const std::string url =
      "norvald://Trabalho%20exemplo/pe%C3%A7as/lauda.pdf#12:3?v=0123456789abcdef&t=a%C3%A7%C3%A3o%20tr%C3%AAs";
  for (const std::string& src : {"Ver [o laudo, p. 12](" + url + ").", "Ver <" + url + ">."}) {
    Document d = parse(src);
    CHECK(d.links.size() == 1);
    if (d.links.size() != 1) continue;
    CHECK(d.links[0].kind == RunKind::Link && d.links[0].citation);
    CHECK(d.links[0].target == url);
  }
  Document web = parse("[x](https://example.org/norvald://a)");
  CHECK(web.links.size() == 1 && !web.links[0].citation);
}

static void c_interface(const std::string& src) {
  nv_md_doc* doc = nv_md_parse(src.data(), src.size());
  nv_md_block_info info;
  nv_md_block_get(nv_md_root(doc), &info);
  CHECK(info.type == NV_MD_DOCUMENT && info.n_children > 5);
  CHECK(nv_md_n_headings(doc) == 6);
  CHECK(nv_md_n_links(doc) > 3);
  nv_md_free(doc);
}

int main(int argc, char** argv) {
  std::ifstream in(argc > 1 ? argv[1] : "amostra.md", std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  std::string src = ss.str();
  CHECK(!src.empty());
  sample(src);
  std::string crlf;
  for (char ch : src) crlf += ch == '\n' ? std::string("\r\n") : std::string(1, ch);
  Document d = parse(crlf);
  CHECK(d.headings.size() == 6);
  CHECK(of_type(d, BlockType::Callout).size() == 5);
  CHECK(of_type(d, BlockType::ListItem).size() == 9);
  task_one_byte();
  engine_link();
  edges();
  c_interface(src);
  std::printf("%s (%d falhas)\n", failures ? "ERRO" : "ok", failures);
  return failures ? 1 : 0;
}
