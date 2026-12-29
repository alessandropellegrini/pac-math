#---------------------------------------------------------------------------------
# Pac-Math unified Makefile (Nintendo Wii + WebAssembly + Game Boy Advance)
#   make        -> builds Wii, Web, and GBA deliverables under dist/
#   make wii    -> builds Nintendo Wii package (dist/wii/apps/pacman_math/)
#   make web    -> builds WebAssembly bundle (dist/web/)
#   make gba    -> builds Game Boy Advance ROM (dist/gba/pacman.gba)
#   make test   -> runs host-side C99 unit tests
#   make sd     -> builds Wii package + icon and verifies dist/wii/apps/pacman_math/
#   make run    -> launches dist/wii/apps/pacman_math/boot.dol in Dolphin Emulator
#   make serve  -> serves dist/web/ on http://localhost:8080
#   make clean  -> removes all build and dist artifacts
#---------------------------------------------------------------------------------
.SUFFIXES:
.SECONDARY:

export DEVKITPRO ?= /opt/devkitpro
export DEVKITPPC ?= $(DEVKITPRO)/devkitPPC
export DEVKITARM ?= $(DEVKITPRO)/devkitARM
export PATH := $(DEVKITPPC)/bin:$(DEVKITARM)/bin:$(DEVKITPRO)/tools/bin:$(PATH)

TARGET      := pacman
WII_BUILD   := build/wii
GBA_BUILD   := build/gba
DIST_DIR    := dist
DIST_WII    := $(DIST_DIR)/wii/apps/pacman_math
DIST_WEB    := $(DIST_DIR)/web
DIST_GBA    := $(DIST_DIR)/gba
APP_DIR     := apps/pacman_math
WEB_DIR     := web
INCLUDES    := include
CORE_DIR    := source/core
WII_DIR     := source/platform/wii
WASM_DIR    := source/platform/wasm
GBA_DIR     := source/platform/gba

#---------------------------------------------------------------------------------
# Inner recursive Wii build (invoked inside build/wii)
#---------------------------------------------------------------------------------
ifeq ($(WII_INNER),1)

include $(DEVKITPPC)/wii_rules

CFLAGS   := -g -O2 -Wall -Wextra -std=c99 $(MACHDEP) $(INCLUDE)
CXXFLAGS := $(CFLAGS)
LDFLAGS  := -g $(MACHDEP) -Wl,-Map,$(notdir $@).map
LIBS     := -lfat -lasnd -lwiiuse -lbte -logc -lm
DEPENDS  := $(OFILES:.o=.d)

$(OUTPUT).dol: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
# Inner recursive GBA build (invoked inside build/gba)
#---------------------------------------------------------------------------------
else ifeq ($(GBA_INNER),1)

include $(DEVKITARM)/gba_rules

ARCH     := -mthumb -mthumb-interwork
CFLAGS   := -g -O2 -Wall -Wextra -std=gnu99 -mcpu=arm7tdmi -mtune=arm7tdmi -D__GBA__ $(ARCH) $(INCLUDE)
CXXFLAGS := $(CFLAGS)
LDFLAGS  := -g $(ARCH) -Wl,-Map,$(notdir $@).map
LIBS     := -lgba -lm
GAME_TITLE := PAC-MATH
GAME_CODE  := PMTH
MAKER_CODE := 01
DEPENDS  := $(OFILES:.o=.d)

$(OUTPUT).gba: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
# Outer multi-target build
#---------------------------------------------------------------------------------
else

