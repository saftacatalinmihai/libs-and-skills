# Single-command build & verification for libs-and-skills
#   make test       - run strict C89, C++, Marshal, and ASan/UBSan fuzz tests
#   make models-test - shrink models and compare (requires libs/light_models/requirements.txt)
#   make ui-check   - syntax-check marshal_raylib_ui.h & examples (requires raylib headers)
#   make ui / hot  - build Linux demo / reloadable module
#   make clean      - remove build artifacts

CC      := gcc
CXX     := g++
BUILD   := build
OBJ     := $(BUILD)/obj
STREAM  := libs/marshal_stream
UI      := libs/marshal_raylib_ui
MODELS  := libs/light_models
PYTHON  ?= python3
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

.PHONY: all test models-test models-viewer bench coverage ui-check ui hot run-ui clean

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

# 5. Light models: strict C89 and C++ reader, run on a small pack and 6,000 damaged ones
$(BUILD)/models_c89_test: $(MODELS)/tests/light_models_test.c $(MODELS)/light_models.h | $(BUILD)
	$(CC) $(STRICT_C89) -I$(MODELS) $< -o $@

$(BUILD)/models_cpp_test: $(MODELS)/tests/light_models_test.c $(MODELS)/light_models.h | $(BUILD)
	$(CXX) $(STRICT_CXX) -I$(MODELS) -x c++ $< -o $@

models-test: $(BUILD)/models_c89_test
	$(PYTHON) $(MODELS)/tests/light_models_test.py ./$(BUILD)/models_c89_test

models-viewer: $(BUILD)/light_models_viewer

$(BUILD)/light_models_viewer: $(MODELS)/examples/viewer.c $(MODELS)/light_models.h | $(BUILD)
	$(CC) -std=c99 -g -O1 -Wall -Wextra -Werror -I$(MODELS) $(patsubst -I%,-isystem %,$(RAYLIB_CFLAGS)) $< -o $@ $(RAYLIB_LIBS) -ldl -lm

test: $(BUILD)/minimal_multiplayer $(BUILD)/stream_c89_test $(BUILD)/stream_cpp_test $(BUILD)/stream_marshal_test $(BUILD)/models_c89_test $(BUILD)/models_cpp_test
	./$(BUILD)/minimal_multiplayer
	./$(BUILD)/stream_c89_test
	./$(BUILD)/stream_cpp_test
	./$(BUILD)/stream_marshal_test
	./$(BUILD)/models_c89_test $(MODELS)/tests/small.pack
	./$(BUILD)/models_cpp_test $(MODELS)/tests/small.pack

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
	$(CC) -std=gnu99 $(UI_FLAGS) -Werror -fsyntax-only $(UI)/examples/marshal_hot_host.c
	printf '#define MARSHAL_STREAM_IMPLEMENTATION\n#define MARSHAL_STREAM_USE_RAYLIB_UI\n#include "marshal_stream.h"\n' | \
		$(CC) -std=c99 $(UI_FLAGS) -Wsign-compare -Wsign-conversion -Werror -I$(STREAM) -x c -fsyntax-only -

clean:
	rm -rf $(BUILD)
