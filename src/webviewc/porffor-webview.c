#include "porffor-webview.h"
#include "webview/webview.h"

#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
#import <Cocoa/Cocoa.h>
#elif defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <gtk/gtk.h>
#endif

#define MAX_CTX     64
#define MAX_MSGS    64
#define MAX_MSG_LEN 1024

/* IPC hash: polynomial base-31 modulo a ~1e9 prime.
   Kept under 2^33 at every step (h < 1e9, h*31 < 3.1e10) so Porffor's f64
   arithmetic reproduces it bit-for-bit in JS -- no Math.imul / 32-bit wrap
   needed. Hashes the FULL action name, so 'open' and 'open-file' no longer
   collide. See the matching hash in examples/counter/app.js. */
#define IPC_HASH_P 1000000007u

typedef struct {
  unsigned int code;          /* hash of the action name */
  char arg[MAX_MSG_LEN];      /* raw JSON request, e.g. '["increment",5]' */
} msg_t;

typedef struct {
  webview_t wv;
  int used;
  msg_t msgs[MAX_MSGS];
  unsigned int msg_head;      /* next write index (compared mod MAX_MSGS) */
  unsigned int msg_tail;      /* next read index  (compared mod MAX_MSGS) */
  unsigned int dropped;       /* messages dropped because the queue was full */
  char last_arg[MAX_MSG_LEN]; /* stable buffer returned by msg_arg() */
  int terminated;             /* set by terminate(), read by poll()/run() */
} ctx_t;

static ctx_t contexts[MAX_CTX];

/* Hash the first JSON string argument of req, unescaping standard JSON
   escapes. The action name is the first argument: window.__porffor('action', ...).
   Scans in place so action names of any length hash without a fixed buffer. */
static unsigned int hash_first_string(const char* req) {
  unsigned long long h = 0;
  if (!req) return 0;
  const char* p = req;
  while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
  if (*p != '[') return 0;
  p++;
  while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
  if (*p != '"') return 0;    /* first arg must be a string (the action name) */
  p++;
  while (*p && *p != '"') {
    unsigned char c = (unsigned char)*p++;
    if (c == '\\' && *p) {
      char e = *p++;
      switch (e) {
        case 'n': c = '\n'; break;
        case 't': c = '\t'; break;
        case 'r': c = '\r'; break;
        case 'b': c = '\b'; break;
        case 'f': c = '\f'; break;
        case '"': c = '"'; break;
        case '\\': c = '\\'; break;
        case '/': c = '/'; break;
        /* ponytail: \uXXXX not decoded; action names are ASCII identifiers.
           Add UTF-8 decode here if non-ASCII action names are ever needed. */
        default: c = (unsigned char)e; break;
      }
    }
    h = (h * 31u + c) % IPC_HASH_P;
  }
  return (unsigned int)h;
}

/* IPC binding callback. JS calls window.__porffor('action', ...args); webview
   delivers req as a JSON array, e.g. '["increment",5]'.
   Threading: this fires synchronously on the thread that pumps the event loop
   (porffor_webview_poll / _run). The consumer reads from the SAME thread, so no
   lock is needed. If you ever pump events on one thread and consume on another,
   add a mutex around head/tail/slot access. */
static void on_ipc(const char* id, const char* req, void* arg) {
  ctx_t* ctx = (ctx_t*)arg;

  /* Drop-newest on a full queue: never overwrite an unread message.
     (head - tail) is the pending count, correct across unsigned wraparound
     because it can never reach 2^32 -- we drop at MAX_MSGS. */
  if (ctx->msg_head - ctx->msg_tail >= MAX_MSGS) {
    ctx->dropped++;
    webview_return(ctx->wv, id, 0, "\"overflow\"");
    return;
  }

  msg_t* msg = &ctx->msgs[ctx->msg_head % MAX_MSGS];
  size_t len = req ? strlen(req) : 0;
  if (len > MAX_MSG_LEN - 1) len = MAX_MSG_LEN - 1;
  if (len) memcpy(msg->arg, req, len);
  msg->arg[len] = 0;
  msg->code = hash_first_string(req);

  ctx->msg_head++;
  webview_return(ctx->wv, id, 0, "\"ok\"");
}

