# Single-command build & verification for libs-and-skills
#   make test             - run skills-check, synth-test, models-read-test, skill examples, stream C89/C++/Marshal, save, and server C89/C++ (ASan+UBSan)
#   make skills-check     - verify skill frontmatter, links, API names, and synced minimal_app.c
#   make synth-test       - strict C89/C++ tiny_synth.h tests and WAV render
#   make synth-demo       - write a tour of tiny_synth.h to build/tiny_synth.wav
#   make run-synth        - build and run the raylib tiny_synth player
#   make models-read-test - strict C89/C++ light_models.h reader tests and load_model example
#   make models-test      - shrink models and compare (requires libs/light_models/requirements.txt)
#   make models-viewer    - build the raylib light_models viewer
#   make together         - build the one-port server example and its terminal client
#   make together-web     - the same with a browser page, and run it (requires emcc)
#   make bench            - codec timings and bandwidth with and without Zstd
#   make coverage         - GCC + gcov coverage for stream_test.c in build/coverage/
#   make ui-check         - syntax-check marshal_raylib_ui.h & raylib examples (requires raylib headers)
#   make ui / hot / run-ui - build / rebuild module / launch Linux raylib demo
#   make clean            - remove build artifacts

CC      := gcc
CXX     := g++
BUILD   := build
OBJ     := $(BUILD)/obj
STREAM  := libs/marshal_stream
UI      := libs/marshal_raylib_ui
MODELS  := libs/light_models
PYTHON  ?= python3
SYNTH   := libs/tiny_synth
VENDOR  := vendor/marshal

STRICT_C89 := -std=c89 -pedantic -O1 -g -Wall -Wextra -Wsign-compare -Wsign-conversion -Werror -fsanitize=address,undefined
STRICT_C99 := -std=c99 -O1 -g -Wall -Wextra -Wsign-compare -Wsign-conversion -Werror -fsanitize=address,undefined
STRICT_CXX := -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined

