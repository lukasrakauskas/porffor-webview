# porffor-desktop library

The developer-facing JS layer over the C webview bindings. It hides the FFI
boilerplate and the IPC action-hash algorithm behind a small, flat `pd_*` API.

- Library: [`lib/porffor-desktop.js`](../lib/porffor-desktop.js)
- Build-time hash precompute: [`tools/gen-hashes.js`](../tools/gen-hashes.js)
- Examples: [`app.js`](../app.js) (minimal), [`examples/counter/app.js`](../examples/counter/app.js) (interactive IPC), [`examples/lib-demo/app.js`](../examples/lib-demo/app.js) (non-interactive IPC regression)
- Low-level C API & IPC internals: [`docs/ipc.md`](ipc.md)

## Quick start

```bash
make            # build the webview dylib + the minimal app
make run        # run the minimal app
make run-counter# interactive counter (buttons -> IPC -> eval)
```

Write your own app (`myapp.js`) using the `pd_*` functions, then:

```bash
make app APP=myapp.js BIN=build/myapp
./build/myapp
```

The Makefile concatenates `lib/porffor-desktop.js` + your app, expands
`pd_hash(...)` calls to literals, and compiles. You never touch the C FFI or the
hash.

## A complete app

```js
var HTML = "<!DOCTYPE html>...<button onclick=\"window.__porffor('increment')\">+</button>...";

var INC = pd_hash("increment");
var DEC = pd_hash("decrement");

var wv = pd_create(0);            // 0 = no debug; 1 = devtools (where supported)
pd_set_title(wv, "Counter");
pd_set_size(wv, 400, 400);
pd_set_html(wv, HTML);

var alive = pd_poll(wv);
while (alive) {
  while (pd_has_msg(wv)) {
    var code = pd_read_msg(wv);
    if (code === INC)      pd_eval(wv, "window._c=(window._c||0)+1;...");
    else if (code === DEC) pd_eval(wv, "window._c=(window._c||0)-1;...");
  }
  alive = pd_poll(wv);
}
pd_destroy(wv);
```

That is the whole pattern. Compare it to the raw FFI in
[`examples/ipc/app.js`](../examples/ipc/app.js): no `Porffor.dlopen`, no
`{ parameters: [...], result: ... }` tables, no hash loop, no magic `31` or
`1000000007`.

## API

### Window lifecycle
| Function | Description |
|---|---|
| `pd_create(debug)` | Create a window. Returns a 1-based handle (`0` = failed). `debug=1` enables devtools where the platform supports it. |
| `pd_destroy(wv)` | Tear down the window and free its slot. |
| `pd_run(wv)` | Blocking event loop (returns when the window closes). |
| `pd_poll(wv)` | Pump events once, non-blocking. Returns `0` when terminated, non-zero while alive. Use this for a custom loop with IPC. |
| `pd_terminate(wv)` | Signal the loop to stop (a subsequent `pd_poll` returns `0`). |

### Window content / properties
| Function | Description |
|---|---|
| `pd_set_html(wv, html)` | Replace the page HTML. |
| `pd_eval(wv, js)` | Run JavaScript in the webview (Porffor -> webview direction). |
| `pd_set_title(wv, title)` | Window title. |
| `pd_set_size(wv, w, h)` | Window size in pixels. |
| `pd_navigate(wv, url)` | Load a URL instead of HTML. |

### IPC (webview -> Porffor)
JS in the page calls `window.__porffor('action', ...args)`. The app polls and
dispatches by comparing `pd_read_msg()` to tokens from `pd_hash()`.

| Function | Description |
|---|---|
| `pd_hash(name)` | Opaque integer token for the action `name`. **Call with a string literal.** Build-time macro (see below). |
| `pd_has_msg(wv)` | `1` if a message is queued, else `0`. |
| `pd_read_msg(wv)` | Consume the next message; returns its action token. |
| `pd_msg_arg(wv)` | Peek the next message's raw JSON (e.g. `["increment",5]`); returns a pointer (i32). See "Reading arguments" below. |
| `pd_msg_dropped(wv)` | Number of messages dropped since the last call (queue was full); resets to `0`. |

