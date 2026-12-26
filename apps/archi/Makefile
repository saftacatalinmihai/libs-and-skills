# make         build public/presence.wasm (clang with the wasm32 target and wasm-ld)
# make check   strict native syntax check of the same file
# make test    model, exchange, room and presence tests (Node 22+)
STREAM := ../../libs/marshal_stream
WARN   := -Wall -Wextra -Wsign-compare -Wsign-conversion -Werror -Wno-unused-function
CLANG  ?= clang

public/presence.wasm: presence/presence.c presence/include/string.h $(STREAM)/marshal_stream.h
	$(CLANG) --target=wasm32 -std=c99 -O2 -ffreestanding -nostdlib -mbulk-memory $(WARN) \
		-Ipresence/include -I$(STREAM) -Wl,--no-entry -Wl,--strip-all -Wl,-z,stack-size=131072 $< -o $@

.PHONY: check test
check:
	$(CC) -std=c99 -pedantic $(WARN) -I$(STREAM) -fsyntax-only presence/presence.c

test: public/presence.wasm
	node --test tests/*.test.js
