#!/usr/bin/env python3
"""
obtener_datos.py - Extrae los datos del juego original "15 x 15" (NIKITA Ltd., 1996)
desde TU copia del juego DOS y los deja listos para compilar el port.

Los graficos, sonidos y textos del juego tienen copyright de NIKITA Ltd. &
IFTECH Software AB, por eso NO se incluyen en este repositorio.

Uso:
    python3 tools/obtener_datos.py <juego>                 # copia los datos a data/
    python3 tools/obtener_datos.py <juego> --png extraido  # ademas exporta imagenes PNG y sonidos WAV

    <juego> puede ser el .zip original (por ejemplo 15-x-15_DOS_EN.zip)
            o la carpeta donde esta instalado (la que contiene PUZZLE.EXE).

Que hace:
    1. Busca puzlib, puz1.dat, puz2.dat y puz3.dat (sin importar mayusculas ni subcarpetas).
    2. Comprueba que sean contenedores "NL" validos y compara su SHA-256 con la version conocida.
    3. Los copia a data/  (de ahi los toma "make" para incrustarlos en el ejecutable).
    4. Genera el icono res/15x15.ico a partir del sprite del sabio (requiere Pillow).
    5. Con --png, descifra y descomprime cada recurso y guarda las imagenes como PNG
       (con su paleta correcta) y los sonidos como WAV.

Requisitos: Python 3.7+.  Pillow solo para el icono y --png  (pip install pillow).
"""
import argparse
import hashlib
import os
import struct
import sys
import wave
import zipfile

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ARCHIVOS = ["puzlib", "puz1.dat", "puz2.dat", "puz3.dat"]

# Version inglesa distribuida como 15-x-15_DOS_EN.zip
SHA256_CONOCIDO = {
    "puzlib":   "34368c5033a0737443480eff6487e9da62bc7b4d873269a4c803a9818eff23bb",
    "puz1.dat": "dd686079d321846acb8b05878da167b3f101735398ccadcb45037081b808d90c",
    "puz2.dat": "b67bacce6c12f4c0996a42da3ee3200dded0ee6bb7cbf1ea072efb0cb91d9823",
    "puz3.dat": "0562362d34405534272e856236cd274a25e9412815b6195cc77a11bf2dd7fd22",
}


# ------------------------------------------------------------------ lectura del juego
def leer_del_zip(ruta):
    encontrados = {}
    with zipfile.ZipFile(ruta) as z:
        for nombre in z.namelist():
            base = nombre.replace("\\", "/").rsplit("/", 1)[-1].lower()
            if base in ARCHIVOS and base not in encontrados:
                encontrados[base] = z.read(nombre)
    return encontrados


def leer_de_carpeta(ruta):
    encontrados = {}
    for carpeta, _, archivos in os.walk(ruta):
        for a in archivos:
            base = a.lower()
            if base in ARCHIVOS and base not in encontrados:
                with open(os.path.join(carpeta, a), "rb") as f:
                    encontrados[base] = f.read()
    return encontrados


# ------------------------------------------------------------------ formato NL (igual que src/nlarc.c)
def descifrar_directorio(buf, largo):
    """Rutina 0x0A9A3 de PUZZLE.EXE."""
    out = bytearray()
    ah, dh, cx, hi, i = 0x11, 0, largo & 0xFFFF, largo >> 16, 0
    while True:
        al = buf[i]
        bh = ah ^ (cx & 0xFF)
        al = (al - dh - bh) & 0xFF
        ah = al
        dh = (dh + 0x0F) & 0xFF
        out.append(al)
        i += 1
        cx = (cx - 1) & 0xFFFF
        if cx == 0:
            hi -= 1
            if hi < 0:
                break
    return bytes(out)


def lzss(src, maximo):
    """Rutina 0x0B926: LZSS de Okumura con los bytes de entrada negados."""
    src = bytes((~b) & 0xFF for b in src)
    ring = bytearray(4096)
    r, flags, i, n = 0xFEE, 0, 0, len(src)
    out = bytearray()
    while i < n and len(out) < maximo:
        flags >>= 1
        if not flags & 0x100:
            flags = src[i] | 0xFF00
            i += 1
        if flags & 1:
            if i >= n:
                break
            c = src[i]
            i += 1
            out.append(c)
            ring[r] = c
            r = (r + 1) & 0xFFF
        else:
            if i + 1 >= n:
                break
            b1, b2 = src[i], src[i + 1]
            i += 2
            pos = b1 | ((b2 & 0xF0) << 4)
            for k in range((b2 & 0x0F) + 3):
                c = ring[(pos + k) & 0xFFF]
                out.append(c)
                ring[r] = c
                r = (r + 1) & 0xFFF
    return bytes(out)


def abrir_nl(datos):
    n = struct.unpack("<H", datos[2:4])[0]
    raw = descifrar_directorio(datos[4:4 + 26 * n], 26 * n)
    recursos = {}
    for k in range(n):
        e = raw[k * 26:(k + 1) * 26]
        nombre = e[:12].split(b"\0")[0].decode("latin1")
        parrafos, off, largo = struct.unpack("<HII", e[16:26])
        if nombre and nombre.isprintable():
            recursos[nombre] = lzss(datos[off:off + largo], parrafos * 16)
    return recursos


