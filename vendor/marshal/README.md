# Vendored Marshal C Runtime

Eskil Steenberg's **Marshal** self-describing binary schema and reflection library (originally from Unravel), vendored from [Delve](https://github.com/saftacatalinmihai/delve) so `libs-and-skills` builds and runs Marshal integration tests standalone.

## Local bugfixes carried from Delve

1. `marshal_internal.h`: fixed `MARSHAL_STRUCT_MEMBER_SIZE` reading bits 8–9 of a member's size from the wrong byte (prevented silent corruption / infinite loops on member records >= 64 bytes).
2. `marshal_generated_access_api.c` (and `marshal_code_gen_access.c`): initialized `create.has_range = FALSE` and `create.has_default = FALSE` in enum `*_set_create*` helpers (prevented `-O1` segfaults).
3. `marshal_pack_struct.c`: avoided out-of-bounds reads past `marshal_type_shift[]` for custom enum type IDs.
4. `marshal_pack_allocation.c`, `marshal_internal.h`, `marshal_micro.c`: shifted 64-bit values instead of `size_t` when packing/unpacking allocation sizes (fixes 32-bit / WebAssembly UB).

## Note on C89 / LP64

On 64-bit Linux, `dependable_c.h` falls back to `typedef unsigned long uint32;` (8 bytes) under `-std=c89`, whereas C99+ builds use 4-byte `uint32_t`. Compile translation units that include `marshal.h` with `-std=c99` or later so struct layouts match compiled `vendor/marshal/*.o` objects.
