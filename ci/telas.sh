#!/bin/bash
# Abre o app numa tela virtual, confere o comportamento e tira as capturas.
# Só para o CI: supõe o app instalado em /usr e usa apenas pastas temporárias.
set -u
AQUI=$(cd "$(dirname "$0")" && pwd)
SAIDA=$PWD/capturas
T=$(mktemp -d)
mkdir -p "$SAIDA" "$T/run" "$T/config/gtk-4.0" "$T/data" "$T/cache"
chmod 700 "$T/run"
export XDG_RUNTIME_DIR=$T/run XDG_CONFIG_HOME=$T/config XDG_DATA_HOME=$T/data XDG_CACHE_HOME=$T/cache
export LANG=pt_BR.UTF-8 LANGUAGE=pt_BR GSETTINGS_BACKEND=keyfile GTK_A11Y=none GSK_RENDERER=cairo GDK_BACKEND=wayland
export WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1
N=$T/Notas
cp -r "$AQUI/notas" "$N"
cp -r "$AQUI/soltos" "$T/soltos"
FALHAS=0

tema() { # escuro | claro
  cp "$AQUI/sistema/norvald.css" "$T/config/gtk-4.0/norvald.css"
  if [ "$1" = claro ]; then
    cp "$AQUI/sistema/norvald-cores-claro.css" "$T/config/gtk-4.0/norvald-cores.css"
    gsettings set br.com.norvald.editor style-variant light
  else
    cp "$AQUI/sistema/norvald-cores.css" "$T/config/gtk-4.0/norvald-cores.css"
    gsettings set br.com.norvald.editor style-variant dark
  fi
  cp "$AQUI/sistema/noctalia-$1.css" "$T/config/gtk-4.0/noctalia.css"
  printf '@import url("noctalia.css");\n@import url("norvald.css");\n' > "$T/config/gtk-4.0/gtk.css"
}

# cada wtype cria um teclado novo: a pausa dá tempo de o app ler o mapa dele
tecla() { wtype -s 400 "$@"; sleep 0.8; }
ctrl() { tecla -M ctrl -k "$1" -m ctrl; }
ctrl_shift() { tecla -M ctrl -M shift -k "$1" -m shift -m ctrl; }
# clique de verdade, em coordenadas da tela (a janela é sempre do mesmo tamanho e lugar)
clique() { wlrctl pointer move -4000 -4000; wlrctl pointer move "$1" "$2"; sleep 0.3; wlrctl pointer click; sleep 1; }
indice() { gsettings get br.com.norvald.editor show-outline; }
foto() { sleep 1; grim "$SAIDA/$1.png"; echo "captura $1"; }
abrir() { norvald-editor "$@" >>"$SAIDA/app.log" 2>&1 & sleep 3; swaymsg '[title=".*"] focus' >/dev/null; sleep 0.5; }
fechar() {
  ctrl q
  for _ in $(seq 20); do pgrep -x norvald-editor >/dev/null || break; sleep 0.3; done
  pgrep -x norvald-editor >/dev/null && { echo "FALHA: o app não saiu com Ctrl+Q"; FALHAS=1; foto erro-nao-saiu; pkill -x norvald-editor; sleep 1; }
  rm -rf "$T/data/norvald-editor"
}
confere() { if "${@:2}"; then echo "ok: $1"; else echo "FALHA: $1"; FALHAS=1; fi; }

sway -c "$AQUI/sway.conf" >"$SAIDA/sway.log" 2>&1 &
SWAY=$!
for _ in $(seq 50); do
  S=$(ls "$XDG_RUNTIME_DIR"/wayland-* 2>/dev/null | grep -v lock | head -1)
  [ -n "$S" ] && break
  sleep 0.2
done
[ -n "${S:-}" ] || { cat "$SAIDA/sway.log"; exit 1; }
export WAYLAND_DISPLAY=$(basename "$S")
export SWAYSOCK=$(ls "$XDG_RUNTIME_DIR"/sway-ipc.*.sock | head -1)

# um teclado parado, para a tela virtual sempre ter um
wtype -s 900000 &
TECLADO=$!
sleep 1

gsettings set br.com.norvald.editor notes-folder "$N"
tema escuro