/* Return a 1-based handle (index into contexts); 0 means invalid/error. */
int porffor_webview_create(int debug) {
  int idx = -1;
  for (int i = 0; i < MAX_CTX; i++) {
    if (!contexts[i].used) { idx = i; break; }
  }
  if (idx < 0) return 0;

  ctx_t* ctx = &contexts[idx];
  ctx->wv = webview_create(debug, NULL);
  if (!ctx->wv) return 0;

  ctx->used = 1;
  ctx->msg_head = 0;
  ctx->msg_tail = 0;
  ctx->dropped = 0;
  ctx->terminated = 0;
  ctx->last_arg[0] = 0;

  webview_bind(ctx->wv, "__porffor", on_ipc, ctx);
  return idx + 1;
}

static ctx_t* get_ctx(int handle) {
  int idx = handle - 1;
  if (idx < 0 || idx >= MAX_CTX) return NULL;
  if (!contexts[idx].used) return NULL;
  return &contexts[idx];
}

void porffor_webview_destroy(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return;
  if (ctx->wv) webview_destroy(ctx->wv);
  ctx->used = 0;
}

void porffor_webview_set_html(int wv, const char* html) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return;
  webview_set_html(ctx->wv, html);
}

void porffor_webview_eval(int wv, const char* js) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return;
  webview_eval(ctx->wv, js);
}

void porffor_webview_set_title(int wv, const char* title) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return;
  webview_set_title(ctx->wv, title);
}

void porffor_webview_set_size(int wv, int width, int height) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return;
  webview_set_size(ctx->wv, width, height, WEBVIEW_HINT_NONE);
}

void porffor_webview_navigate(int wv, const char* url) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return;
  webview_navigate(ctx->wv, url);
}

int porffor_webview_poll(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return 0;
  if (ctx->terminated) return 0;

#ifdef __APPLE__
  static int first = 1;
  @autoreleasepool {
    if (first) { [NSApp finishLaunching]; first = 0; }
    NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                        untilDate:[NSDate dateWithTimeIntervalSinceNow:0.001]
                                           inMode:NSDefaultRunLoopMode
                                          dequeue:YES];
    if (event) {
      [NSApp sendEvent:event];
      [NSApp updateWindows];
    }
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, true);
  }
#elif defined(_WIN32)
  MSG msg;
  while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
#elif defined(__linux__)
  while (gtk_events_pending()) {
    gtk_main_iteration();
  }
#endif

  return !ctx->terminated;
}

void porffor_webview_run(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return;
  ctx->terminated = 0;
  while (porffor_webview_poll(wv)) {
    /* pump events */
  }
}

void porffor_webview_terminate(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return;
  ctx->terminated = 1;
}

/* --- IPC consumer API -----------------------------------------------------
   has_msg:     queue non-empty?
   msg_code:    peek the action hash of the next message (no consume)
   msg_arg:     peek the raw JSON of the next message (no consume); the returned
                pointer is stable until the next msg_arg() call
   read_msg:    consume the next message, return its action hash
   msg_dropped: count of messages dropped since last call (resets to 0)
   Typical flow: while (has_msg) { code = msg_code; arg = msg_arg; ...; read_msg; }
   -------------------------------------------------------------------------- */

int porffor_webview_has_msg(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return 0;
  return ctx->msg_head != ctx->msg_tail ? 1 : 0;
}

int porffor_webview_msg_code(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return 0;
  if (ctx->msg_head == ctx->msg_tail) return 0;
  return (int)ctx->msgs[ctx->msg_tail % MAX_MSGS].code;
}

const char* porffor_webview_msg_arg(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return "";
  if (ctx->msg_head == ctx->msg_tail) return "";
  msg_t* msg = &ctx->msgs[ctx->msg_tail % MAX_MSGS];
  memcpy(ctx->last_arg, msg->arg, MAX_MSG_LEN);
  ctx->last_arg[MAX_MSG_LEN - 1] = 0;
  return ctx->last_arg;
}

int porffor_webview_read_msg(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return 0;
  if (ctx->msg_head == ctx->msg_tail) return 0;
  int code = (int)ctx->msgs[ctx->msg_tail % MAX_MSGS].code;
  ctx->msg_tail++;
  return code;
}

int porffor_webview_msg_dropped(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return 0;
  int d = (int)ctx->dropped;
  ctx->dropped = 0;
  return d;
}
