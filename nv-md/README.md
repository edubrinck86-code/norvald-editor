# nv-md

Markdown do Norvald em árvore neutra de blocos e trechos, com o intervalo de bytes de cada um.
Sem GTK, sem GLib, sem disco e sem rede. Depende só do md4c. Licença MIT (ver `LICENSE`).

**Versão da interface: 1** (`nv::md::kInterfaceVersion`, `NV_MD_INTERFACE_VERSION`).

- `include/nv_md.hpp`: C++20.
- `include/nv_md.h`: a mesma coisa em C.
- `include/nv_md_estilo.h`: tamanhos, espaços e papéis de cor, para todo desenhista ficar igual.

Compilar e testar sozinha: `meson setup build . && meson test -C build` (dentro desta pasta).

Notas de uso:

- Os intervalos são em bytes do texto original (BOM e CRLF contam) e, nos blocos, em linhas inteiras.
- A lista de rodapés é sempre o último bloco, embora as definições possam estar no meio do arquivo.
- `norvald://` é link comum, com o endereço byte a byte e a marca `citation`; a biblioteca não resolve nada.
- HTML embutido sai como texto. Imagem e link só são descritos: quem desenha decide o que abrir.