# Notas: lateral, leitura, edição, índice, foco
abrir --notas
foto 00-notas
abrir "$N/Casa/Jardim.md"
confere "app_id é norvald-editor" sh -c 'swaymsg -t get_tree | grep -q "\"app_id\": \"norvald-editor\""'
swaymsg -t get_tree | grep -E '"(app_id|name|type)"'
foto 01-notas-leitura
# olhinho e índice pelo clique
clique 1170 59
foto 02-notas-edicao
clique 1170 59
clique 1210 59
confere "um clique abre o índice" test "$(indice)" = true
foto 03-notas-indice
# marcar a tarefa lendo muda um byte só
cp "$N/Casa/Jardim.md" "$T/antes.md"
clique 618 391
sleep 2
confere "marcar tarefa em leitura muda um byte" test "$(cmp -l "$T/antes.md" "$N/Casa/Jardim.md" | wc -l)" = 1
confere "a tarefa ficou marcada" grep -q -- '- \[x\] Podar' "$N/Casa/Jardim.md"
foto 09-tarefa-marcada
ctrl_shift O
confere "Ctrl+Shift+O fecha o índice" test "$(indice)" = false
ctrl_shift F
foto 04-foco
tecla -k Escape
ctrl e
ctrl End
tecla -k Return
tecla "[[Co"
foto 05-completar
tecla -k Escape
tecla "mpras]] escrito agora"
sleep 2
confere "nota salva sozinha" grep -q "escrito agora" "$N/Casa/Jardim.md"
fechar

# Editor: texto simples
abrir "$T/soltos/mercado.txt"
foto 06-editor-txt
fechar

# Claro
tema claro
abrir --notas
abrir "$N/Casa/Jardim.md"
foto 07-claro
fechar
tema escuro

# Abrir e salvar sem editar não muda um byte
printf '# um\r\n\r\ndois\r\n' > "$T/soltos/crlf.md"
printf 'um\ndois' > "$T/soltos/semfim.txt"
printf '\357\273\277um\ndois\n' > "$T/soltos/bom.txt"
printf 'um\r\ndois\nmisto\r\n' > "$T/soltos/misto.txt"
for f in crlf.md semfim.txt bom.txt misto.txt; do
  antes=$(sha256sum < "$T/soltos/$f")
  abrir "$T/soltos/$f"
  case $f in *.md) ctrl e ;; esac
  ctrl s
  sleep 1
  confere "salvar sem editar não muda $f" test "$antes" = "$(sha256sum < "$T/soltos/$f")"
  fechar
done

# Editar e salvar mantém CRLF, falta de quebra no fim e BOM
editar() { # arquivo, esperado, onde digitar
  abrir "$T/soltos/$1"
  case $1 in *.md) ctrl e ;; esac
  ctrl ${3:-Home}
  tecla "x"
  ctrl s
  sleep 1
  printf "$2" > "$T/esperado"
  if cmp -s "$T/esperado" "$T/soltos/$1"; then echo "ok: editar mantém o formato de $1"
  else echo "FALHA: editar mudou o formato de $1"; od -c "$T/soltos/$1"; FALHAS=1; fi
  fechar
}
editar crlf.md 'x# um\r\n\r\ndois\r\n'
editar semfim.txt 'xum\ndois'
# no início absoluto o cursor fica antes do BOM (comportamento do original): digita no fim
editar bom.txt '\357\273\277um\ndoisx\n' End

# Rascunho não se perde: digitar, fechar sem salvar, reabrir
abrir "$T/soltos/mercado.txt"
antes=$(sha256sum < "$T/soltos/mercado.txt")
ctrl Home
tecla "rascunho "
sleep 5
pkill -x norvald-editor; sleep 1
abrir
foto 08-rascunho
confere "o arquivo não foi salvo sozinho fora das Notas" test "$antes" = "$(sha256sum < "$T/soltos/mercado.txt")"
confere "o rascunho está guardado" grep -rq "rascunho" "$T/data/norvald-editor"
pkill -x norvald-editor; sleep 1

grep -iE "critical|segmentation|Gtk-WARNING|GLib.*WARNING" "$SAIDA/app.log" | sort | uniq -c | head -40
kill $TECLADO $SWAY
exit $FALHAS
