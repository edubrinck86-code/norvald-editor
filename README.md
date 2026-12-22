# norvald-editor

Editor de texto e Notas do Norvald OS, feito a partir do
[GNOME Text Editor](https://gitlab.gnome.org/GNOME/gnome-text-editor) 48.3, sob GPL-3.0-or-later (ver `COPYING`).
Os arquivos do original que foram alterados dizem isso no topo, com a data.

- `.md` abre em leitura; Ctrl+E alterna com a edição; Ctrl+Shift+O abre o índice.
- Notas são arquivos `.md` numa pasta (padrão: `Documentos/Notas`); caderno é subpasta.
- `norvald-editor --notas` abre com os cadernos à esquerda.
- O que é nosso está em `src/norvald/`, `src/render/` e `nv-md/` (esta sob MIT, com licença própria).

A compilação e os testes rodam no GitHub Actions (`.github/workflows/debian.yml`).
