/* Headless unit test for the IPC layer.
 *
 * Approach: #include the implementation file so we can reach its file-static
 * pieces (hash_first_string, on_ipc, the contexts table, ctx_t) and exercise
 * them directly. The webview C API is stubbed out -- the test never drives a
 * real window, so it runs anywhere with no display, no WebKit, no Cocoa/gtk.
 * The platform-dependent event-loop functions (poll/run/terminate/navigate/
 * set_*) are never called here and are dead-stripped at link time, so the test
 * links without any platform frameworks.
 *
 * Build:  make test    (see Makefile)
 * Run:    ./build/test_ipc
 *
 * What this covers (each maps to a bug that was fixed or an invariant that
 * must hold):
 *   - hash_first_string: known vectors, full-length (no prefix collision),
 *     JSON unescape, malformed/non-string-first-arg -> 0, NULL -> 0
 *   - on_ipc + consumer API: peek vs consume, FIFO order, raw-JSON arg
 *   - ring buffer: drop-newest on full queue, msg_dropped count + reset
 *   - unsigned head/tail wraparound at the UINT_MAX boundary
 *   - msg_arg stable buffer (same per-ctx buffer; stale pointers unsafe)
 *   - handle validation, create failure, slot reuse, MAX_CTX exhaustion
 *
 * The four hardcoded hash vectors (169045878, ...) are the cross-language
 * anchors: they MUST match the Porffor JS hash (see docs/ipc.md and the
 * e2e test examples/ipc/app.js). Changing the hash algorithm updates these.
 */
#include <stdio.h>
#include <string.h>

/* Bring in the implementation (and its file-static symbols). The stub
   webview/webview.h is found via -Isrc/webviewc/test; the real public header
   via -Isrc/webviewc. */
#include "porffor-webview.c"

/* ---- stub webview API (headless) --------------------------------------- */
static int         g_wv_create_fail = 0;
static const char* g_last_return = NULL;

webview_t webview_create(int debug, void* reserved) {
    (void)debug; (void)reserved;
    return g_wv_create_fail ? NULL : (webview_t)0x1;
}
void webview_destroy(webview_t w)                 { (void)w; }
void webview_set_html(webview_t w, const char* h) { (void)w; (void)h; }
void webview_eval(webview_t w, const char* j)     { (void)w; (void)j; }
void webview_set_title(webview_t w, const char* t){ (void)w; (void)t; }
void webview_set_size(webview_t w, int wd, int ht, int h) { (void)w; (void)wd; (void)ht; (void)h; }
void webview_navigate(webview_t w, const char* u) { (void)w; (void)u; }
void webview_bind(webview_t w, const char* name,
                  void (*fn)(const char*, const char*, void*), void* arg) {
    (void)w; (void)name; (void)fn; (void)arg;   /* test calls on_ipc directly */
}
void webview_return(webview_t w, const char* id, int status, const char* result) {
    (void)w; (void)id; (void)status;
    g_last_return = result;   /* lets us assert "ok" vs "overflow" */
}

/* ---- harness ----------------------------------------------------------- */
static int g_pass = 0, g_fail = 0;
#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL: %s\n", msg); } \
} while (0)

/* Enqueue a JSON request into the context for handle h, as the webview would. */
static void fire(int h, const char* req) {
    on_ipc("id", req, &contexts[h - 1]);
}

/* Build ["m<digits>"] into out (used for bulk fill / FIFO / drop tests). */
static void build_mi(char* out, int i) {
    int p = 0;
    out[p++] = '['; out[p++] = '"'; out[p++] = 'm';
    if (i == 0) {
        out[p++] = '0';
    } else {
        char t[8]; int tp = 0;
        while (i > 0) { t[tp++] = (char)('0' + (i % 10)); i /= 10; }
        while (tp > 0) out[p++] = t[--tp];
    }
    out[p++] = '"'; out[p++] = ']'; out[p++] = 0;
}

/* ---- tests ------------------------------------------------------------- */

/* The four vectors below are the cross-language parity anchors: they must
   equal the Porffor JS hash of the same action names. */
#define H_INC   169045878u   /* "increment" */
#define H_DEC   100363258u   /* "decrement" */
#define H_OPEN  3417674u     /* "open"      */
#define H_OF    149031340u   /* "open-file" */

