# Tollmere, an original grid puzzle game for a very large number of players at once.
#   make test      rules, isles, the shared world (GCC, sanitizers)
#   make           desktop build, plays alone          (raylib: RAYLIB=path to its src)
#   make web       browser build in build/web          (EMSDK=path, RAYLIB_WEB=path to raylib/src)
#   make alone     one file, build/Tollmere.html, plays alone, needs no server
#   make server    build/tollmere-server
#   make online    web and server; then ./build/tollmere-server and open http://127.0.0.1:8788/
#   make web-deps  fetches the pinned Emscripten and raylib into vendor/ (about 1.7 GB)
BUILD   := build
ROOT    := ../..
STREAM  := $(ROOT)/libs/marshal_stream
UI      := $(ROOT)/libs/marshal_raylib_ui
MARSHAL := $(ROOT)/vendor/marshal
CC      := gcc
WARN    := -Wall -Wextra -Wno-unused-function -isystem $(STREAM)
RAYLIB        ?= vendor/raylib/src
RAYLIB_WEB    ?= vendor/raylib-web/src
EMSDK         ?= $(abspath vendor/emsdk)
RAYLIB_COMMIT := 02566453880e06bec97f5b8160fa6fe1e98397ca
EMSDK_VERSION := 7.0.5
EMCC    := EM_CONFIG=$(EMSDK)/.emscripten $(EMSDK)/upstream/emscripten/emcc
RULES   := src/rules.h src/levels.h src/world_map.h src/wire.h src/mere.h
GAME    := src/game.c src/shapes.h src/place.h src/render.h src/shaders.h src/look.h src/sound.h $(RULES)
INCLUDE := -Isrc -isystem $(STREAM) -isystem $(UI) -isystem $(MARSHAL)
MARSHAL_SRC := $(wildcard $(MARSHAL)/*.c)
MARSHAL_OBJ := $(patsubst $(MARSHAL)/%.c,$(BUILD)/obj/%.o,$(MARSHAL_SRC))
MARSHAL_WEB := $(patsubst $(MARSHAL)/%.c,$(BUILD)/webobj/%.o,$(MARSHAL_SRC))
WEB_FLAGS := -std=gnu99 -O2 -DPLATFORM_WEB -I$(RAYLIB_WEB) $(INCLUDE)
WEB_LINK  := -sUSE_GLFW=3 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 -sSTACK_SIZE=2097152 \
             -sEXPORTED_RUNTIME_METHODS=ccall,UTF8ToString,HEAPU8 -sMINIFY_HTML=0 --shell-file web/shell.html

.PHONY: all test server web alone online web-deps clean run
all: $(BUILD)/tollmere
run: all
	./$(BUILD)/tollmere
$(BUILD)/tollmere: $(GAME) $(MARSHAL_OBJ)
	$(CC) -std=gnu99 -O2 -g $(WARN) -Wno-missing-field-initializers $(INCLUDE) -isystem $(RAYLIB) src/game.c $(MARSHAL_OBJ) -o $@ $(RAYLIB)/libraylib.a -lGL -lX11 -lpthread -ldl -lrt -lm
$(BUILD)/obj/%.o: $(MARSHAL)/%.c
	@mkdir -p $(@D)
	$(CC) -O1 -w -I$(MARSHAL) -c $< -o $@
$(BUILD)/webobj/%.o: $(MARSHAL)/%.c
	@mkdir -p $(@D)
	$(EMCC) -O2 -w -I$(MARSHAL) -c $< -o $@

web: $(BUILD)/web/index.html.gz
$(BUILD)/web/index.html.gz: $(GAME) $(MARSHAL_WEB) web/shell.html
	@mkdir -p $(@D)
	$(EMCC) $(WEB_FLAGS) -w src/game.c $(MARSHAL_WEB) $(RAYLIB_WEB)/libraylib.web.a $(WEB_LINK) --preload-file fonts@fonts --exclude-file '*.txt' -o $(BUILD)/web/index.html
	cd $(@D) && gzip -9 -k -f index.js index.wasm index.data index.html
alone: $(BUILD)/Tollmere.html
$(BUILD)/Tollmere.html: $(GAME) $(MARSHAL_WEB) web/shell.html
	sed 's/<html lang="en">/<html lang="en" data-alone>/' web/shell.html > $(BUILD)/alone_shell.html
	$(EMCC) $(WEB_FLAGS) -w src/game.c $(MARSHAL_WEB) $(RAYLIB_WEB)/libraylib.web.a $(WEB_LINK) --shell-file $(BUILD)/alone_shell.html --embed-file fonts@fonts --exclude-file '*.txt' -sSINGLE_FILE=1 -o $@

server: $(BUILD)/tollmere-server
$(BUILD)/tollmere-server: server/server.c $(RULES)
	@mkdir -p $(@D)
	$(CC) -std=gnu99 -O2 -g $(WARN) server/server.c -o $@ -lpthread -lm
online: server web

test: $(BUILD)/isles_test $(BUILD)/mere_test
	./$(BUILD)/isles_test
	./$(BUILD)/mere_test
$(BUILD)/%_test: tests/%_test.c tools/solver.h $(RULES)
	@mkdir -p $(@D)
	$(CC) -std=c99 -O2 -g $(WARN) -fsanitize=address,undefined $< -o $@ -lm
$(BUILD)/crowd: tests/crowd.c src/wire.h
	$(CC) -std=gnu99 -O2 $(WARN) $< -o $@ -lm
$(BUILD)/forge: tools/forge.c tools/solver.h src/rules.h
	$(CC) -std=c99 -O3 $(WARN) $< -o $@

web-deps:
	mkdir -p vendor
	test -d vendor/raylib || git clone https://github.com/raysan5/raylib.git vendor/raylib
	git -C vendor/raylib checkout --quiet $(RAYLIB_COMMIT)
	test -d vendor/raylib-web || cp -r vendor/raylib vendor/raylib-web
	test -d vendor/emsdk || git clone https://github.com/emscripten-core/emsdk.git vendor/emsdk
	cd vendor/emsdk && ./emsdk install $(EMSDK_VERSION) && ./emsdk activate $(EMSDK_VERSION)
	$(MAKE) -C $(RAYLIB) PLATFORM=PLATFORM_DESKTOP
	. $(EMSDK)/emsdk_env.sh && $(MAKE) -C $(RAYLIB_WEB) PLATFORM=PLATFORM_WEB GRAPHICS=GRAPHICS_API_OPENGL_ES3 CC=emcc AR=emar -B
clean:
	rm -rf $(BUILD)
