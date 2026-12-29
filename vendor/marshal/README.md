# Vendored Marshal C Runtime

Eskil Steenberg's **Marshal** self-describing binary schema and reflection library (originally from Unravel), vendored from [Delve](https://github.com/saftacatalinmihai/delve) so `libs-and-skills` builds and runs Marshal integration tests standalone.

## Local bugfixes carried from Delve

1. `marshal_internal.h`: fixed `MARSHAL_STRUCT_MEMBER_SIZE` reading bits 8–9 of a member's size from the wrong byte (prevented silent corruption / infinite loops on member records >= 64 bytes).
2. `marshal_generated_access_api.c`: initialized `create.has_range = FALSE` and `create.has_default = FALSE` in enum `*_set_create*` helpers (prevented `-O1` segfaults).
3. `marshal_pack_struct.c`: avoided out-of-bounds reads past `marshal_type_shift[]` for custom enum type IDs.
4. `marshal_pack_allocation.c`, `marshal_internal.h`: shifted 64-bit values instead of `size_t` when packing/unpacking allocation sizes (fixes 32-bit / WebAssembly UB).

## Trimmed files

Unused/empty upstream `.c` files, never-included headers, offline code generators (`marshal_code_gen_access.c`, `marshal_micro.c`, `marshal_convert_enum.c`, `marshal_section.c`), and unused Forge helpers (`f_math.c`, `f_noise.c`, `f_path.c`, `f_sort.c`, `f_types.c`) were removed so only the compiled runtime remains.

## Note on C89 / LP64

On 64-bit Linux, `dependable_c.h` falls back to `typedef unsigned long uint32;` (8 bytes) under `-std=c89`, whereas C99+ builds use 4-byte `uint32_t`. Compile translation units that include `marshal.h` with `-std=c99` or later so struct layouts match compiled `vendor/marshal/*.o` objects.

## License

From `vendor/marshal/marshal.h`:

```text
Copyright (C) 2025 by Eskil Steenberg Hald eskil at quelsolaar dot com

Permission to use, copy, modify, and/or distribute this software for any purpose with or without fee is hereby granted.

THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
```
