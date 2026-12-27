# Skald Development

**Note:** The `skapi.h` API is currently unstable and changing rapidly. If you write a feature today, be prepared to update it as the API matures.

## Cross-Platform by Default
Every function in `skapi.h` is designed to be cross-platform. It works on **Linux** and **Windows**, with a macOS implementation that is still a work in progress

It is highly recommended that you only use the API for basic system control. This way, you do not need to use `#ifdef` blocks in your feature code to handle different operating systems but its not forbidden.

## Where `Platform_*` Code Lives
`skapi_x11.c`, `skapi_win32.c` and `skapi_macos.c` are **only** for `sk_*_platform` functions — the platform implementations of the public `skapi.h` API General `Platform_*` helpers live in `platform/` — never in those files.

Along with that, the platform files must not `#include "core/skapi.h"`. The `sk_*_platform` hook declarations live in `core/types/skapi_types.h`. They use `platform.h` and the `core/types/*` headers instead. If removing an include breaks the build, treat it as a bug: the platform layer is not supposed to depend on the public feature API.

## The Public Header (`<skald.h>`)

Features must include only `<skald.h>`. That file is **generated** (`tools/gen_skapi_sdk.c` → `build/sdk_gen/skald.h`, staged alone into the SDK dir by `emit_sdk`): it inlines the public leaf headers, `prompt.h`, `skapi_input.h`, `sqlite3.h`, the config externs, and `core/skapi.h`. The canonical declaration source remains `include/core/skapi.h`, which only `skapi`-layer implementation files and tests may include. Never edit, commit, or internally include the generated header; `nob -c` enforces the include rules, and nob syntax-compiles `tests/fixtures/sdk_probe.c` against only the staged SDK on every build.

Public types that features construct or pass by value (spec structs, enums, value types) live in the leaf header `include/core/types/skapi_public_types.h`. Add new public types there and alias them as `Sk*` in `core/skapi.h` if needed; internal registry headers include the leaf instead of defining public specs themselves. `PromptState` and `ListBox` definitions stay in `core/types/prompt.h` and are inlined into `<skald.h>` because existing features dereference them; treat them as de-facto public until accessors replace that use. When adding a header to the generated output, update both the input list in `tools/gen_skapi_sdk.c` and `sdk_gen_inputs` in `nob.c`.

## External Executables (`libskald_client`)
A separate process can call the running Skald daemon over IPC. Build the client with `./nob --client` (static `.a` plus shared library for the host platform), and compile external code against the generated `<skald.h>` only:

```sh
gcc -std=gnu17 -Ibuild/sdk -Lbuild -o mytool mytool.c -lskald_client
```

Client stubs and the daemon dispatch table are **generated** by `tools/gen_skapi_lua.c` from the declarations in `include/core/skapi.h` (`build/gen/ipc_client_generated.c`, `build/gen/ipc_dispatch.inc`): adding a normal function there automatically makes it callable externally, with no registration list to edit. Signatures that cannot be marshalled (callbacks, opaque pointers, out-parameters, varargs) get a stub returning a default value and are listed in `build/gen/ipc_unsupported.txt`. The daemon must be running; if it is not, calls return defaults instead of crashing. `./nob --install` also builds the client and stages `bin/skald`, `include/skald.h`, and `lib/libskald_client.*` under `$DESTDIR$PREFIX` (default prefix `/usr/local`; no pkg-config file is generated). After a system install (e.g. `sudo PREFIX=/usr/local ./nob --install`, best-effort `ldconfig` included), external programs build and run from any directory against the installed files, statically (`gcc -I/usr/local/include -o mytool mytool.c /usr/local/lib/libskald_client.a`) or shared (`-L/usr/local/lib -lskald_client`, resolved via the loader cache).

## How to Learn the API
If you already know how to program in C, the best way to learn is to read the code itself. **Code is documentation.** You can skip the rest of this file and dive straight into the source code of the core features in the future will have a dedicated feature for documentation.

If you prefer a structured overview, read on. You can also browse `skapi.h` directly for the full list of available functions.

**UI Contexts**
You don't have to pass a context to drawing functions (like sk_draw_text or sk_draw_rect). Skald handles the context internally.
For example, if you call a draw function inside the render callback of a button, Skald automatically knows to draw everything relative to that button.

Note: The UI is still early in development and some parts may be buggy or unpolished.
