# marshal_raylib_ui.h

Single-header Seduce-inspired radial config UI for Eskil Steenberg's **Marshal** + **raylib**, designed for live tuning and `dlopen` hot-reloading.

## Usage

In **one** C file (typically your reloadable app module):

```c
#define MARSHAL_RAYLIB_UI_IMPLEMENTATION
#include "marshal_hot_api.h"   /* includes marshal_raylib_ui.h */
```

Include `"marshal_raylib_ui.h"` (or `"marshal_hot_api.h"`) anywhere else for declarations only.

## Files

- `marshal_raylib_ui.h` — single-header radial dials, `MIN`/`MAX` satellites, enum pies, HSV color wheel, boolean orbs, command pie, and contextual `Ctrl + Right-Click` pods.
- `marshal_hot_api.h` — minimal host/module `AppState` ABI for `dlopen` hot reload.
- `examples/marshal_hot_host.c` — host executable that watches and reloads `libmarshal_app.so`.
- `examples/minimal_app.c` — minimal hot-reloadable Marshal + direct-manipulation demo.

See [skills/marshal-raylib-ui/SKILL.md](../../skills/marshal-raylib-ui/SKILL.md) and [skills/marshal-raylib-ui/references/api-and-gotchas.md](../../skills/marshal-raylib-ui/references/api-and-gotchas.md) for the full workflow and Marshal gotchas.