static void test_hash(void) {
    CHECK(hash_first_string("[\"increment\"]") == H_INC, "hash increment vector");
    CHECK(hash_first_string("[\"decrement\"]") == H_DEC, "hash decrement vector");
    CHECK(hash_first_string("[\"open\"]")      == H_OPEN,"hash open vector");
    CHECK(hash_first_string("[\"open-file\"]") == H_OF,  "hash open-file vector");

    /* Regression: hashing the FULL name means prefixes no longer collide. */
    CHECK(hash_first_string("[\"open\"]") != hash_first_string("[\"open-file\"]"),
          "open != open-file (prefix collision)");
    CHECK(hash_first_string("[\"open\"]") != hash_first_string("[\"open-url\"]"),
          "open != open-url (prefix collision)");
    CHECK(hash_first_string("[\"open-file\"]") != hash_first_string("[\"open-folder\"]"),
          "open-file != open-folder");

    /* Malformed input / non-string first arg -> 0 (never a valid action hash). */
    CHECK(hash_first_string(NULL) == 0,    "hash NULL -> 0");
    CHECK(hash_first_string("hello") == 0, "hash non-array -> 0");
    CHECK(hash_first_string("[]") == 0,    "hash empty array -> 0");
    CHECK(hash_first_string("[42]") == 0,  "hash number first arg -> 0");
    CHECK(hash_first_string("[true]") == 0,"hash bool first arg -> 0");
    CHECK(hash_first_string("[null]") == 0,"hash null first arg -> 0");

    /* JSON unescape: escaped control char must equal a literal control char.
       Built from char arrays to avoid C-escape ambiguity in string literals. */
    {   /* ["a\tb"]  vs  ["a<tab>b"] */
        char esc[8] = { '[','"','a','\\','t','b','"',']' };
        char lit[8] = { '[','"','a','\t','b','"',']' };
        CHECK(hash_first_string(esc) == hash_first_string(lit), "unescape \\t");
    }
    {   /* ["a\nb"]  vs  ["a<nl>b"] */
        char esc[8] = { '[','"','a','\\','n','b','"',']' };
        char lit[8] = { '[','"','a','\n','b','"',']' };
        CHECK(hash_first_string(esc) == hash_first_string(lit), "unescape \\n");
    }
    {   /* ["a\rb"]  vs  ["a<cr>b"] */
        char esc[8] = { '[','"','a','\\','r','b','"',']' };
        char lit[8] = { '[','"','a','\r','b','"',']' };
        CHECK(hash_first_string(esc) == hash_first_string(lit), "unescape \\r");
    }
    {   /* \" and \\\\ must not terminate the string early */
        char q[8]  = { '[','"','a','\\','"','b','"',']' };   /* ["a\"b"] */
        char bs[8] = { '[','"','a','\\','\\','b','"',']' };  /* ["a\\b"]  */
        char tr[4] = { '[','"','a','"' };                    /* ["a"      (truncated) */
        CHECK(hash_first_string(q)  != 0,                   "unescape \\\" non-zero");
        CHECK(hash_first_string(q)  != hash_first_string(tr),"unescape \\\" not truncated");
        CHECK(hash_first_string(bs) != hash_first_string(tr),"unescape \\\\ not truncated");
    }
}