EMCC        ?= emcc
CORE_SRCS   := $(wildcard $(CORE_DIR)/*.c)
WII_SRCS    := $(wildcard $(WII_DIR)/*.c)
WASM_SRCS   := $(wildcard $(WASM_DIR)/*.c)
GBA_SRCS    := $(wildcard $(GBA_DIR)/*.c)

export OUTPUT  := $(CURDIR)/$(TARGET)
export VPATH   := $(CURDIR)/$(CORE_DIR) $(CURDIR)/$(WII_DIR)
export DEPSDIR := $(CURDIR)/$(WII_BUILD)
export INCLUDE := -I$(CURDIR)/$(INCLUDES) -I$(DEVKITPRO)/libogc/include
export LIBPATHS := -L$(DEVKITPRO)/libogc/lib/wii
export OFILES  := $(notdir $(CORE_SRCS:.c=.o)) $(notdir $(WII_SRCS:.c=.o))
export LD      := $(DEVKITPPC)/bin/powerpc-eabi-gcc

.PHONY: all wii web gba test sd run serve clean

all: wii web gba

wii: $(APP_DIR)/icon.png
	@mkdir -p $(WII_BUILD) $(DIST_WII)
	@$(MAKE) --no-print-directory WII_INNER=1 \
		OUTPUT="$(CURDIR)/$(WII_BUILD)/$(TARGET)" \
		-C $(WII_BUILD) -f $(CURDIR)/Makefile $(CURDIR)/$(WII_BUILD)/$(TARGET).dol
	@cp $(WII_BUILD)/$(TARGET).dol $(DIST_WII)/boot.dol
	@cp $(APP_DIR)/meta.xml $(DIST_WII)/meta.xml
	@cp $(APP_DIR)/icon.png $(DIST_WII)/icon.png
	@echo "Built $(DIST_WII)/boot.dol"

gba:
	@mkdir -p $(GBA_BUILD) $(DIST_GBA)
	@$(MAKE) --no-print-directory GBA_INNER=1 \
		OUTPUT="$(CURDIR)/$(GBA_BUILD)/$(TARGET)" \
		VPATH="$(CURDIR)/$(CORE_DIR) $(CURDIR)/$(GBA_DIR)" \
		DEPSDIR="$(CURDIR)/$(GBA_BUILD)" \
		INCLUDE="-I$(CURDIR)/$(INCLUDES) -I$(DEVKITPRO)/libgba/include" \
		LIBPATHS="-L$(DEVKITPRO)/libgba/lib" \
		OFILES="$(notdir $(CORE_SRCS:.c=.o)) $(notdir $(GBA_SRCS:.c=.o))" \
		LD="$(DEVKITARM)/bin/arm-none-eabi-gcc" \
		OBJCOPY="$(DEVKITARM)/bin/arm-none-eabi-objcopy" \
		-C $(GBA_BUILD) -f $(CURDIR)/Makefile $(CURDIR)/$(GBA_BUILD)/$(TARGET).gba
	@cp $(GBA_BUILD)/$(TARGET).gba $(DIST_GBA)/$(TARGET).gba
	@echo "Built $(DIST_GBA)/$(TARGET).gba"

web: $(DIST_WEB)/index.html $(DIST_WEB)/pacman.js $(DIST_WEB)/pacmath_standalone.html

$(DIST_WEB)/index.html: $(WEB_DIR)/index.html
	@mkdir -p $(DIST_WEB)
	@cp $(WEB_DIR)/index.html $(DIST_WEB)/index.html
	@echo "Copied $(DIST_WEB)/index.html"

$(DIST_WEB)/pacman.js: $(CORE_SRCS) $(WASM_SRCS) $(wildcard $(INCLUDES)/*.h)
	@mkdir -p $(DIST_WEB)
	$(EMCC) -O2 -std=c99 -Wall -Wextra -I$(INCLUDES) \
		$(CORE_SRCS) $(WASM_SRCS) \
		-o $(DIST_WEB)/pacman.js \
		-s WASM=1 \
		-s EXPORTED_FUNCTIONS='["_main","_wasm_touch_dir","_wasm_touch_swipe","_wasm_touch_confirm","_wasm_touch_pause"]' \
		-s EXPORTED_RUNTIME_METHODS='["UTF8ToString","stringToUTF8","lengthBytesUTF8"]' \
		-lm
	@echo "Built $(DIST_WEB)/pacman.js and $(DIST_WEB)/pacman.wasm"

$(DIST_WEB)/pacmath_standalone.html: $(CORE_SRCS) $(WASM_SRCS) $(wildcard $(INCLUDES)/*.h) $(WEB_DIR)/index.html
	@mkdir -p build/wasm $(DIST_WEB)
	$(EMCC) -O2 -std=c99 -Wall -Wextra -I$(INCLUDES) \
		$(CORE_SRCS) $(WASM_SRCS) \
		-o build/wasm/pacman_single.js \
		-s WASM=1 \
		-s SINGLE_FILE=1 \
		-s EXPORTED_FUNCTIONS='["_main","_wasm_touch_dir","_wasm_touch_swipe","_wasm_touch_confirm","_wasm_touch_pause"]' \
		-s EXPORTED_RUNTIME_METHODS='["UTF8ToString","stringToUTF8","lengthBytesUTF8"]' \
		-lm
	@python3 -c 'import pathlib; html=pathlib.Path("$(WEB_DIR)/index.html").read_text(); js=pathlib.Path("build/wasm/pacman_single.js").read_text(); tag="<script src=\"pacman.js\"></script>"; assert tag in html; pathlib.Path("$(DIST_WEB)/pacmath_standalone.html").write_text(html.replace(tag, "<script>\n"+js+"\n</script>"))'
	@echo "Built $(DIST_WEB)/pacmath_standalone.html (standalone, no server needed)"

test:
	@mkdir -p build
	clang -std=c99 -Wall -Wextra -Werror -O2 -I$(INCLUDES) \
		tests/test_game.c $(CORE_SRCS) \
		-o build/test_game -lm
	./build/test_game

$(APP_DIR)/icon.png: tools/make_icon.py
	@mkdir -p $(APP_DIR)
	python3 tools/make_icon.py $(APP_DIR)/icon.png

sd: wii
	@test -f $(DIST_WII)/boot.dol
	@test -f $(DIST_WII)/meta.xml
	@test -f $(DIST_WII)/icon.png
	@echo "SD card package ready in $(DIST_WII)/"
	@ls -lh $(DIST_WII)/

run: wii
	/Applications/Dolphin.app/Contents/MacOS/Dolphin -e $(CURDIR)/$(DIST_WII)/boot.dol

serve: web
	python3 -m http.server 8080 --directory $(DIST_WEB)

clean:
	@echo clean ...
	@rm -fr build $(DIST_DIR) $(TARGET).elf $(TARGET).dol $(TARGET).gba $(APP_DIR)/boot.dol \
		$(WEB_DIR)/pacman.js $(WEB_DIR)/pacman.wasm $(WEB_DIR)/pacmath_standalone.html

endif
