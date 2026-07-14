# IPC design & behaviour

How the Porffor process and the system webview talk to each other, why it is
built this way, and where the known ceilings are. The implementation lives in
[`src/webviewc/porffor-webview.c`](../src/webviewc/porffor-webview.c); the
public C API is in [`porffor-webview.h`](../src/webviewc/porffor-webview.h).

> Tests: headless unit tests in [`src/webviewc/test/test_ipc.c`](../src/webviewc/test/test_ipc.c)
> (`make test`); end-to-end round-trip in [`examples/ipc/app.js`](../examples/ipc/app.js)
> (`make run-ipc`).

## Data flow

```
webview JS --- window.__porffor('action', ...args) ---> on_ipc  (runs on the poll thread)
                                                               |
                                          hash action name -> store {code, raw JSON}
                                                               |
                                  drop-newest if the ring buffer is full (see msg_dropped)
                                                               |
Porffor <-- msg_code() / msg_arg()  (peek) ---- read_msg() consumes ---- same thread
```

JS calls `window.__porffor('action', ...args)`. webview/webview delivers this to
the bound C callback `on_ipc` as a JSON array string, e.g. `["increment", 5]`.
`on_ipc` hashes the **first argument** (the action name) and enqueues
`{code, arg}` in a per-window ring buffer. The Porffor side polls the buffer on
the same thread and dispatches by comparing `code` to precomputed action hashes.

The reverse direction is just `webview_eval()` (run JS) or `webview_set_html()`
(replace the page).

## Threading model

**Single-threaded by construction.** `on_ipc` fires synchronously on the thread
that pumps the event loop (`porffor_webview_poll` / `porffor_webview_run`). The
Porffor consumer reads from the **same** thread, so the ring buffer needs no
lock.

This is why `volatile` was removed from `head`/`tail`: it is not a memory
barrier and only suggested cross-thread safety that does not exist. The real
invariant is "producer and consumer are the same thread", and that is enforced
by the API (you must call `poll` to make `on_ipc` fire, and you consume right
after `poll`).

To pump events on one thread and consume on another, add a mutex around
`head`/`tail`/slot access in `on_ipc` and the consumer functions. Not done today
because Porffor is single-threaded (YAGNI).

## The action hash

`hash_first_string(req)` extracts the first JSON string argument and computes a
polynomial hash:

```
h = 0
for each char c of the action name (JSON-unescaped):
    h = (h * 31 + c) mod 1_000_000_007
```

### Why this exact construction

- **Polynomial base-31, mod a ~1e9 prime.** Distributes names well; the prime
  keeps the value small.
- **`mod 1_000_000_007` chosen so every step stays under 2^33**
  (`h < 1e9`, `h*31 < 3.1e10`). This is the cross-language constraint:
  Porffor's JS does this arithmetic in **f64**, which represents every integer
  up to 2^53 exactly. Staying under 2^33 means the C `unsigned long long`
  result and the Porffor f64 result are **bit-for-bit identical** — no
  `Math.imul`, no 32-bit wrapping, no precision loss to reconcile. The Porffor
  side just writes the same loop in JS (see `examples/counter/app.js`).
- **Full action name, not a prefix.** An earlier version hashed only the first
  5 chars, so `open`, `open-file`, and `open-url` all collided. Hashing the
  whole name fixes that: `open` → 3417674, `open-file` → 149031340.
- **Minimal JSON unescape.** `\n \t \r \b \f \" \\ \/` are decoded so escaped
  action names hash the same as their literal form. Action names are ASCII
  identifiers in practice, so `\uXXXX` is **not** decoded (known ceiling — see
  below).
- **`unsigned long long` accumulator** in C: no signed-overflow UB, and the
  cast to `unsigned int` at the end is well-defined (value < 2^31).

### Cross-language parity anchors

These four values must match between C and the Porffor JS hash. They are
hardcoded in the unit test and exercised end-to-end by `examples/ipc`:

| action      | hash       |
|-------------|------------|
| `increment` | 169045878  |
| `decrement` | 100363258  |
| `open`      | 3417674    |
| `open-file` | 149031340  |

If you change the algorithm, update both the JS helper and these vectors.

## Ring buffer

Each context has a fixed `msgs[MAX_MSGS]` (64 slots) with `unsigned int` head
and tail indices.

- **Pending count = `head - tail`.** Because both are `unsigned int` and we
  never let the queue exceed `MAX_MSGS` (we drop first), `head - tail` is always
  in `[0, MAX_MSGS]` and correct across **unsigned wraparound** — it can never
  reach 2^32. This is why head/tail are `unsigned`, not `int`: an `int` counter
  incremented forever would go negative after 2^31 messages and `idx % MAX_MSGS`
  would index out of bounds.
- **Drop-newest on full.** When the queue is full, `on_ipc` drops the incoming
  message (never overwrites an unread one), increments a `dropped` counter, and
  returns `"overflow"` to JS. The consumer reads `porffor_webview_msg_dropped()`
  to notice; it resets to 0 on read. Drop-newest is chosen over drop-oldest so a
  flooded producer cannot evict messages the app has not seen yet; for IPC
  commands the newest is also the least valuable once the app is behind.
- **Slot = `msgs[head % MAX_MSGS]`.** `MAX_MSGS` is a power of two-friendly 64;
  `%` works for any constant, and the unsigned wrap keeps indices in range
  forever.

