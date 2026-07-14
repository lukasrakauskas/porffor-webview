/* porffor-desktop.js — developer-facing IPC + webview library.
 *
 * Hides the C FFI boilerplate and the action-hash algorithm behind a small,
 * flat API. Build with the Makefile (or see docs/library.md): it concatenates
 * this file BEFORE your app, expands pd_hash() calls to literals via
 * tools/gen-hashes.js, then compiles with `porf native`. No module system is
 * used because Porffor AOT compiles a single flat scope.
 *
 * IPC: JS in the webview calls window.__porffor('action', ...args). Your app
 * precomputes an opaque token per action with pd_hash('action') and compares
 * pd_read_msg() against those tokens in a plain if/else. You never write the
 * hash loop or see its constants -- pd_hash is a build-time macro expanded by
 * tools/gen-hashes.js into a numeric literal (a runtime pd_hash function is
 * unreliable in Porffor native AOT; see docs/library.md).
 *
 *     var INC = pd_hash('increment');
 *     var DEC = pd_hash('decrement');
 *     var alive = pd_poll(wv);
 *     while (alive) {
 *       while (pd_has_msg(wv)) {
 *         var code = pd_read_msg(wv);
 *         if (code === INC)      pd_eval(wv, "...");
 *         else if (code === DEC) pd_eval(wv, "...");
 *       }
 *       alive = pd_poll(wv);
 *     }
 *
 * The static if/else dispatch is required by Porffor's AOT: dynamic dispatch
 * tables (array/object of functions) and callback parameters do not run in
 * native AOT, so ipc.on('name', fn) is not implementable. See docs/ipc.md and
 * docs/library.md.
 *
 * Dylib path: the path passed to Porffor.dlopen MUST be a string literal
 * (Porffor resolves it at compile time; a variable path throws at runtime).
 * Edit the literal in the Porffor.dlopen call below if your webview.dylib lives
 * elsewhere. It defaults to ./build/webview.dylib, which is where `make dylib`
 * puts it and the Makefile copies it for each example.
 */

var {
  porffor_webview_create,
  porffor_webview_destroy,
  porffor_webview_set_html,
  porffor_webview_eval,
  porffor_webview_set_title,
  porffor_webview_set_size,
  porffor_webview_navigate,
  porffor_webview_poll,
  porffor_webview_run,
  porffor_webview_terminate,
  porffor_webview_has_msg,
  porffor_webview_read_msg,
  porffor_webview_msg_arg,
  porffor_webview_msg_dropped
} = Porffor.dlopen("./build/webview.dylib", {
  porffor_webview_create:      { parameters: ["i32"], result: "i32" },
  porffor_webview_destroy:     { parameters: ["i32"], result: "void" },
  porffor_webview_set_html:    { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_eval:        { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_set_title:   { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_set_size:    { parameters: ["i32", "i32", "i32"], result: "void" },
  porffor_webview_navigate:    { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_poll:        { parameters: ["i32"], result: "i32" },
  porffor_webview_run:         { parameters: ["i32"], result: "void" },
  porffor_webview_terminate:   { parameters: ["i32"], result: "void" },
  porffor_webview_has_msg:     { parameters: ["i32"], result: "i32" },
  porffor_webview_read_msg:    { parameters: ["i32"], result: "i32" },
  porffor_webview_msg_arg:     { parameters: ["i32"], result: "i32" },
  porffor_webview_msg_dropped: { parameters: ["i32"], result: "i32" }
});

/* Wrappers with clean pd_* names. We wrap (not alias) because Porffor does
   not propagate an FFI function's signature through a var alias, so aliased
   buffer params (set_html/eval/...) silently break. A wrapper calls the
   original bound name, so the signature is known at the FFI call site. */
function pd_create(debug)      { return porffor_webview_create(debug); }
function pd_destroy(wv)        { porffor_webview_destroy(wv); }
function pd_set_html(wv, html) { porffor_webview_set_html(wv, html); }
function pd_eval(wv, js)       { porffor_webview_eval(wv, js); }
function pd_set_title(wv, t)   { porffor_webview_set_title(wv, t); }
function pd_set_size(wv, w, h) { porffor_webview_set_size(wv, w, h); }
function pd_navigate(wv, url)  { porffor_webview_navigate(wv, url); }
function pd_poll(wv)           { return porffor_webview_poll(wv); }
function pd_run(wv)            { porffor_webview_run(wv); }
function pd_terminate(wv)      { porffor_webview_terminate(wv); }
function pd_has_msg(wv)        { return porffor_webview_has_msg(wv); }
function pd_read_msg(wv)       { return porffor_webview_read_msg(wv); }
function pd_msg_arg(wv)        { return porffor_webview_msg_arg(wv); }
function pd_msg_dropped(wv)    { return porffor_webview_msg_dropped(wv); }

/* Opaque action token for 'name'. Compare pd_read_msg() against this.
   Same algorithm as the C side (poly-31 / mod 1e9+7 over the full name), so a
   token computed here matches the code the webview produces for the same
   action. You never need to know the constants. */
function pd_hash(name) {
  var h = 0;
  for (var i = 0; i < name.length; i++) {
    h = (h * 31 + name.charCodeAt(i)) % 1000000007;
  }
  return h;
}
