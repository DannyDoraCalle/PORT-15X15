# ---------------------------------------------------------------
#  15 x 15  -  port a Windows / Linux en C99 + SDL2
#
#  Antes:  python3 tools/obtener_datos.py <zip o carpeta del juego original>
#
#  Linux  (gcc + libsdl2-dev):          make
#  Windows (MSYS2, terminal MINGW64):   make
#
#  Resultado:  15x15        (Linux)
#              15x15.exe    (Windows, autocontenido: no necesita SDL2.dll)
#
#  Otros objetivos:  make run   |   make clean
# ---------------------------------------------------------------

CC         ?= gcc
SDL2_CONFIG ?= sdl2-config
CFLAGS     ?= -std=c99 -O2 -Wall -Wextra -Wno-unused-parameter

SRC  = src/game.c src/nlarc.c src/gfx.c src/snd.c
HDR  = src/gfx.h src/nlarc.h src/snd.h
DATA = data/puzlib data/puz1.dat data/puz2.dat data/puz3.dat
GEN  = build/assets_data.c

ifeq ($(OS),Windows_NT)
    # Windows (MSYS2 MinGW): SDL2 enlazado estatico, icono y sin consola
    TARGET  = 15x15.exe
    BIN2C   = build/bin2c.exe
    WINDRES ?= windres
    # el icono lo genera tools/obtener_datos.py (si no existe, el .exe sale sin icono)
    RESOBJ  = $(if $(wildcard res/15x15.ico),build/icono.o)
    LIBS    = -static -mwindows $(shell $(SDL2_CONFIG) --static-libs)
else
    # Linux: SDL2 de la distribucion
    TARGET  = 15x15
    BIN2C   = build/bin2c
    RESOBJ  =
    LIBS    = $(shell $(SDL2_CONFIG) --libs) -lm
endif

all: $(TARGET)

build:
	mkdir -p build

# 0) los datos originales NO vienen en el repositorio (copyright de NIKITA Ltd.)
data/%:
	@echo ""
	@echo "  Falta el archivo de datos original: $@"
	@echo "  Extraelo de tu copia del juego con:"
	@echo "      python3 tools/obtener_datos.py ruta/al/15-x-15_DOS_EN.zip"
	@echo ""
	@exit 1

# 1) herramienta que convierte los .dat originales en arreglos C
$(BIN2C): tools/bin2c.c | build
	$(CC) -O2 -o $@ $<

# 2) datos del juego incrustados en el ejecutable
$(GEN): $(BIN2C) $(DATA)
	$(BIN2C) $@ asset_puzlib data/puzlib asset_puz1 data/puz1.dat \
	            asset_puz2 data/puz2.dat asset_puz3 data/puz3.dat

# 3) icono (solo Windows)
build/icono.o: res/15x15.rc res/15x15.ico | build
	$(WINDRES) -I res res/15x15.rc -o $@

# 4) juego
$(TARGET): $(SRC) $(HDR) $(GEN) $(RESOBJ)
	$(CC) $(CFLAGS) $(shell $(SDL2_CONFIG) --cflags) -o $@ $(SRC) $(GEN) $(RESOBJ) $(LIBS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf build 15x15 15x15.exe

.PHONY: all run clean
