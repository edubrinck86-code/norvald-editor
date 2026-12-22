#!/bin/bash
# O que só se vê clicando nas Notas (rode com xvfb-run): imagem, link do motor, mudança por fora,
# criar pela ligação, renomear, mover, apagar e desfazer, Lixeira.
# Só para o CI: supõe o app instalado em /usr e usa apenas pastas temporárias.
set -u
AQUI=$(cd "$(dirname "$0")" && pwd)
SAIDA=$PWD/capturas
# a Lixeira não funciona no /tmp do contêiner
T=$(mktemp -d "$PWD/teste.XXXXXX")
mkdir -p "$SAIDA" "$T/config/gtk-4.0" "$T/data/applications" "$T/cache" "$T/Notas/Arquivo"
export XDG_CONFIG_HOME=$T/config XDG_DATA_HOME=$T/data XDG_CACHE_HOME=$T/cache
export LANG=pt_BR.UTF-8 LANGUAGE=pt_BR GSETTINGS_BACKEND=keyfile GTK_A11Y=none GSK_RENDERER=cairo GDK_BACKEND=x11
N=$T/Notas
cp "$AQUI/sistema/norvald.css" "$AQUI/sistema/norvald-cores.css" "$T/config/gtk-4.0/"
cp "$AQUI/sistema/noctalia-escuro.css" "$T/config/gtk-4.0/noctalia.css"
printf '@import url("noctalia.css");\n@import url("norvald.css");\n' > "$T/config/gtk-4.0/gtk.css"

# quem recebe o norvald:// aqui só anota o que chegou
printf '#!/bin/sh\nprintf %%s "$1" > "%s/recebido"\n' "$T" > "$T/abrir.sh"
chmod +x "$T/abrir.sh"
printf '[Desktop Entry]\nType=Application\nName=Motor de teste\nExec=%s %%u\nMimeType=x-scheme-handler/norvald;\n' "$T/abrir.sh" > "$T/data/applications/nv-teste.desktop"
printf '[Default Applications]\nx-scheme-handler/norvald=nv-teste.desktop\n' > "$T/config/mimeapps.list"

LINK='norvald://jardim/manuais/poda%20b%C3%A1sica.pdf#12:3?v=0123456789abcdef&t=gema%20voltada%20para%20fora'
convert -size 360x120 gradient:'#2f5d46-#c9a06a' "$N/desenho.png"
printf '# Rascunho\n\n[manual no motor](%s)\n\nVer [[Nova ideia]]\n\n![desenho](desenho.png)\n' "$LINK" > "$N/Rascunho.md"
printf '# Outra\n\nVolta para o [[Rascunho]].\n' > "$N/Arquivo/Outra.md"
touch -d '2 days ago' "$N/Arquivo/Outra.md"

gsettings set br.com.norvald.editor notes-folder "$N"
gsettings set br.com.norvald.editor style-variant dark
FALHAS=0

confere() { if "${@:2}"; then echo "ok: $1"; else echo "FALHA: $1"; FALHAS=1; fi; }
foto() { sleep 1; import -window root "$SAIDA/$1.png"; echo "captura $1"; }
clique() { xdotool mousemove "$1" "$2"; sleep 0.3; xdotool click 1; sleep 1.5; }
tecla() { xdotool key "$@"; sleep 1.2; }
digita() { xdotool type --delay 40 "$1"; sleep 1; }
# o "…" da primeira nota da lista e os itens do menu que ele abre
menu() { clique 494 176; }

norvald-editor --notas >>"$SAIDA/notas.log" 2>&1 &
sleep 3
norvald-editor "$N/Rascunho.md" >>"$SAIDA/notas.log" 2>&1
sleep 2
J=$(xdotool search --onlyvisible --name 'Rascunho' | head -1)
xdotool windowmove "$J" 0 0 windowsize "$J" 1260 800 windowfocus "$J"
sleep 1.5
foto 20-imagem-na-leitura

clique 620 165
sleep 2
foto 21-link-do-motor
confere "o norvald:// chega byte a byte" test "$(cat "$T/recebido" 2>/dev/null)" = "$LINK"

printf '\nLinha que veio de fora.\n' >> "$N/Rascunho.md"
sleep 3
foto 22-mudou-por-fora
clique 1012 34
tecla ctrl+End
digita 'Fim meu.'
sleep 2
confere "a mudança de fora continua depois de editar" grep -q 'Linha que veio de fora' "$N/Rascunho.md"
confere "e a minha também foi salva" grep -q 'Fim meu' "$N/Rascunho.md"
foto 23-editando

xdotool keydown ctrl; sleep 0.3; clique 597 250; xdotool keyup ctrl
sleep 2
foto 24-criada-pela-ligacao
confere "Ctrl+clique em [[ ]] cria a nota" test -f "$N/Nova ideia.md"

menu
foto 25-menu
clique 494 261
foto 26-renomear
tecla ctrl+a
digita 'Ideia renomeada'
tecla Return
sleep 2
confere "renomear" test -f "$N/Ideia renomeada.md" -a ! -e "$N/Nova ideia.md"
foto 27-renomear-ligacoes
cp "$N/Rascunho.md" "$T/antes-das-ligacoes"
tecla Return
sleep 2
confere "renomear atualiza o [[ ]]" grep -q '\[\[Ideia renomeada\]\]' "$N/Rascunho.md"
foto 27-renomeada
# o "Desfazer" do aviso, embaixo
clique 382 747
sleep 2
confere "desfazer devolve as ligações byte a byte" cmp -s "$T/antes-das-ligacoes" "$N/Rascunho.md"
# a nota do teste volta a ser a primeira da lista
echo >> "$N/Ideia renomeada.md"
sleep 2

menu
clique 494 297
foto 28-mover
clique 630 395
foto 29-mover-lista
tecla Down
tecla Return
foto 30-mover-escolhido
clique 695 458
sleep 2
confere "mover para um caderno" test -f "$N/Arquivo/Ideia renomeada.md" -a ! -e "$N/Ideia renomeada.md"
foto 31-movida

menu
clique 494 333
foto 32-apagada-com-desfazer
confere "apagar manda para a Lixeira" test ! -e "$N/Arquivo/Ideia renomeada.md"
clique 502 747
sleep 2
confere "desfazer traz de volta" test -f "$N/Arquivo/Ideia renomeada.md"

menu
clique 494 333
clique 68 268
foto 33-lixeira
clique 468 174
sleep 2
confere "restaurar pela Lixeira" test -f "$N/Arquivo/Ideia renomeada.md"
foto 34-restaurada

clique 78 116
menu
clique 494 333
clique 68 268
clique 705 127
foto 35-esvaziar-confirma
confere "pedir confirmação não apaga nada" test -n "$(ls -A "$T/data/Trash/files")"
clique 629 411
sleep 2
foto 36-esvaziada
confere "esvaziar apaga de vez" test -z "$(ls -A "$T/data/Trash/files")"

tecla ctrl+q
pkill -x norvald-editor
rm -rf "$T"
exit $FALHAS
