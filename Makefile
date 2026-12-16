# Bella - Modern Game Studio
# Build natively on the Raspberry Pi 5:  make        (or: make run / make shot / make assets)
# Needs: libgbm-dev libegl-dev libgles-dev libdrm-dev zlib1g-dev  (and python3 to embed the shaders)
CC      ?= gcc
ARCH    := $(shell uname -m)
ifeq ($(ARCH),aarch64)
  CPUFLAGS := -mcpu=cortex-a76
else
  CPUFLAGS := -march=native
endif
CFLAGS  ?= -O2 -pipe $(CPUFLAGS) -std=gnu11 -D_GNU_SOURCE -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-misleading-indentation
INC     := -Isrc -Iengine -I/usr/include/libdrm
LIBS    := -lz -lEGL -lGLESv2 -lgbm -ldrm -lm -lpthread -ldl
ENGINE  := engine/gl.c engine/input.c engine/audio.c
SHADERS := $(wildcard shaders/*)

all: bin/bella

# GLSL files are embedded into a C header so the binary needs no shader files at run time.
src/sw_shaders.h: $(SHADERS) tools/embed.py
	python3 tools/embed.py

bin/bella: src/*.c src/*.h $(ENGINE) engine/*.h src/sw_shaders.h
	@mkdir -p bin
	$(CC) $(CFLAGS) $(INC) src/swell.c $(ENGINE) -o $@ $(LIBS)
	@strip --strip-unneeded $@ 2>/dev/null || true

# The prebaked assets/swell.pak and assets/font.bin are committed. Rebuild them only to change the art
# (needs python3 with numpy and Pillow; the font bake needs the Crimson Text TTFs, see tools/genfont.py).
assets:
	python3 tools/genassets.py
	python3 tools/genfont.py

run: all
	tools/play.sh bella

shot: all
	@mkdir -p shots
	SW_SCENE=1 bin/bella --headless --seconds 3 --shot shots/bella.ppm --shot-frame 120

size: all
	@ls -l bin/bella assets/swell.pak assets/font.bin | awk '{print $$5, $$9}'
	@cat src/*.c src/sw_core.h shaders/* | wc -c | awk '{print $$1, "bytes of source (excluding engine)"}'

clean:
	rm -f bin/bella

.PHONY: all assets run shot size clean