`pd_msg_code` from the raw C API (peek without consume) is omitted from the
library: with `pd_hash` tokens the typical loop just reads and dispatches. If
you need peek-then-decide, use the raw C API directly.

## pd_hash is a build-time macro

`pd_hash("increment")` looks like a function call but is expanded to a numeric
literal **at build time** by [`tools/gen-hashes.js`](../tools/gen-hashes.js),
which computes the hash in Node with the same algorithm as the C side. After
expansion:

```js
var INC = pd_hash("increment");   // ->  var INC = 169045878;
```

Two reasons it is not a runtime function:

1. **Hides the algorithm.** App authors call `pd_hash("name")` and compare; they
   never see `31`, `1000000007`, `charCodeAt`, or the loop.
2. **Porffor native-AOT miscompiles the hash function** when it is compiled
   alongside the `Porffor.dlopen` bindings: the function returns a wrong value
   (the inline-block form is correct; the function form is not — a
   context-sensitive codegen bug). Precomputing in Node sidesteps it entirely:
   no hash loop ever reaches the native binary.

Constraints:
- `pd_hash` must be called with a **string literal** (`pd_hash("increment")` or
  `pd_hash('increment')`). Dynamic/computed names are not supported (action
  names are static). The generator only matches quoted-literal calls.
- The expansion uses the same poly-31 / mod 1e9+7 algorithm as the C
  `hash_first_string`, so a token computed here matches the code the webview
  produces for the same action. Vectors: `increment`→169045878,
  `decrement`→100363258, `open`→3417674, `open-file`→149031340.

The library file still defines a `pd_hash` function (for JIT mode
`porf app.js` and as a readable reference). In native builds the generator
rewrites every call to a literal, so the function is never invoked.

## Why the dispatch is a static if/else (not `on('name', fn)`)

A typical JS IPC API would be `ipc.on('increment', () => ...)` with a dynamic
handler table. That is **not implementable in Porffor native AOT**:

- Calling a function stored in an **array element** (`handlers[i]()`) does not
  execute the body.
- Calling an **object method** (`obj.go()`) does not execute the body.
- Calling a **function passed as a parameter** (`callback()`) does not execute.

Only named functions and plain variables holding functions are callable. So the
dispatch must be a static `if (code === TOKEN) ... else if (...)` chain, with
each handler body inline. The library makes this ergonomic by hiding the hash
(`pd_hash`) and the FFI (`pd_*` wrappers); the if/else is the irreducible
minimum. This is a Porffor limitation, documented here so it does not look like
an oversight.

## Reading arguments

`pd_msg_arg(wv)` returns the raw JSON request (e.g. `["increment", 5]`) as a
pointer (i32). Porffor's FFI only supports i32/void returns, so the string comes
back as a pointer you must deref yourself (e.g. via `Porffor.wasm`/pointer
helpers) — this is advanced and not wrapped. Most command-style IPC only needs
the action name (dispatch via `pd_hash` + `pd_read_msg`), which is fully
supported. If you need rich arguments, prefer encoding them in the action name
(`pd_hash("open-file")`) or fetching state back with `pd_eval`.

## Build pipeline

```
lib/porffor-desktop.js  ┐
                       cat ─> bundle.pre ─> gen-hashes.js ─> bundle.js ─> porf native ─> binary
your app.js            ┘                       (pd_hash -> literals)
```

The Makefile's `bundle` macro does this for every lib-based target (`app`,
`counter`, `lib-demo`). To change the dylib location, edit the
`Porffor.dlopen("./build/webview.dylib", ...)` literal in
`lib/porffor-desktop.js` (Porffor requires a string literal there; a variable
path throws at runtime).

## Testing

- `make test` — headless C unit tests (hash, ring buffer, peek/consume, drops,
  wraparound, handles). 200 assertions.
- `make run-lib-demo` — library dispatch regression: auto-fires three actions,
  checks every if/else branch matches. Prints `LIB_DISPATCH_OK` / `LIB_NO_DROPS`.
- `make run-ipc` — raw C-API regression (no library), same path one layer down.
  Prints `IPC_OK` / `NO_DROPS`.
- `make run-counter` — interactive: click +/- and watch the counter update via
  IPC + `pd_eval`.
