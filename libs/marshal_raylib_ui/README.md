# marshal_raylib_ui.h

Single-header Seduce-inspired radial config UI for Eskil Steenberg's **Marshal** + **raylib**, designed for live tuning and `dlopen` hot-reloading.

## Run the demo on Linux

Install a C compiler, Make, pkg-config and raylib 5.5 with its development
headers. From the repository root, run `make run-ui`, or build and start separately.

```sh
make -j4 ui
./build/marshal_raylib_ui
```

For a local raylib build, export `RAYLIB_CFLAGS` and `RAYLIB_LIBS` before
starting the host so the F6 rebuild also inherits the include path.

Drag the ring to change its radius or scroll over it to change the node count.
Press **Tab** for the full controls. With those hidden, **Ctrl + right-click**
on the ring perimeter for the `NODES` [contextual pod](media/pod.png), or inside/just outside
it for `RING`. Hold **right-click**, drag into a slice, and release for the command menu.
The demo saves settings to `build/minimal_config.marshal`.

[![Raylib demo with all five controls visible](media/controls.png)](media/demo.mp4)

[Watch the nine-second demo](media/demo.mp4)

Edit `libs/marshal_raylib_ui/examples/minimal_app.c`, then press **F6** or run
`make hot`. The host keeps the live config and simulation time while it loads
the new module. If the shared state layout changes, stop the host first, run
`make ui`, then restart it. `make ui-check` only checks syntax and warnings.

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
