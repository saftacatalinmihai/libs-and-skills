# Lanternreach
#   make            the server and the client (needs raylib 6, see RAYLIB)
#   make play       plays alone, or joins a server from the title screen
#   make serve      a server on port 7777, for native clients and, after `make web`, for browsers
#   make hot-play   the client with its code swapped while it runs: F6 in the game, or `make hot`
#   make web        build/web/index.html, one file that also plays alone without a server
#   make test       everything that can be checked without a window, under sanitizers
#   make sound      renders the music and every effect and measures them
#   make crowd      five hundred bots against a server on this machine

CC      ?= gcc
BUILD   := build
OBJ     := $(BUILD)/obj
MARSHAL := ../../vendor/marshal
STREAM  := ../../libs/marshal_stream
RADIAL  := ../../libs/marshal_raylib_ui
MARSHAL_SRCS := $(wildcard $(MARSHAL)/*.c)
MARSHAL_OBJS := $(patsubst $(MARSHAL)/%.c,$(OBJ)/%.o,$(MARSHAL_SRCS))

# raylib: the installed one, or RAYLIB=/path/to/raylib/src holding raylib.h and libraylib.a
RAYLIB  ?=
ifeq ($(RAYLIB),)
RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib 2>/dev/null)
RAYLIB_LIBS   := $(shell pkg-config --libs --static raylib 2>/dev/null || echo -lraylib -lGL -lX11 -lpthread -lrt)
else
RAYLIB_CFLAGS := -isystem $(RAYLIB)
RAYLIB_LIBS   := $(if $(RAYLIB_A),$(RAYLIB_A),$(RAYLIB)/libraylib.a) -lGL -lX11
endif

# -ffp-contract=off: client and server must agree on every bit of a step
WARN    := -Wall -Wextra -Wno-unused-function -Wno-misleading-indentation -Wno-missing-field-initializers -Wno-unused-parameter
FLAGS   := -std=gnu99 -O2 -g $(WARN) -ffp-contract=off -Isrc -isystem $(MARSHAL) -I$(STREAM)
CLIENT  := $(FLAGS) $(RAYLIB_CFLAGS) -I$(RADIAL)
SAFE    := $(FLAGS) -O1 -fsanitize=address,undefined -fno-omit-frame-pointer
SIM     := $(wildcard src/*.h) src/sim.c src/hall.c
SEEN    := $(wildcard src/client/*.h) $(wildcard src/*.h)
LIBS    := -lm -lpthread -ldl -lrt

.PHONY: all play serve hot hot-play web test sound crowd clean cheats
all: $(BUILD)/lanternreach-server $(BUILD)/lanternreach

$(OBJ) $(BUILD)/pic $(BUILD)/web $(BUILD)/web/obj:
	mkdir -p $@
$(OBJ)/%.o: $(MARSHAL)/%.c | $(OBJ)
	$(CC) -O1 -g -w -fPIC -I$(MARSHAL) -c $< -o $@

# ---- server ----
$(BUILD)/store.o: src/store.c $(wildcard src/*.h) | $(OBJ)
	$(CC) $(FLAGS) -fPIC -c $< -o $@
$(BUILD)/lanternreach-server: src/server.c $(SIM) $(BUILD)/store.o $(MARSHAL_OBJS)
	$(CC) $(FLAGS) $< $(BUILD)/store.o $(MARSHAL_OBJS) $(LIBS) -o $@
serve: $(BUILD)/lanternreach-server
	./$< --save $(BUILD)/world.marshal --rules $(BUILD)/rules.marshal --web $(BUILD)/web

# ---- client ----
$(BUILD)/solo.o: src/client/solo.c $(SIM) | $(OBJ)
	$(CC) $(FLAGS) -fPIC $(CHEATS) -c $< -o $@
$(BUILD)/tune.o: src/client/tune.c src/client/tune.h | $(OBJ)
	$(CC) $(CLIENT) -w -fPIC -c $< -o $@
$(BUILD)/client.o: src/client/client.c $(SEEN) | $(OBJ)
	$(CC) $(CLIENT) $(CHEATS) -c $< -o $@
$(BUILD)/lanternreach: $(BUILD)/client.o $(BUILD)/solo.o $(BUILD)/tune.o $(BUILD)/store.o $(MARSHAL_OBJS)
	$(CC) $^ $(RAYLIB_LIBS) $(LIBS) -o $@
play: $(BUILD)/lanternreach
	./$<

# ---- code swapped while it runs; raylib stays in the host, the game borrows its symbols ----
$(BUILD)/liblanternreach.so: src/client/client.c $(SEEN) $(BUILD)/solo.o $(BUILD)/tune.o $(BUILD)/store.o $(MARSHAL_OBJS)
	$(CC) $(CLIENT) -DLR_LIBRARY -fPIC -shared $< $(BUILD)/solo.o $(BUILD)/tune.o $(BUILD)/store.o $(MARSHAL_OBJS) -lm -o $@.tmp
	mv $@.tmp $@
$(BUILD)/lanternreach-hot: src/client/host.c | $(OBJ)
	$(CC) $(CLIENT) -rdynamic $< -Wl,--whole-archive $(filter %.a,$(RAYLIB_LIBS)) -Wl,--no-whole-archive $(filter-out %.a,$(RAYLIB_LIBS)) $(LIBS) -o $@
hot: $(BUILD)/liblanternreach.so
hot-play: $(BUILD)/lanternreach-hot hot
	./$<

# ---- browser: Emscripten 4 or newer in the path, raylib built for the web with GLES3 ----
#   make -C raylib/src PLATFORM=PLATFORM_WEB GRAPHICS=GRAPHICS_API_OPENGL_ES3 CC=emcc AR=emar
EMCC       ?= emcc
RAYLIB_WEB ?= $(RAYLIB)/libraylib.web.a
WEB_FLAGS  := -std=gnu99 -O3 -DPLATFORM_WEB -DGRAPHICS_API_OPENGL_ES3 -ffp-contract=off -w -Isrc -isystem $(MARSHAL) -I$(STREAM) -I$(RADIAL) -isystem $(RAYLIB)
WEB_OBJS   := $(patsubst $(MARSHAL)/%.c,$(BUILD)/web/obj/%.o,$(MARSHAL_SRCS)) $(addprefix $(BUILD)/web/obj/,store.o solo.o tune.o client.o)
$(BUILD)/web/obj/%.o: $(MARSHAL)/%.c | $(BUILD)/web/obj
	$(EMCC) -O2 -w -I$(MARSHAL) -c $< -o $@
$(BUILD)/web/obj/store.o: src/store.c $(wildcard src/*.h) | $(BUILD)/web/obj
	$(EMCC) $(WEB_FLAGS) -c $< -o $@
$(BUILD)/web/obj/solo.o: src/client/solo.c $(SIM) | $(BUILD)/web/obj
	$(EMCC) $(WEB_FLAGS) -c $< -o $@
$(BUILD)/web/obj/tune.o: src/client/tune.c src/client/tune.h | $(BUILD)/web/obj
	$(EMCC) $(WEB_FLAGS) -c $< -o $@
$(BUILD)/web/obj/client.o: src/client/client.c $(SEEN) | $(BUILD)/web/obj
	$(EMCC) $(WEB_FLAGS) -c $< -o $@
$(BUILD)/web/index.html: $(WEB_OBJS) web/shell.html $(wildcard assets/*)
	$(EMCC) -O3 $(WEB_OBJS) $(RAYLIB_WEB) -lwebsocket.js -lidbfs.js -sUSE_GLFW=3 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sFULL_ES3=1 \
	  -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=201326592 -sSTACK_SIZE=4194304 -sFORCE_FILESYSTEM=1 -sSINGLE_FILE=1 -sSINGLE_FILE_BINARY_ENCODE=0 -sENVIRONMENT=web \
	  -sEXPORTED_FUNCTIONS=_main,_web_ready,_web_leaving -sEXPORTED_RUNTIME_METHODS=FS,IDBFS -sMINIFY_HTML=0 --embed-file assets@/assets --shell-file web/shell.html -o $@
web: $(BUILD)/web/index.html

# ---- checks ----
TESTS := $(addprefix $(BUILD)/,sim_test descent_test store_test hall_test fuzz_test lodge_test watch_test travellers_test throng_test hold_test)
$(BUILD)/store_safe.o: src/store.c $(wildcard src/*.h) | $(OBJ)
	$(CC) $(SAFE) -c $< -o $@
$(BUILD)/%_test: tests/%_test.c $(SIM) $(BUILD)/store_safe.o $(MARSHAL_OBJS)
	$(CC) $(SAFE) $< $(BUILD)/store_safe.o $(MARSHAL_OBJS) $(LIBS) -o $@
# the tests let the system take back their worlds, hence no leak check
.PHONY: $(TESTS:%=run-%)
$(TESTS:%=run-%): run-%: %
	ASAN_OPTIONS=detect_leaks=0 ./$<
# the real server against browsers that flood it
$(BUILD)/server_test: tests/server_test.c | $(OBJ)
	$(CC) $(FLAGS) $< -o $@
.PHONY: run-server
run-server: $(BUILD)/server_test $(BUILD)/lanternreach-server
	./$< $(BUILD)/lanternreach-server
test: $(TESTS:%=run-%) run-server
# every tune and effect, measured without a loudspeaker; needs raylib's headers only for its types
$(BUILD)/sound_test: tests/sound_test.c $(SEEN) | $(OBJ)
	$(CC) $(CLIENT) -w -ffunction-sections -Wl,--gc-sections $< $(RAYLIB_LIBS) $(LIBS) -o $@
sound: $(BUILD)/sound_test
	./$<
$(BUILD)/crowd: tests/crowd.c $(SIM) | $(OBJ)
	$(CC) $(FLAGS) $< -lm -o $@
crowd: $(BUILD)/crowd
	./$< 500

clean:
	rm -rf $(BUILD)