static void test_peek_consume(void) {
    int h = porffor_webview_create(0);
    CHECK(h == 1, "create returns handle 1");

    /* Empty queue: all accessors are zero / empty, no consume side-effects. */
    CHECK(porffor_webview_has_msg(h) == 0,  "empty has_msg");
    CHECK(porffor_webview_msg_code(h) == 0, "empty msg_code");
    CHECK(strcmp(porffor_webview_msg_arg(h), "") == 0, "empty msg_arg");
    CHECK(porffor_webview_read_msg(h) == 0, "empty read_msg");
    CHECK(porffor_webview_msg_dropped(h) == 0, "no drops initially");

    /* Enqueue one. arg is the FULL raw JSON request, not just the action. */
    fire(h, "[\"increment\",5]");
    CHECK(g_last_return && strcmp(g_last_return, "\"ok\"") == 0, "on_ipc returns ok");
    CHECK(porffor_webview_has_msg(h) == 1, "has_msg after fire");

    /* msg_code / msg_arg PEEK: repeatable, no consume. */
    CHECK((unsigned)porffor_webview_msg_code(h) == H_INC, "peek code == hash");
    CHECK((unsigned)porffor_webview_msg_code(h) == H_INC, "peek code idempotent");
    CHECK(strcmp(porffor_webview_msg_arg(h), "[\"increment\",5]") == 0, "peek arg raw JSON");
    CHECK(porffor_webview_has_msg(h) == 1, "peek did not consume");

    /* read_msg CONSUMES and returns the hash; queue empties. */
    CHECK((unsigned)porffor_webview_read_msg(h) == H_INC, "read_msg returns hash");
    CHECK(porffor_webview_has_msg(h) == 0, "consumed -> empty");

    porffor_webview_destroy(h);
}

static void test_fifo(void) {
    int h = porffor_webview_create(0);
    fire(h, "[\"open\"]");
    fire(h, "[\"open-file\"]");
    fire(h, "[\"decrement\"]");
    unsigned exp[3] = {
        hash_first_string("[\"open\"]"),
        hash_first_string("[\"open-file\"]"),
        hash_first_string("[\"decrement\"]"),
    };
    for (int i = 0; i < 3; i++) {
        CHECK(porffor_webview_has_msg(h) == 1, "fifo has_msg");
        CHECK((unsigned)porffor_webview_msg_code(h) == exp[i], "fifo peek order");
        CHECK((unsigned)porffor_webview_read_msg(h) == exp[i], "fifo read order");
    }
    CHECK(porffor_webview_has_msg(h) == 0, "fifo drained");
    porffor_webview_destroy(h);
}

static void test_drop_newest(void) {
    int h = porffor_webview_create(0);

    /* Fill the queue to capacity (MAX_MSGS). */
    for (int i = 0; i < MAX_MSGS; i++) {
        char req[16]; build_mi(req, i);
        fire(h, req);
    }
    CHECK(porffor_webview_has_msg(h) == 1, "full queue has_msg");

    /* One over capacity: dropped (drop-NEWEST), oldest preserved. */
    fire(h, "[\"overflow\"]");
    CHECK(g_last_return && strcmp(g_last_return, "\"overflow\"") == 0, "drop returns overflow");
    CHECK(porffor_webview_msg_dropped(h) == 1, "dropped count == 1");

    /* The 64 oldest (m0..m63) are still readable, in order; the overflow is gone. */
    for (int i = 0; i < MAX_MSGS; i++) {
        char req[16]; build_mi(req, i);
        unsigned e = hash_first_string(req);
        CHECK((unsigned)porffor_webview_msg_code(h) == e, "drop-newest preserves oldest (peek)");
        CHECK((unsigned)porffor_webview_read_msg(h) == e, "drop-newest preserves oldest (read)");
    }
    CHECK(porffor_webview_has_msg(h) == 0, "drained after drop test");
    CHECK(porffor_webview_msg_dropped(h) == 0, "dropped reset after read");

    porffor_webview_destroy(h);
}

static void test_dropped_accumulate(void) {
    int h = porffor_webview_create(0);
    for (int i = 0; i < MAX_MSGS; i++) fire(h, "[\"x\"]");   /* fill */
    fire(h, "[\"x\"]");                                        /* drop 1 */
    fire(h, "[\"x\"]");                                        /* drop 2 */
    CHECK(porffor_webview_msg_dropped(h) == 2, "two drops accumulated");
    CHECK(porffor_webview_msg_dropped(h) == 0, "dropped counter resets");
    while (porffor_webview_has_msg(h)) porffor_webview_read_msg(h);
    porffor_webview_destroy(h);
}