# ------------------------------------------------------------------ conversion a PNG / WAV
def paleta(datos):
    return [((c & 63) << 2) | ((c & 63) >> 4) for c in datos[:768]]


def ngb_a_imagen(datos, pal):
    from PIL import Image
    x1, y1, x2, y2 = struct.unpack("<4H", datos[:8])
    w, h = x2 - x1 + 1, y2 - y1 + 1
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    px = im.load()
    i, x, y = 20, 0, 0
    while i + 1 < len(datos) and y < h:
        c, v = datos[i], datos[i + 1]
        i += 2
        if c == 0 and v == 0:
            y, x = y + 1, 0
            continue
        for _ in range(c):
            if x < w:
                px[x, y] = tuple(pal[v * 3:v * 3 + 3]) + (255,)
            x += 1
    return im


def snd_a_wav(datos, ruta, frecuencia=11025):
    pcm = bytes(((b + 128) & 0xFF) for b in datos[8:])   # int8 -> uint8
    with wave.open(ruta, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(1)
        w.setframerate(frecuencia)
        w.writeframes(pcm)


def generar_icono(lib):
    try:
        from PIL import Image
    except ImportError:
        print("  (sin Pillow: no se genera el icono; el .exe de Windows saldra sin icono)")
        return
    sabio = ngb_a_imagen(lib["A2.NGB"], paleta(lib["NEW.PAL"]))
    lado = max(sabio.size)
    lienzo = Image.new("RGBA", (lado, lado), (0, 0, 0, 255))
    lienzo.paste(sabio, ((lado - sabio.width) // 2, (lado - sabio.height) // 2))
    lienzo = lienzo.resize((64, 64), Image.NEAREST)
    destino = os.path.join(RAIZ, "res", "15x15.ico")
    lienzo.save(destino, sizes=[(16, 16), (32, 32), (48, 48), (64, 64)])
    print("  icono       ->", os.path.relpath(destino, RAIZ))


def exportar(contenedores, carpeta_salida):
    try:
        from PIL import Image  # noqa: F401
    except ImportError:
        sys.exit("Para --png hace falta Pillow:  pip install pillow")
    lib = contenedores["puzlib"]
    pales = {p: paleta(lib[p]) for p in ("NEW.PAL", "LABEL.PAL", "Y.PAL")}
    pal_de = {"YOUNG.NGB": "Y.PAL", "L1.NGB": "LABEL.PAL", "L3.NGB": "LABEL.PAL", "COPYRIGH.NGB": "LABEL.PAL"}
    total_png = total_wav = 0
    for archivo in ARCHIVOS:
        sub = os.path.join(carpeta_salida, archivo.replace(".", "_"))
        os.makedirs(sub, exist_ok=True)
        for nombre, datos in contenedores[archivo].items():
            base = os.path.join(sub, os.path.splitext(nombre)[0])
            if nombre.upper().endswith(".NGB"):
                ngb_a_imagen(datos, pales[pal_de.get(nombre.upper(), "NEW.PAL")]).save(base + ".png")
                total_png += 1
            elif nombre.upper().endswith(".SND"):
                snd_a_wav(datos, base + ".wav")
                total_wav += 1
    print(f"  exportados  -> {carpeta_salida}/  ({total_png} PNG, {total_wav} WAV)")


# ------------------------------------------------------------------ principal
def main():
    ap = argparse.ArgumentParser(description="Extrae los datos del juego original 15 x 15 para compilar el port.")
    ap.add_argument("juego", help=".zip original o carpeta del juego (donde esta PUZZLE.EXE)")
    ap.add_argument("--png", metavar="CARPETA", help="exportar tambien imagenes (PNG) y sonidos (WAV) a CARPETA")
    args = ap.parse_args()

    if os.path.isdir(args.juego):
        encontrados = leer_de_carpeta(args.juego)
    elif zipfile.is_zipfile(args.juego):
        encontrados = leer_del_zip(args.juego)
    else:
        sys.exit(f"No encuentro '{args.juego}' (debe ser el .zip original o la carpeta del juego).")

    faltan = [a for a in ARCHIVOS if a not in encontrados]
    if faltan:
        sys.exit("No se encontraron estos archivos del juego: " + ", ".join(faltan))

    print("Datos del juego original:")
    contenedores = {}
    for a in ARCHIVOS:
        datos = encontrados[a]
        if datos[:2] != b"NL":
            sys.exit(f"  {a}: no es un contenedor NL valido (archivo danado o de otro juego).")
        h = hashlib.sha256(datos).hexdigest()
        estado = "OK" if h == SHA256_CONOCIDO[a] else "AVISO: version distinta a la conocida"
        contenedores[a] = abrir_nl(datos)
        with open(os.path.join(RAIZ, "data", a), "wb") as f:
            f.write(datos)
        print(f"  {a:9s} {len(datos):7d} bytes  {len(contenedores[a]):2d} recursos  {estado}")

    generar_icono(contenedores["puzlib"])
    if args.png:
        exportar(contenedores, args.png)
    print("Listo. Ahora compila con:  make")


if __name__ == "__main__":
    main()
