# Porffor Desktop

**Native desktop apps using Porffor AOT compiler + system WebView.**

~50KB binary. No Chromium, no Node.js, no Electron.

## How it works

```
            3 layers
┌──────────────────────────┐
│  app.js → porf native    │  JS compiled AOT to native code
│  Porffor.dlopen() ───────┼── FFI into webview.dylib
├──────────────────────────┤
│  webview.dylib (C)       │  Thin C wrapper around webview/webview
├──────────────────────────┤
│  WKWebView / WebView2    │  System native webview (macOS, Win, Linux)
└──────────────────────────┘
```

Porffor compiles JS → Wasm → C → native binary via `porf native`.
The binary loads `webview.dylib` at runtime for a native webview window.

The dylib is built with CMake using [webview/webview](https://github.com/webview/webview)
(v0.12.0, MIT license) fetched at build time, providing clean C bindings for
macOS WebKit, Windows WebView2, and Linux WebKitGTK.

## Quick start

```bash
# Install Porffor + CMake
npm install -g porffor

# Build the webview dylib + the minimal app (bundles lib/porffor-desktop.js)
make

# Or just the dylib
make dylib

# Run the minimal app
make run

# Interactive IPC demo (counter)
make run-counter

# Headless tests
make test
```

Apps use the `pd_*` library API in [`lib/porffor-desktop.js`](lib/porffor-desktop.js);
the IPC hash is hidden behind `pd_hash('action')`. See [`docs/library.md`](docs/library.md)
for the full API and [`docs/ipc.md`](docs/ipc.md) for the internals.
## Examples

### Minimal (app.js)

Creates a window with HTML content. ~50KB binary, blocks on event loop.

```bash
make run
```

### Interactive counter (examples/counter/)

Demonstrates polling event loop + IPC + `eval()` for state management.

```bash
make run-counter
```

Buttons in the webview call `window.__porffor('increment')` which the C layer
intercepts via `webview_bind()`. The Porffor code polls `read_msg()` and calls
eval()` to update the counter — avoiding Porffor-side string+number concatenation.

### IPC self-test (examples/ipc/)

End-to-end regression check for the IPC path: the page auto-fires
`window.__porffor('testaction')` on load; the Porffor loop reads it back and
verifies the action hash matches. Prints `IPC_OK` / `NO_DROPS` on success.

```bash
make run-ipc
```

## FFI API

All functions are exposed via `Porffor.dlopen("./build/webview.dylib", ...)`.

| Function | Params | Returns | Description |
|---|---|---|---|
| `porffor_webview_create` | `i32 debug` | `i32 handle` | Create window (handle = 1-based index) |
| `porffor_webview_destroy` | `i32 handle` | `void` | Cleanup |
| `porffor_webview_run` | `i32 handle` | `void` | Blocking event loop |
| `porffor_webview_poll` | `i32 handle` | `i32 alive` | Non-blocking poll (0 = terminated) |
| `porffor_webview_terminate` | `i32 handle` | `void` | Signal termination |
| `porffor_webview_set_html` | `i32 handle, buffer html` | `void` | Load HTML |
| `porffor_webview_eval` | `i32 handle, buffer js` | `void` | Execute JS in webview |
| `porffor_webview_set_title` | `i32 handle, buffer title` | `void` | Set window title |
| `porffor_webview_set_size` | `i32 handle, i32 w, i32 h` | `void` | Set window size |
| `porffor_webview_navigate` | `i32 handle, buffer url` | `void` | Navigate to URL |
| `porffor_webview_has_msg` | `i32 handle` | `i32 0/1` | Message pending? |
| `porffor_webview_msg_code` | `i32 handle` | `i32 hash` | Peek message hash (no consume) |
| `porffor_webview_read_msg` | `i32 handle` | `i32 hash` | Read & consume message hash |
| `porffor_webview_msg_arg` | `i32 handle` | `buffer` | Peek message arg (no consume) |
| `porffor_webview_msg_dropped` | `i32 handle` | `i32 count` | Messages dropped (queue full), resets |

### Notes

- `buffer` parameters receive a null-terminated string (Porffor passes the raw pointer).
- `msg_code` and `msg_arg` peek the next message (no consume); `read_msg` consumes it. Call after `has_msg`.
- `msg_code` is a poly-31 / mod 1e9+7 hash of the first argument (the action name). Compute the same in JS to match (see `examples/counter`).
- Handle 0 = invalid/error.

Full IPC behaviour, reasoning, and known ceilings are documented in
[`docs/ipc.md`](docs/ipc.md). Run `make test` for the headless unit tests
and `make run-ipc` for the end-to-end round-trip.

## IPC architecture

```
webview JS --- window.__porffor('action', ...args) ---> on_ipc (runs on poll thread)
                                                              |
                                          hash action name -> store {code, raw JSON}
                                                              |
                              drop-newest if queue full (see msg_dropped)
                                                              |
Porffor <-- msg_code() / msg_arg() (peek) ---- read_msg() consumes ---- same thread
```

- Webview -> Porffor: `window.__porffor('action', ...args)` -> JSON request queued in a
  per-window ring buffer (64 slots). `code` is a poly-31 / mod 1e9+7 hash of the action
  name (full string, so `open` and `open-file` don't collide); `arg` is the raw JSON.
- Consumer flow (same thread that pumps events): `while (has_msg) { code = msg_code;
  arg = msg_arg; ...dispatch...; read_msg; }`. `msg_code`/`msg_arg` peek; `read_msg`
  consumes. `msg_dropped` reports messages lost when the queue filled.
- Porffor -> Webview: `webview_eval()` for JS, or `webview_set_html()` to replace the page.
- Threading: `on_ipc` fires synchronously on the thread calling `poll`/`run`; consume on
  the same thread -- no lock needed. To pump and consume on different threads, add a mutex
  around head/tail/slot access.
## Project structure

```
desktop-js/
├── Makefile                # build commands
├── app.js                  # minimal example (~50KB)
├── src/webviewc/
│   ├── CMakeLists.txt      # CMake build (FetchContent webview/webview)
│   ├── porffor-webview.c   # C wrapper with handle table + IPC
│   ├── porffor-webview.h   # public API header
│   └── test.c              # standalone test
├── build/
│   ├── webview.dylib       # compiled shared library
│   └── porf-desktop        # compiled binary
├── examples/counter/
│   └── app.js              # interactive counter demo
└── README.md
```

## Requirements

- macOS 10.13+ (or Windows/Linux for cross-build)  
- Porffor: `npm install -g porffor`
- CMake 3.16+
- Xcode CLT (`xcode-select --install`) or equivalent C/C++ toolchain
- Linux: `webkit2gtk-4.1` dev packages

## Why Porffor Desktop?

| | Porffor Desktop | Electron | Tauri | Deno Desktop |
|---|---|---|---|---|
| Binary size | ~50KB | ~150MB | ~3MB | ~40MB |
| Runtime | none | Node.js | Rust | Deno |
| WebView | system | Chromium | system | system/CEF |
| Compile | AOT JS→native | JIT | AOT Rust | JIT |

## Limitations

- Porffor's FFI only supports i32/void return types; `msg_arg` returns a pointer into a
  per-context stable buffer -- valid until the next `msg_arg` call.
- Porffor's JS is experimental AOT compilation — long string concatenation may be buggy;
  prefer single string literals.
- No hot reload, DevTools, or rich framework features.
- Polling-based IPC (ring buffer, hash-based message matching).