MARSHAL_SRCS := $(wildcard $(VENDOR)/*.c)
MARSHAL_OBJS := $(patsubst $(VENDOR)/%.c,$(OBJ)/%.o,$(MARSHAL_SRCS))

RAYLIB_CFLAGS ?= $(shell pkg-config --cflags raylib 2>/dev/null)
RAYLIB_LIBS   ?= $(shell pkg-config --libs --static raylib 2>/dev/null || echo -lraylib -lGL -lX11 -lpthread -lrt)
UI_FLAGS := -Wall -Wextra -I$(UI) -isystem $(VENDOR) $(RAYLIB_CFLAGS)
UI_HEADERS := $(UI)/marshal_hot_api.h $(UI)/marshal_raylib_ui.h $(VENDOR)/marshal.h

SYNTH_HEADERS := $(SYNTH)/tiny_synth.h $(SYNTH)/examples/sounds.h

.PHONY: all test skills-check models-read-test models-test models-viewer synth-test synth-demo run-synth together together-web bench coverage ui-check ui hot run-ui clean

all: test

$(BUILD) $(OBJ):
	mkdir -p $@

$(OBJ)/%.o: $(VENDOR)/%.c | $(OBJ)
	$(CC) -g -O1 -w -I$(VENDOR) -c $< -o $@

# 1. Pure libc C89 minimal example (no zstd, no sockets, no Marshal)
$(BUILD)/minimal_multiplayer: skills/marshal-stream/examples/minimal_multiplayer.c $(STREAM)/marshal_stream.h | $(BUILD)
	$(CC) $(STRICT_C89) -I$(STREAM) $< -o $@ -lm

# 2. Strict C89 full library + UDP + Zstd + 30,000-iteration ASan/UBSan fuzzer
$(BUILD)/stream_c89_test: $(STREAM)/tests/stream_test.c $(STREAM)/marshal_stream.h | $(BUILD)
	$(CC) $(STRICT_C89) -D_POSIX_C_SOURCE=200809L -I$(STREAM) $< -o $@ -lzstd -lm

# 3. C++ header + implementation compatibility test
$(BUILD)/stream_cpp_test: $(STREAM)/tests/stream_test.c $(STREAM)/marshal_stream.h | $(BUILD)
	$(CXX) $(STRICT_CXX) -I$(STREAM) -x c++ $< -o $@ -lzstd -lm

# 4. C99 + vendored Marshal schema hash, struct verify, pointer bind, and config sync test
$(BUILD)/stream_marshal_test: $(STREAM)/tests/stream_test.c $(STREAM)/marshal_stream.h $(MARSHAL_OBJS) | $(BUILD)
	$(CC) $(STRICT_C99) -D_POSIX_C_SOURCE=200809L -DMARSHAL_STREAM_USE_MARSHAL -I$(STREAM) -isystem $(VENDOR) $< $(MARSHAL_OBJS) -o $@ -lzstd -lm

# 5. Save files: new struct versions, damage, a full disk, and being killed while writing
$(BUILD)/save_test: $(STREAM)/tests/save_test.c $(STREAM)/marshal_save.h $(MARSHAL_OBJS) | $(BUILD)
	$(CC) $(STRICT_C99) -D_POSIX_C_SOURCE=200809L -I$(STREAM) -isystem $(VENDOR) $< $(MARSHAL_OBJS) -o $@ -lm

# 6. The one-port server against real sockets, as strict C89 and as C++
SERVER_HEADERS := $(STREAM)/marshal_server.h $(STREAM)/marshal_client.h $(STREAM)/marshal_stream.h
$(BUILD)/server_c89_test: $(STREAM)/tests/server_test.c $(SERVER_HEADERS) | $(BUILD)
	$(CC) $(STRICT_C89) -D_POSIX_C_SOURCE=200809L -I$(STREAM) $< -o $@ -lm
$(BUILD)/server_cpp_test: $(STREAM)/tests/server_test.c $(SERVER_HEADERS) | $(BUILD)
	$(CXX) $(STRICT_CXX) -I$(STREAM) -x c++ $< -o $@ -lm

# 7. tiny_synth.h: strict C89, C++ and the WAV example, libc only
$(BUILD)/synth_c89_test: $(SYNTH)/tests/synth_test.c $(SYNTH)/tiny_synth.h | $(BUILD)
	$(CC) $(STRICT_C89) -I$(SYNTH) $< -o $@ -lm

$(BUILD)/synth_cpp_test: $(SYNTH)/tests/synth_test.c $(SYNTH)/tiny_synth.h | $(BUILD)
	$(CXX) $(STRICT_CXX) -I$(SYNTH) -x c++ $< -o $@ -lm

$(BUILD)/synth_render_wav: $(SYNTH)/examples/render_wav.c $(SYNTH_HEADERS) | $(BUILD)
	$(CC) $(STRICT_C89) -I$(SYNTH) $< -o $@ -lm

synth-test: $(BUILD)/synth_c89_test $(BUILD)/synth_cpp_test $(BUILD)/synth_render_wav
	./$(BUILD)/synth_c89_test
	./$(BUILD)/synth_cpp_test
	./$(BUILD)/synth_render_wav $(BUILD)/tiny_synth.wav

synth-demo: $(BUILD)/synth_render_wav
	./$(BUILD)/synth_render_wav $(BUILD)/tiny_synth.wav

run-synth: $(BUILD)/synth_play
	./$(BUILD)/synth_play

$(BUILD)/synth_play: $(SYNTH)/examples/play_raylib.c $(SYNTH_HEADERS) | $(BUILD)
	$(CC) -std=c99 -O2 -g -Wall -Wextra -I$(SYNTH) $(RAYLIB_CFLAGS) $< -o $@ $(RAYLIB_LIBS) -lm

# 8. Light models: strict C89 and C++ reader, run on a small pack and 6,000 damaged ones
$(BUILD)/models_c89_test: $(MODELS)/tests/light_models_test.c $(MODELS)/light_models.h | $(BUILD)
	$(CC) $(STRICT_C89) -I$(MODELS) $< -o $@

$(BUILD)/models_cpp_test: $(MODELS)/tests/light_models_test.c $(MODELS)/light_models.h | $(BUILD)
	$(CXX) $(STRICT_CXX) -I$(MODELS) -x c++ $< -o $@

models-test: $(BUILD)/models_c89_test
	$(PYTHON) $(MODELS)/tests/light_models_test.py ./$(BUILD)/models_c89_test

models-viewer: $(BUILD)/light_models_viewer

$(BUILD)/light_models_viewer: $(MODELS)/examples/viewer.c $(MODELS)/light_models.h | $(BUILD)
	$(CC) -std=c99 -g -O1 -Wall -Wextra -Werror -I$(MODELS) $(patsubst -I%,-isystem %,$(RAYLIB_CFLAGS)) $< -o $@ $(RAYLIB_LIBS) -ldl -lm

models-read-test: $(BUILD)/models_c89_test $(BUILD)/models_cpp_test $(BUILD)/load_model
	./$(BUILD)/models_c89_test $(MODELS)/tests/small.pack
	./$(BUILD)/models_cpp_test $(MODELS)/tests/small.pack
	./$(BUILD)/load_model $(MODELS)/tests/small.pack figure

$(BUILD)/load_model: skills/light-models/examples/load_model.c $(MODELS)/light_models.h | $(BUILD)
	$(CC) $(STRICT_C89) -I$(MODELS) $< -o $@

# 9. The examples inside the skills, built the way each skill says
$(BUILD)/skill_minimal_wav: skills/tiny-synth/examples/minimal_wav.c $(SYNTH)/tiny_synth.h | $(BUILD)
	$(CC) $(STRICT_C89) -I$(SYNTH) $< -o $@ -lm
$(BUILD)/skill_minimal_save: skills/marshal-save/examples/minimal_save.c $(STREAM)/marshal_save.h $(MARSHAL_OBJS) | $(BUILD)
	$(CC) $(STRICT_C99) -D_POSIX_C_SOURCE=200809L -I$(STREAM) -isystem $(VENDOR) $< $(MARSHAL_OBJS) -o $@ -lm

skills-check:
	sh tools/check-skills.sh

test: skills-check synth-test models-read-test $(BUILD)/skill_minimal_wav $(BUILD)/skill_minimal_save $(BUILD)/minimal_multiplayer $(BUILD)/stream_c89_test $(BUILD)/stream_cpp_test $(BUILD)/stream_marshal_test $(BUILD)/save_test $(BUILD)/server_c89_test $(BUILD)/server_cpp_test
	./$(BUILD)/skill_minimal_wav $(BUILD)/minimal.wav
	./$(BUILD)/skill_minimal_save $(BUILD)
	./$(BUILD)/minimal_multiplayer
	./$(BUILD)/stream_c89_test
	./$(BUILD)/stream_cpp_test
	./$(BUILD)/stream_marshal_test
	./$(BUILD)/save_test $(BUILD)
	./$(BUILD)/server_c89_test $(BUILD)
	./$(BUILD)/server_cpp_test $(BUILD)

# The example for marshal_server.h, marshal_client.h and marshal_save.h
EXAMPLE_FLAGS := -std=c99 -O2 -g -Wall -Wextra -Wsign-compare -Wsign-conversion -Werror -D_POSIX_C_SOURCE=200809L -I$(STREAM)
$(BUILD)/together_server: $(STREAM)/examples/together_server.c $(STREAM)/examples/together.h $(SERVER_HEADERS) $(STREAM)/marshal_save.h $(MARSHAL_OBJS) | $(BUILD)
	$(CC) $(EXAMPLE_FLAGS) -isystem $(VENDOR) $< $(MARSHAL_OBJS) -o $@ -lm
$(BUILD)/together_client: $(STREAM)/examples/together_client.c $(STREAM)/examples/together.h $(SERVER_HEADERS) | $(BUILD)
	$(CC) $(EXAMPLE_FLAGS) $< -o $@ -lm
together: $(BUILD)/together_server $(BUILD)/together_client

# Needs Emscripten's emcc. The page is served from build/together_web on the same port as everything else.
together-web: $(BUILD)/together_server
	mkdir -p $(BUILD)/together_web
	emcc -std=gnu99 -O2 -Wall -Wextra -I$(STREAM) $(STREAM)/examples/together_client.c -lwebsocket.js -o $(BUILD)/together_web/together.js
	cp $(STREAM)/examples/together.html $(BUILD)/together_web/index.html
	./$(BUILD)/together_server $(BUILD)/together_web $(BUILD)/together.marshal

bench: $(BUILD)/stream_bench
	./$(BUILD)/stream_bench

$(BUILD)/stream_bench: $(STREAM)/tests/stream_bench.c $(STREAM)/marshal_stream.h | $(BUILD)
	$(CC) -std=c89 -pedantic -O3 -Wall -Wextra -Werror -I$(STREAM) $< -o $@ -lzstd -lm

# Separate from sanitizer builds so counters reflect a single GCC test run.
coverage: | $(BUILD)
	mkdir -p $(BUILD)/coverage
	$(CC) -std=c89 -D_POSIX_C_SOURCE=200809L --coverage -fprofile-abs-path -O0 -I$(STREAM) -c $(STREAM)/tests/stream_test.c -o $(BUILD)/coverage/stream_test.o
	$(CC) --coverage $(BUILD)/coverage/stream_test.o -o $(BUILD)/coverage/stream_test -lzstd -lm
	rm -f $(BUILD)/coverage/stream_test.gcda
	./$(BUILD)/coverage/stream_test
	cd $(BUILD)/coverage && gcov -b -c stream_test.gcno

# Only the host owns raylib and Marshal. Export their symbols for dlopen.
ui: $(BUILD)/marshal_raylib_ui hot

run-ui: ui
	./$(BUILD)/marshal_raylib_ui

$(BUILD)/marshal_raylib_ui: $(UI)/examples/marshal_hot_host.c $(UI_HEADERS) $(MARSHAL_OBJS) | $(BUILD)
	$(CC) -std=gnu99 -g $(UI_FLAGS) -rdynamic $< $(MARSHAL_OBJS) -o $@ $(RAYLIB_LIBS) -ldl -lm

# F6 requests a rebuild even if only an included app file changed.
# Rename on success so the host can never load a partially linked module.
hot: $(UI)/examples/minimal_app.c $(UI_HEADERS) | $(BUILD)
	$(CC) -std=c99 -g $(UI_FLAGS) -fPIC -shared $< -o $(BUILD)/libmarshal_app.so.tmp -lm
	mv -f $(BUILD)/libmarshal_app.so.tmp $(BUILD)/libmarshal_app.so

ui-check:
	$(CC) -std=c99 $(UI_FLAGS) -Werror -fsyntax-only $(UI)/examples/minimal_app.c
	$(CC) -std=c99 $(UI_FLAGS) -Werror -fsyntax-only skills/marshal-raylib-ui/examples/minimal_app.c
	$(CC) -std=gnu99 $(UI_FLAGS) -Werror -fsyntax-only $(UI)/examples/marshal_hot_host.c
	$(CC) -std=c99 -Wall -Wextra -I$(SYNTH) $(RAYLIB_CFLAGS) -Werror -fsyntax-only $(SYNTH)/examples/play_raylib.c
	printf '#define MARSHAL_STREAM_IMPLEMENTATION\n#define MARSHAL_STREAM_USE_RAYLIB_UI\n#include "marshal_stream.h"\n' | \
		$(CC) -std=c99 $(UI_FLAGS) -Wsign-compare -Wsign-conversion -Werror -I$(STREAM) -x c -fsyntax-only -

clean:
	rm -rf $(BUILD)
