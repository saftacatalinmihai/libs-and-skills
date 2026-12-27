# make         build the server (needs libsqlite3-dev and zlib1g-dev)
# make wasm    build public/presence.wasm (clang with the wasm32 target and lld); the result is in git
# make test    build with sanitizers and run every test against it (Node 22+)
STREAM  := ../../libs/marshal_stream
WARN    := -Wall -Wextra -Wsign-compare -Wsign-conversion -Werror -Wno-unused-function
CLANG   ?= clang
CFLAGS  ?= -O2 -g
SERVER  := $(wildcard server/*.c server/*.h) presence/presence.h $(STREAM)/marshal_stream.h
COMPILE := $(CC) -std=c99 -D_GNU_SOURCE $(WARN) -I$(STREAM) server/main.c
LIBS    := -lsqlite3 -lz -lm -lpthread

archi-server: $(SERVER)
	$(COMPILE) $(CFLAGS) -o $@ $(LIBS)

build/archi-server-checked: $(SERVER)
	mkdir -p build
	$(COMPILE) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -o $@ $(LIBS)

public/presence.wasm: presence/presence.c presence/presence.h presence/include/string.h $(STREAM)/marshal_stream.h
	$(CLANG) --target=wasm32 -std=c99 -O2 -ffreestanding -nostdlib -mbulk-memory $(WARN) \
		-Ipresence/include -I$(STREAM) -Wl,--no-entry -Wl,--strip-all -Wl,-z,stack-size=131072 $< -o $@

.PHONY: wasm test
wasm: public/presence.wasm
test: archi-server build/archi-server-checked
	node tools/export-metamodel.mjs --check
	node --test tests/*.test.js

# A crowd for load tests, see tests/crowd.c
build/crowd: tests/crowd.c presence/presence.h $(STREAM)/marshal_stream.h
	mkdir -p build
	$(CC) -std=c99 -D_GNU_SOURCE $(WARN) -O2 -I$(STREAM) $< -o $@ -lm -lz

# The crowd rows of the README on this machine, as a table. See tools/bench.sh
.PHONY: bench
bench: archi-server build/crowd
	tools/bench.sh