## Consumer API contract

| Function | Consumes? | Returns | Notes |
|---|---|---|---|
| `has_msg`     | no  | 0/1            | queue non-empty? |
| `msg_code`    | no  | action hash    | peek the next message's code |
| `msg_arg`     | no  | `const char*`  | peek the next message's **raw JSON**; pointer is stable until the next `msg_arg` call (it is a per-context buffer, copied from the slot so it survives the slot being reused) |
| `read_msg`    | yes | action hash    | consume the next message |
| `msg_dropped` | no  | int            | messages dropped since last call; resets to 0 |

`msg_code` and `msg_arg` **peek**; only `read_msg` **consumes**. This replaced
an earlier design where `read_msg` and `msg_arg` both advanced the tail, so
calling both for one message consumed two messages and `msg_arg` returned the
*next* message's arg — there was no way to read code and arg of one message
atomically.

Typical loop:

```c
while (porffor_webview_has_msg(wv)) {
    int code = porffor_webview_msg_code(wv);   /* peek */
    const char* arg = porffor_webview_msg_arg(wv);  /* peek, raw JSON */
    /* ...dispatch on code... */
    porffor_webview_read_msg(wv);              /* consume */
}
```

`msg_arg` returns the **whole raw JSON request** (e.g. `["increment",5]`), not
just the action name, so the app can parse additional arguments itself. The
pointer points at a per-context `last_arg` buffer; do not retain it across
another `msg_arg` call — it will be overwritten.

## Handles

`porffor_webview_create` returns a **1-based** handle (index into a 64-slot
`contexts` table). Handle `0` means invalid/error. Every accessor validates the
handle via `get_ctx` and returns a safe zero/empty value for an invalid handle.
`destroy` marks the slot free; the next `create` reuses it and **resets**
`head`/`tail`/`dropped`/`terminated`/`last_arg` (slots are not left with stale
state).

## Known ceilings (deliberate simplifications)

Each is marked with a `ponytail:` comment in the source naming the ceiling and
the upgrade path.

- **`\uXXXX` not decoded.** Action names are ASCII identifiers. Add UTF-8
  decoding in `hash_first_string` if non-ASCII action names are ever needed.
- **`MAX_MSGS = 64`, `MAX_MSG_LEN = 1024`.** Fine for IPC commands; raise the
  constants if an app floods the queue or sends large payloads.
- **`MAX_CTX = 64`.** Simultaneous webview windows. Raise if an app needs more.
- **Single-threaded.** No lock; consume on the same thread that pumps events.
  Add a mutex around head/tail/slot access to pump-and-consume on separate
  threads.
- **Drop-newest, no backpressure.** A flooding producer's overflow messages are
  silently dropped (counted in `msg_dropped`). Adequate for command-style IPC;
  add flow control if a producer must not lose messages.

## What changed (and why)

The original IPC had several correctness bugs; this is the summary, with the
test that guards each:

| Bug | Fix | Guarded by |
|---|---|---|
| Hash used only the first 5 chars → `open`/`open-file` collided | Hash the full name | `test_hash` (prefix non-collision + vectors) |
| `read_msg` and `msg_arg` both consumed → no atomic code+arg read | `msg_code`/`msg_arg` peek, `read_msg` consumes | `test_peek_consume`, `test_fifo` |
| `int` head/tail overflowed after 2^31 messages → OOB | `unsigned int` head/tail; wrap-safe `head-tail` | `test_wraparound` |
| Full queue silently overwrote unread messages | Drop-newest + `dropped` counter + `msg_dropped` | `test_drop_newest`, `test_dropped_accumulate` |
| `msg_arg` returned a pointer into the ring slot (dangling on reuse) | Copy into a per-context `last_arg` buffer | `test_msg_arg_buffer` |
| `volatile` implied cross-thread safety that didn't exist | Removed; documented the single-thread invariant | (design, see Threading above) |
| `req+2` JSON extraction broke on numbers/escapes/short input | `hash_first_string` scans the JSON array and unescapes | `test_hash` (malformed + unescape) |
| Invalid handles / create failure / no slot reuse untested | Validated + reset-on-reuse | `test_invalid_handle`, `test_handle_table`, `test_max_ctx` |

## Testing

- **`make test`** — headless C unit test (`src/webviewc/test/test_ipc.c`). It
  `#include`s the implementation to reach the file-static `hash_first_string`,
  `on_ipc`, and the `contexts` table, stubs the webview API, and dead-strips the
  unused platform event-loop functions so it links with **no display, no
  WebKit, no Cocoa/gtk**. Covers hash vectors, unescape, malformed input,
  peek/consume, FIFO, drop-newest, `msg_dropped`, unsigned wraparound, the
  `msg_arg` buffer, handle validation, create failure, slot reuse, and
  `MAX_CTX` exhaustion. 200 assertions.
- **`make run-ipc`** — end-to-end round-trip (`examples/ipc/app.js`) with the
  real webview/webview dylib: the page auto-fires
  `window.__porffor('testaction')`, the Porffor loop reads it back and verifies
  the hash matches the JS-computed value. Confirms C↔Porffor parity and the
  full JS→C→Porffor path. Prints `IPC_OK` / `NO_DROPS` on success.
- **`examples/counter/app.js`** — interactive demo using the same hash helper,
  so it doubles as a parity sanity check whenever the counter is run.
