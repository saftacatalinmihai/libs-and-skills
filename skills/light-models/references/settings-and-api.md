# Settings, C API & Gotchas

## 1. `models.json`

Top level: `models` (needed), `layer` (power of two: 256, 512, 1024, 2048 or 4096, default 1024: side of the shared picture layers), `quality` (1 to 95, default 80: JPEG).
Unknown settings stop the run with a message, so typing mistakes do not pass.

| Setting of a model | Meaning | Default |
| :--- | :--- | :--- |
| `source` | GLB file, relative to `models.json` | needed |
| `size` | `[axis, length]`, for example `["y", 1.8]`. The model then stands on y 0, centred on x and z | needed |
| `turn` | degrees about y, applied before `size` is measured | `0` |
| `tris` | triangles of each level, finest first, 1 to 4 levels | `[4000, 800]` |
| `tex` | side of its picture: 64 to 4096, a power of two, at most `layer` | `512` |
| `masks` | up to three entries for red, green and blue of the mask picture; each a rule, a list of rules (the best counts) or `null` | none |
| `bones` | list, parents before children, at most 64 after mirroring | none |
| `drop` | boxes `[[x, y, z], [x, y, z]]` in shares of the size; triangles with their middle inside go | none |
| `hidden` | keep what cannot be seen from outside | `false` |

**Bone:** `name` (at most 15 letters, with `_l` or `_r`), `parent`, `from`, `to`, `radius` (0.08), `mirror`. It turns about `from`.

**Mask rule:** `hue` `[a, b]` in degrees, round the circle from a to b, so red is `[345, 15]`; `sat` and `val` `[a, b]`: 0 at a,
full at b, swapped to pick what is grey or dark (`"sat": [0.22, 0.10]` finds grey); `strength` 0 to 1.
Example, a glow for lava cracks: `{ "hue": [0, 40], "sat": [0.6, 0.8], "val": [0.6, 0.85] }`.

## 2. Commands

- `pack MANIFEST PACK [NAME ...] [--work DIR]` keeps shrunk models in `PACK.work/`; leave that folder out of version control. Names limit what goes **into** the pack.
- `look MANIFEST PICTURE NAME` writes a 1800 x 900 picture: front on the left, side on the right.

Both leave with status 1 and one line on stderr when something in the manifest or a model is wrong.

## 3. C API

Everything that returns `int` gives 1 when it worked, 0 when not.

| Function | Notes |
| :--- | :--- |
| `lm_open(&pack, data, size)` | checks the tables; `data` stays yours and must stay in memory |
| `lm_find(&pack, name)` | index, or `LM_NONE` |
| `lm_model(&pack, index, &model)` | name, `layer`, `has_mask`, `levels`, `bones`, bounds `lo` and `span`, `level[]` |
| `lm_level_read(&pack, &model, level, verts, indices, scratch, scratch_size)` | after a 0 the output means nothing |
| `lm_picture(&pack, index, &picture)` | `kind`, `layer`, JPEG bytes; for index 0 to `pack.pictures - 1` |
| `lm_bones(&pack, &model, bones)` | room for `model.bones`, never more than `LM_BONES_MAX` (64) |
| `lm_pose(bones, count, turns, matrices)` | in: x, y, z, w for each bone; out: 12 floats for each, three rows of four |
| `lm_bend(matrices, in, count, out)` | skinning on the processor; `in` and `out` may be the same; safely copies zero-weight / boneless vertices when `matrices` is `NULL` |

Define `LM_API` as `static` before including to keep it all in one file.

## 4. Gotchas

1. **Keep the unbent vertices.** `lm_bend` over its own output bends twice.
2. **Matrices are row-major 3x4.** GLSL wants columns: send them as `mat3x4` and write `vec4(position, 1) * m`, or transpose.
3. **Turns are in the model's axes**, not along the bone. A knee bends about x, `(sin(a/2), 0, 0, cos(a/2))`, for a model that faces +z.
4. **Start every turn as `(0, 0, 0, 1)`.** All zeros is not a rotation.
5. **`normal[3]` is not a normal.** It is how open the place is, 0 to 127: multiply the ambient light by it.
6. **The mask picture has half the side** of the colour picture but the same texture coordinates. Only sample it when `has_mask` is set; there may be fewer mask layers than colour layers.
7. **Colour pictures are sRGB, masks are not.**
8. **Triangles are counterclockwise from outside**, so back-face culling can stay on.
