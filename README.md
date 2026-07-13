# Porffor Desktop

**Native desktop apps using Porffor AOT compiler + system WebView.**

~50KB binary. No Chromium, no Node.js, no Electron.

## How it works

```
    3 layers, ~100KB total
┌──────────────────────────┐
│  app.js → porf native    │  Your JS compiled AOT to native code
│  Porffor.dlopen() ───────┼── FFI into system dylib
├──────────────────────────┤
│  webview.dylib (ObjC)    │  Thin C wrapper around macOS WebKit
├──────────────────────────┤
│  WKWebView (macOS)       │  System native webview
└──────────────────────────┘
```

Porffor compiles your JS → Wasm → C → native binary via `porf native`.
The binary loads `webview.dylib` at runtime to create a native WebKit webview window.

## Quick start

```bash
# Install Porffor
npm install -g porffor

# Build the webview dylib
make dylib

# Write your app (see app.js)
# Compile to native binary
porf native app.js myapp

# Run it
./myapp
```

## Examples

### Minimal (app.js)

Creates a window with HTML content. ~50KB binary, blocks on event loop.

```bash
make run
```

### Interactive counter (examples/counter/)

Demonstrates polling event loop + IPC from webview via `porffor://` URL scheme.

```bash
porf native examples/counter/app.js build/counter && ./build/counter
```

The webview buttons trigger `window.location = 'porffor://increment'` which the C
wrapper intercepts via `WKNavigationDelegate`. The Porffor code polls
`webview_has_msg()` / `webview_msg_code()` in its own event loop.

## FFI API

| Function | Params | Returns | Description |
|---|---|---|---|
| `webview_create` | title, html, w, h | i32 handle | Creates window |
| `webview_run` | handle | void | Blocks on event loop |
| `webview_poll` | handle | i32 alive | Non-blocking poll |
| `webview_destroy` | handle | void | Cleanup |
| `webview_set_html` | handle, html | void | Load HTML |
| `webview_eval` | handle, js | void | Execute JS |
| `webview_set_title` | handle, title | void | Set window title |
| `webview_has_msg` | handle | i32 0/1 | Message pending? |
| `webview_msg_code` | handle | i32 hash | Read & clear msg |

## IPC architecture

```
webview JS ──► porffor://action ──► WKNavigationDelegate
                                         │
                                    stores action
                                         │
Porffor ◄── webview_msg_code() ──── reads + clears
```

Webview → Porffor: URL scheme `porffor://action`
Porffor → Webview: `webview_eval()` or `webview_set_html()`

## Project structure

```
desktop-js/
├── Makefile              # build commands
├── app.js                # minimal example app
├── src/webview/
│   └── window.m          # ObjC WebKit wrapper
├── build/
│   ├── webview.dylib     # compiled shared library
│   ├── porf-desktop      # minimal example binary
│   └── counter           # counter example binary
├── examples/counter/
│   └── app.js            # interactive counter demo
└── README.md
```

## Requirements

- macOS 10.13+ (uses WKWebView)  
- Porffor `npm install -g porffor`
- Xcode Command Line Tools (`xcode-select --install`)

## Why Porffor Desktop?

| | Porffor Desktop | Electron | Tauri | Deno Desktop |
|---|---|---|---|---|
| Binary size | ~100KB | ~150MB | ~3MB | ~40MB (Deno) |
| Runtime | none | Node.js | Rust | Deno |
| WebView | system WebKit | Chromium | system | system/CEF |
| Compile | AOT JS→native | JIT | AOT Rust | JIT |

## Limitations

- macOS only (WebKit on other platforms would need platform-specific dylibs)
- Porffor's FFI only supports i32/void return types (no string returns)
- Porffor's JS support is limited (experimental AOT compiler)
- No hot reload, DevTools, or rich framework features
- Simple `porffor://` URL scheme for IPC (polling-based)

## Future

- Windows WebView2 + Linux WebKitGTK backends
- Proper string returns via shared memory
- Multiple windows, native menus, file dialogs
- Hot reload in development mode
