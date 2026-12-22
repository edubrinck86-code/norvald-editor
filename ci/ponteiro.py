#!/usr/bin/env python3
"""Ponteiro virtual que fica vivo, para provar cliques no sway do CI.
uso: ponteiro.py LxA passo...   passos: x,y (anda) | clica | direito | espera:s | roda:N (dentes; negativo sobe) | segura | solta | aperta:N | larga:N (tecla evdev: 29 Ctrl, 42 Shift, 1 Esc) | foto:arq | se:x,y:min_brilho (para se a tela não estiver acesa ali)"""
import array, ctypes, os, socket, struct, subprocess, sys, time

R = os.environ["XDG_RUNTIME_DIR"]
if "GITHUB_ACTIONS" not in os.environ:
    sys.exit("só no CI: este ponteiro clica de verdade")
s = socket.socket(socket.AF_UNIX); s.connect(f"{R}/{os.environ['WAYLAND_DISPLAY']}")
def manda(obj, op, dado=b""):
    s.sendall(struct.pack("<II", obj, (8 + len(dado)) << 16 | op) + dado)
def texto(t):
    b = t.encode() + b"\0"; return struct.pack("<I", len(b)) + b + b"\0" * (-len(b) % 4)
manda(1, 1, struct.pack("<I", 2)); manda(1, 0, struct.pack("<I", 3))  # registry=2, sync=3
buf, nome, tec, seat = b"", None, None, None
while True:
    buf += s.recv(65536); fim = False
    while len(buf) >= 8:
        o, x = struct.unpack("<II", buf[:8]); n = x >> 16
        if len(buf) < n: break
        c, buf = buf[8:n], buf[n:]
        if o == 2 and x & 0xffff == 0:
            t = struct.unpack("<I", c[4:8])[0]
            if c[8:8 + t - 1] == b"zwlr_virtual_pointer_manager_v1": nome = struct.unpack("<I", c[:4])[0]
            if c[8:8 + t - 1] == b"zwp_virtual_keyboard_manager_v1": tec = struct.unpack("<I", c[:4])[0]
            if c[8:8 + t - 1] == b"wl_seat": seat = struct.unpack("<I", c[:4])[0]
        fim |= o == 3
    if fim: break
I = "zwlr_virtual_pointer_manager_v1"
manda(2, 0, struct.pack("<I", nome) + texto(I) + struct.pack("<II", 1, 4))
manda(4, 0, struct.pack("<II", 0, 5))
mods = 0
def teclado():
    """teclado virtual com o mapa padrão, só quando um passo pede"""
    x = ctypes.CDLL("libxkbcommon.so.0")
    x.xkb_context_new.restype = x.xkb_keymap_new_from_names.restype = x.xkb_keymap_get_as_string.restype = ctypes.c_void_p
    x.xkb_keymap_new_from_names.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int]; x.xkb_keymap_get_as_string.argtypes = [ctypes.c_void_p, ctypes.c_int]
    m = ctypes.string_at(x.xkb_keymap_get_as_string(x.xkb_keymap_new_from_names(x.xkb_context_new(0), None, 0), 1)) + b"\0"
    fd = os.memfd_create("mapa"); os.write(fd, m)
    manda(2, 0, struct.pack("<I", seat) + texto("wl_seat") + struct.pack("<II", 1, 6))
    manda(2, 0, struct.pack("<I", tec) + texto("zwp_virtual_keyboard_manager_v1") + struct.pack("<II", 1, 7))
    manda(7, 0, struct.pack("<II", 6, 8))
    s.sendmsg([struct.pack("<IIII", 8, 16 << 16, 1, len(m))], [(socket.SOL_SOCKET, socket.SCM_RIGHTS, array.array("i", [fd]))])
def tecla(n, e):
    global mods, pronto
    if not pronto: teclado(); pronto = True
    manda(8, 1, struct.pack("<III", ms(), n, e)); bit = {29: 4, 42: 1}.get(n, 0)
    if bit: mods = mods | bit if e else mods & ~bit; manda(8, 2, struct.pack("<IIII", mods, 0, 0, 0))
    time.sleep(.05)
pronto = False
L, A = map(int, sys.argv[1].split("x")); ms = lambda: int(time.monotonic() * 1000) & 0xffffffff; pos = [0, 0]
def anda(x, y):
    manda(5, 1, struct.pack("<IIIII", ms(), x, y, L, A)); manda(5, 4); time.sleep(.03)
def botao(b):
    for e in (1, 0):
        manda(5, 2, struct.pack("<III", ms(), b, e)); manda(5, 4); time.sleep(.06)
for p in sys.argv[2:]:
    if p == "clica": botao(272)
    elif p == "direito": botao(273)
    elif p.startswith("roda:"):
        for _ in range(abs(int(p[5:]))):
            d = 1 if int(p[5:]) > 0 else -1
            manda(5, 5, struct.pack("<I", 0)); manda(5, 7, struct.pack("<IIii", ms(), 0, d * 15 * 256, d)); manda(5, 4); time.sleep(.12)
    elif p in ("segura", "solta"): manda(5, 2, struct.pack("<III", ms(), 272, p == "segura")); manda(5, 4); time.sleep(.06)
    elif p.startswith(("aperta:", "larga:")): tecla(int(p.split(":")[1]), p[0] == "a")
    elif p.startswith("espera:"):
        fim = time.time() + float(p[7:])
        while time.time() < fim: anda(pos[0] + int(time.time() * 20) % 2, pos[1])  # a mão nunca fica parada de todo
    elif p.startswith("para:"): time.sleep(float(p[5:]))
    elif p.startswith("foto:"): subprocess.run(["grim", p[5:]])
    elif p.startswith("se:"):
        _, xy, m = p.split(":")
        px = subprocess.run(["grim", "-g", f"{xy} 1x1", "-t", "ppm", "-"], capture_output=True).stdout[-3:]
        if max(px) - min(px) > int(m): sys.exit(f"PAREI: painel fechado ali {tuple(px)}")
    else:
        d = list(map(int, p.split(",")))
        for i in range(1, 9): anda(pos[0] + (d[0] - pos[0]) * i // 8, pos[1] + (d[1] - pos[1]) * i // 8)
        pos = d
