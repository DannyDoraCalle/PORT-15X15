# 15 x 15: port a Windows / Linux

Reimplementación en **C99 + SDL2** del juego de MS-DOS *"15 x 15"* (NIKITA Ltd. & IFTECH Software AB, 1996),
un rompecabezas deslizante de imágenes en 3×3 o 4×4. Se hizo a partir de la **ingeniería inversa de `PUZZLE.EXE`**
(Borland C++, modo real de 16 bits). El port lee y decodifica los archivos de datos originales:
descifra el índice de los contenedores "NL" y descomprime el LZSS con bytes negados.

## ⚠️ Los datos del juego no están en este repositorio

Los gráficos, sonidos y textos del juego tienen **copyright de NIKITA Ltd. & IFTECH Software AB**.
Este repositorio contiene **solo el código del port**. Para compilarlo necesitas tu propia copia del juego DOS
(por ejemplo `15-x-15_DOS_EN.zip`). El script `tools/obtener_datos.py` saca de ahí lo necesario.

## Inicio rápido

```bash
# 1. Extraer los datos de tu copia del juego (el .zip o la carpeta donde está PUZZLE.EXE)
python3 tools/obtener_datos.py ruta/al/15-x-15_DOS_EN.zip

# 2. Compilar  (Linux: build-essential + libsdl2-dev  |  Windows: MSYS2 MINGW64)
make

# 3. Jugar
./15x15        # Linux
./15x15.exe    # Windows
```

Las instrucciones completas para cada sistema están en **[TUTORIAL_COMPILACION.md](TUTORIAL_COMPILACION.md)**.

## Script `tools/obtener_datos.py`

```
python3 tools/obtener_datos.py <juego>                  copia los datos a data/ y genera el icono
python3 tools/obtener_datos.py <juego> --png extraido   además exporta todas las imágenes (PNG) y sonidos (WAV)
```

Qué hace:

1. Busca `puzlib`, `puz1.dat`, `puz2.dat` y `puz3.dat` dentro del `.zip` o de la carpeta, sin importar mayúsculas ni subcarpetas.
2. Verifica que sean contenedores `NL` válidos y compara su **SHA-256** con la versión conocida.
3. Los copia a `data/`, de donde los toma `make` para incrustarlos en el ejecutable.
4. Genera `res/15x15.ico` (icono de Windows) a partir del sprite del sabio.
5. Con `--png`, descifra el índice, descomprime cada recurso y guarda **53 imágenes PNG** con su paleta correcta
   y **5 sonidos WAV**, organizados por archivo de origen.

Requisitos: Python 3.7+. Para el icono y `--png` hace falta **Pillow** (`pip install pillow`, o en Debian/Devuan
`sudo apt install python3-pil`). Sin Pillow el juego compila igual; solo el `.exe` de Windows sale sin icono.

| Archivo | SHA-256 (versión inglesa) |
|---|---|
| `puzlib`   | `34368c5033a0737443480eff6487e9da62bc7b4d873269a4c803a9818eff23bb` |
| `puz1.dat` | `dd686079d321846acb8b05878da167b3f101735398ccadcb45037081b808d90c` |
| `puz2.dat` | `b67bacce6c12f4c0996a42da3ee3200dded0ee6bb7cbf1ea072efb0cb91d9823` |
| `puz3.dat` | `0562362d34405534272e856236cd274a25e9412815b6195cc77a11bf2dd7fd22` |

El `.gitignore` excluye `data/`, el icono, la carpeta `extraido/` y los ejecutables, para que no se suba
material con copyright por accidente.

> **Nota:** los ejecutables compilados llevan los datos originales incrustados, así que **no los publiques**
> (por ejemplo, en *Releases* de GitHub). Cada quien compila el suyo con su propia copia del juego.

## Estructura

```
src/game.c              programa principal: pantallas, lógica del rompecabezas, récords
src/nlarc.c/.h          contenedores "NL": descifrado del directorio + descompresión LZSS
src/gfx.c/.h            modo VGA 13h (320x200, 256 colores), imágenes NGB, fuentes NGF, paletas
src/snd.c/.h            mezclador de efectos .SND
tools/bin2c.c           convierte los datos en arreglos C para incrustarlos en el ejecutable
tools/obtener_datos.py  extrae los datos (y opcionalmente PNG/WAV) de tu copia del juego
res/15x15.rc            recurso de versión e icono para Windows
data/                   (vacío en el repo) aquí van los datos originales
```

## Formatos del juego original

| Formato | Descripción | Rutina en `PUZZLE.EXE` |
|---|---|---|
| Contenedor **NL** | `"NL"` + nº de entradas + directorio de 26 bytes/entrada **cifrado** con clave móvil | `0x0A9A3` |
| Compresión | LZSS de Okumura (ventana 4096, inicio `0xFEE`) con **bytes de entrada negados** | `0x0B926` |
| **NGB** | imagen RLE por líneas, cabecera de 16 bytes, firma `AB CD EF 01` | |
| **NGF** | fuente de mapa de bits (1 bit por píxel) | |
| **PAL** | paleta VGA de 6 bits por canal | |
| **SND** | PCM de 8 bits con signo, ~11 kHz | |

---

*15 x 15* © 1996 NIKITA Ltd. & IFTECH Software AB. Programación: V. Mourogov, A. Okrug, N. Skripkin;
gráficos: O. Kostin, V. Mourogov; música: O. Madox.
Port con fines académicos: Daniela Dorantes Callejas, Ingeniería en Sistemas Computacionales, TecNM – ITSJR.