static void test_wraparound(void) {
    int h = porffor_webview_create(0);
    ctx_t* ctx = &contexts[h - 1];

    /* Push head/tail to the UINT_MAX boundary: equal => empty. */
    ctx->msg_head = 0xFFFFFFFFu;
    ctx->msg_tail = 0xFFFFFFFFu;
    CHECK(porffor_webview_has_msg(h) == 0, "wrap: equal head/tail is empty");

    /* Enqueue: head++ wraps to 0, lands in slot 0. */
    fire(h, "[\"wrap\"]");
    CHECK(porffor_webview_has_msg(h) == 1, "wrap: has_msg after head wraps");
    CHECK((unsigned)porffor_webview_msg_code(h) == hash_first_string("[\"wrap\"]"),
          "wrap: code readable at slot 0");

    /* Consume: tail++ wraps to 0; queue empties. head-tail stays correct. */
    CHECK((unsigned)porffor_webview_read_msg(h) == hash_first_string("[\"wrap\"]"),
          "wrap: read wraps tail to 0");
    CHECK(porffor_webview_has_msg(h) == 0, "wrap: empty after read wraps");

    porffor_webview_destroy(h);
}

static void test_msg_arg_buffer(void) {
    int h = porffor_webview_create(0);
    /* msg_arg always returns the same per-ctx buffer; keeping a pointer across
       a second msg_arg (on a different message) is unsafe -- it mutates. */
    fire(h, "[\"first\"]");
    const char* p1 = porffor_webview_msg_arg(h);
    porffor_webview_read_msg(h);

    fire(h, "[\"second\"]");
    const char* p2 = porffor_webview_msg_arg(h);
    CHECK(p1 == p2, "msg_arg returns same per-ctx buffer");
    CHECK(strcmp(p2, "[\"second\"]") == 0, "msg_arg updates to latest message");
    /* p1 now also points at "[\"second\"]" -- documented, do not retain. */
    porffor_webview_read_msg(h);
    porffor_webview_destroy(h);
}

static void test_invalid_handle(void) {
    CHECK(porffor_webview_has_msg(0)    == 0, "invalid handle 0 has_msg");
    CHECK(porffor_webview_has_msg(999)  == 0, "invalid handle 999 has_msg");
    CHECK(porffor_webview_has_msg(-1)   == 0, "negative handle has_msg");
    CHECK(porffor_webview_msg_code(0)   == 0, "invalid msg_code");
    CHECK(porffor_webview_msg_code(999) == 0, "invalid msg_code 999");
    CHECK(strcmp(porffor_webview_msg_arg(999), "") == 0, "invalid msg_arg -> empty");
    CHECK(porffor_webview_read_msg(0)   == 0, "invalid read_msg");
    CHECK(porffor_webview_msg_dropped(999) == 0, "invalid msg_dropped");
}

static void test_handle_table(void) {
    /* create fails cleanly when the underlying webview_create returns NULL. */
    g_wv_create_fail = 1;
    CHECK(porffor_webview_create(0) == 0, "create fails -> handle 0");
    g_wv_create_fail = 0;

    /* Second context gets handle 2 (slot 1). */
    int h1 = porffor_webview_create(0);
    int h2 = porffor_webview_create(0);
    CHECK(h1 == 1, "first handle is 1");
    CHECK(h2 == 2, "second handle is 2");

    /* Destroy frees the slot; the next create reuses it (handle 1 again). */
    porffor_webview_destroy(h1);
    int h3 = porffor_webview_create(0);
    CHECK(h3 == 1, "destroyed slot reused -> handle 1");
    /* Reused context must start empty (create resets head/tail). */
    CHECK(porffor_webview_has_msg(h3) == 0, "reused slot starts empty");

    porffor_webview_destroy(h2);
    porffor_webview_destroy(h3);
}

static void test_max_ctx(void) {
    int handles[MAX_CTX];
    int ok = 0;
    for (int i = 0; i < MAX_CTX; i++) {
        handles[i] = porffor_webview_create(0);
        if (handles[i] > 0) ok++;
    }
    CHECK(ok == MAX_CTX, "created MAX_CTX contexts");
    CHECK(porffor_webview_create(0) == 0, "MAX_CTX+1 -> handle 0");
    for (int i = 0; i < MAX_CTX; i++) porffor_webview_destroy(handles[i]);
}

int main(void) {
    test_hash();
    test_peek_consume();
    test_fifo();
    test_drop_newest();
    test_dropped_accumulate();
    test_wraparound();
    test_msg_arg_buffer();
    test_invalid_handle();
    test_handle_table();
    test_max_ctx();

    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
