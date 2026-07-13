#include "porffor-webview.h"
#include "webview/webview.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifdef __APPLE__
#import <Cocoa/Cocoa.h>
#elif defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <gtk/gtk.h>
#endif

#define MAX_CTX 64
#define MAX_MSGS 64
#define MAX_MSG_LEN 1024

typedef struct {
  int code;
  char arg[MAX_MSG_LEN];
} msg_t;

typedef struct {
  webview_t wv;
  int used;
  msg_t msgs[MAX_MSGS];
  volatile int msg_head;
  volatile int msg_tail;
  volatile int terminated;
} ctx_t;

static ctx_t contexts[MAX_CTX];

/* Hash the first N chars of a string using polynomial hash.
   N=5 stays within int32 range (no overflow) and matches
   Porffor's f64 arithmetic precisely (no precision loss). */
#define IPC_HASH_N 5

static int hash_action(const char* s) {
  int h = 0;
  for (int i = 0; i < IPC_HASH_N && s[i] && s[i] != '"'; i++) {
    h = h * 31 + (unsigned char)s[i];
  }
  return h;
}

/* Binding callback for IPC: JS calls window.__porffor(...)
   req = JSON array of arguments, e.g. '["increment"]'
   The action name starts at req+2 (after the opening '["'). */
static void on_ipc(const char* id, const char* req, void* arg) {
  ctx_t* ctx = (ctx_t*)arg;
  msg_t* msg = &ctx->msgs[ctx->msg_head % MAX_MSGS];
  int len = (int)strlen(req);
  if (len > MAX_MSG_LEN - 1) len = MAX_MSG_LEN - 1;
  memcpy(msg->arg, req, len);
  msg->arg[len] = 0;
  msg->code = hash_action(req + 2);
  ctx->msg_head++;
  webview_return(ctx->wv, id, 0, "\"ok\"");
}

/* Return an i32 handle (index into contexts table) */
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
  ctx->terminated = 0;

  webview_bind(ctx->wv, "__porffor", on_ipc, ctx);
  /* Return 1-based index so handle 0 means invalid */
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

int porffor_webview_has_msg(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return 0;
  return ctx->msg_head != ctx->msg_tail ? 1 : 0;
}

int porffor_webview_msg_code(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return 0;
  if (ctx->msg_head == ctx->msg_tail) return 0;
  return ctx->msgs[ctx->msg_tail % MAX_MSGS].code;
}

int porffor_webview_read_msg(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return 0;
  if (ctx->msg_head == ctx->msg_tail) return 0;
  int code = ctx->msgs[ctx->msg_tail % MAX_MSGS].code;
  ctx->msg_tail++;
  return code;
}

const char* porffor_webview_msg_arg(int wv) {
  ctx_t* ctx = get_ctx(wv);
  if (!ctx) return "";
  if (ctx->msg_head == ctx->msg_tail) return "";
  msg_t* msg = &ctx->msgs[ctx->msg_tail % MAX_MSGS];
  ctx->msg_tail++;
  return msg->arg;
}
