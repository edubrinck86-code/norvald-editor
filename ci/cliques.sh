#!/bin/bash
# Cliques e atalhos de verdade, num X virtual (rode com xvfb-run): olhinho, índice, tarefa e modo foco.
# Só para o CI: supõe o app instalado em /usr e usa apenas pastas temporárias.
set -u
AQUI=$(cd "$(dirname "$0")" && pwd)
SAIDA=$PWD/capturas
T=$(mktemp -d)
mkdir -p "$SAIDA" "$T/config/gtk-4.0" "$T/data" "$T/cache"
export XDG_CONFIG_HOME=$T/config XDG_DATA_HOME=$T/data XDG_CACHE_HOME=$T/cache
export LANG=pt_BR.UTF-8 LANGUAGE=pt_BR GSETTINGS_BACKEND=keyfile GTK_A11Y=none GSK_RENDERER=cairo GDK_BACKEND=x11
N=$T/Notas
cp -r "$AQUI/notas" "$N"
cp "$AQUI/sistema/norvald.css" "$AQUI/sistema/norvald-cores.css" "$T/config/gtk-4.0/"
cp "$AQUI/sistema/noctalia-escuro.css" "$T/config/gtk-4.0/noctalia.css"
printf '@import url("noctalia.css");\n@import url("norvald.css");\n' > "$T/config/gtk-4.0/gtk.css"
gsettings set br.com.norvald.editor notes-folder "$N"
gsettings set br.com.norvald.editor style-variant dark
FALHAS=0

confere() { if "${@:2}"; then echo "ok: $1"; else echo "FALHA: $1"; FALHAS=1; fi; }
indice() { gsettings get br.com.norvald.editor show-outline; }
foto() { sleep 1; import -window root "$SAIDA/$1.png"; echo "captura $1"; }
clique() { xdotool mousemove "$1" "$2"; sleep 0.3; xdotool click 1; sleep 1.2; }
tecla() { xdotool key "$@"; sleep 1.2; }

norvald-editor --notas >>"$SAIDA/cliques.log" 2>&1 &
sleep 3
norvald-editor "$N/Casa/Jardim.md" >>"$SAIDA/cliques.log" 2>&1
sleep 2
J=$(xdotool search --onlyvisible --name 'Jardim' | head -1)
xdotool windowmove "$J" 0 0 windowsize "$J" 1260 800 windowfocus "$J"
sleep 1.5
foto 10-clique-inicio

# a barrinha: arrastar sobre o texto, Grifar, e desfazer na própria leitura
cp "$N/Casa/Jardim.md" "$T/sem-grifo.md"
xdotool mousemove 557 177; sleep 0.3; xdotool mousedown 1; sleep 0.2
for x in 600 650 690 711; do xdotool mousemove $x 177; sleep 0.1; done
xdotool mouseup 1; sleep 1
foto 12-barrinha
clique 518 144
sleep 1
confere "Grifar escreve ==trecho== no arquivo" grep -q '^==Plano para a primavera==\.' "$N/Casa/Jardim.md"
foto 13-grifado
tecla ctrl+z
sleep 1
confere "Ctrl+Z na leitura devolve o arquivo" cmp -s "$T/sem-grifo.md" "$N/Casa/Jardim.md"

clique 1012 34
foto 11-olhinho-editando
clique 1012 34
clique 1052 34
confere "um clique abre o índice" test "$(indice)" = true
foto 03-notas-indice

cp "$N/Casa/Jardim.md" "$T/antes.md"
clique 501 428
sleep 2
confere "marcar tarefa em leitura muda um byte" test "$(cmp -l "$T/antes.md" "$N/Casa/Jardim.md" | wc -l)" = 1
confere "a tarefa ficou marcada" grep -q -- '- \[x\] Podar' "$N/Casa/Jardim.md"
foto 09-tarefa-marcada

tecla ctrl+shift+o
confere "Ctrl+Shift+O fecha o índice" test "$(indice)" = false
tecla ctrl+shift+f
foto 04-foco
tecla Escape

tecla ctrl+q
pkill -x norvald-editor
exit $FALHAS
