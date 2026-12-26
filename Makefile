# Single-command build & verification for libs-and-skills
#   make test       - run strict C89, C++, Marshal, and ASan/UBSan fuzz tests
#   make ui-check   - syntax-check marshal_raylib_ui.h & examples (requires raylib headers)
#   make clean      - remove build artifacts

CC      := gcc
CXX     := g++
BUILD   := build
OBJ     := $(BUILD)/obj
STREAM  := libs/marshal_stream
UI      := libs/marshal_raylib_ui
VENDOR  := vendor/marshal

STRICT_C89 := -std=c89 -pedantic -O1 -g -Wall -Wextra -Wsign-compare -Wsign-conversion -Werror -fsanitize=address,undefined
STRICT_C99 := -std=c99 -O1 -g -Wall -Wextra -Wsign-compare -Wsign-conversion -Werror -fsanitize=address,undefined
STRICT_CXX := -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined

MARSHAL_SRCS := $(wildcard $(VENDOR)/*.c)
MARSHAL_OBJS := $(patsubst $(VENDOR)/%.c,$(OBJ)/%.o,$(MARSHAL_SRCS))

.PHONY: all test ui-check clean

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

test: $(BUILD)/minimal_multiplayer $(BUILD)/stream_c89_test $(BUILD)/stream_cpp_test $(BUILD)/stream_marshal_test
	./$(BUILD)/minimal_multiplayer
	./$(BUILD)/stream_c89_test
	./$(BUILD)/stream_cpp_test
	./$(BUILD)/stream_marshal_test

ui-check:
	$(CC) -std=c99 -Wall -Wextra -I$(UI) -isystem $(VENDOR) -fsyntax-only $(UI)/examples/minimal_app.c
	$(CC) -std=gnu99 -Wall -Wextra -I$(UI) -isystem $(VENDOR) -fsyntax-only $(UI)/examples/marshal_hot_host.c
	printf '#define MARSHAL_STREAM_IMPLEMENTATION\n#define MARSHAL_STREAM_USE_RAYLIB_UI\n#include "marshal_stream.h"\n' | \
		$(CC) -std=c99 -Wall -Wextra -Wsign-compare -Wsign-conversion -Werror -I$(STREAM) -I$(UI) -isystem $(VENDOR) -x c -fsyntax-only -

clean:
	rm -rf $(BUILD)
