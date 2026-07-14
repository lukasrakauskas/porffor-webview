// Non-interactive regression test for the porffor-desktop library.
// Auto-fires three IPC actions and verifies pd_hash + pd_read_msg dispatch
// matches ALL of them (every if/else branch), then reports drops. The
// Makefile bundles lib + this file and expands pd_hash() to literals via
// tools/gen-hashes.js before compiling. Run: make run-lib-demo

var HTML = "<html><body><script>" +
  "setTimeout(function(){" +
    "window.__porffor('increment');" +
    "window.__porffor('decrement');" +
    "window.__porffor('reset');" +
  "},50);" +
  "</script></body></html>";

var INC = pd_hash("increment");
var DEC = pd_hash("decrement");
var RESET = pd_hash("reset");

var wv = pd_create(0);
if (wv === 0) {
  Porffor.printStatic("NO_WEBVIEW\n");
} else {
  pd_set_size(wv, 200, 200);
  pd_set_html(wv, HTML);

  var seenInc = 0;
  var seenDec = 0;
  var seenReset = 0;
  var seenOther = 0;
  var done = 0;

  for (var i = 0; i < 1000 && done === 0; i++) {
    pd_poll(wv);
    while (pd_has_msg(wv)) {
      var code = pd_read_msg(wv);
      if (code === INC) { seenInc = 1; }
      else if (code === DEC) { seenDec = 1; }
      else if (code === RESET) { seenReset = 1; }
      else { seenOther = 1; }
      if (seenInc === 1 && seenDec === 1 && seenReset === 1) { done = 1; }
    }
  }

  if (done === 1) { Porffor.printStatic("LIB_DISPATCH_OK\n"); }
  else { Porffor.printStatic("LIB_DISPATCH_FAIL\n"); }
  if (seenOther === 1) { Porffor.printStatic("LIB_UNKNOWN_ACTION\n"); }
  if (pd_msg_dropped(wv) === 0) { Porffor.printStatic("LIB_NO_DROPS\n"); }
  else { Porffor.printStatic("LIB_DROPS\n"); }

  pd_destroy(wv);
}
