const {
  porffor_webview_create,
  porffor_webview_poll,
  porffor_webview_destroy,
  porffor_webview_set_html,
  porffor_webview_set_size,
  porffor_webview_has_msg,
  porffor_webview_read_msg,
  porffor_webview_msg_dropped
} = Porffor.dlopen("./build/webview.dylib", {
  porffor_webview_create:      { parameters: ["i32"], result: "i32" },
  porffor_webview_poll:        { parameters: ["i32"], result: "i32" },
  porffor_webview_destroy:     { parameters: ["i32"], result: "void" },
  porffor_webview_set_html:    { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_set_size:    { parameters: ["i32", "i32", "i32"], result: "void" },
  porffor_webview_has_msg:     { parameters: ["i32"], result: "i32" },
  porffor_webview_read_msg:    { parameters: ["i32"], result: "i32" },
  porffor_webview_msg_dropped: { parameters: ["i32"], result: "i32" }
});

var H_TEST = 0;
{
  var h = 0;
  var s = 'testaction';
  for (var i = 0; i < s.length; i++) { var c = s.charCodeAt(i); h = (h * 31 + c) % 1000000007; }
  H_TEST = h;
}

var HTML = "<html><body><script>setTimeout(function(){window.__porffor('testaction');},50);</script></body></html>";

var wv = porffor_webview_create(0);
if (wv === 0) {
  Porffor.printStatic("NO_WEBVIEW\n");
} else {
  porffor_webview_set_size(wv, 200, 200);
  porffor_webview_set_html(wv, HTML);

  var got = 0;
  for (var i = 0; i < 1000; i++) {
    porffor_webview_poll(wv);
    if (porffor_webview_has_msg(wv)) {
      var code = porffor_webview_read_msg(wv);
      if (code === H_TEST) {
        Porffor.printStatic("IPC_OK\n");
      } else {
        Porffor.printStatic("IPC_WRONG_CODE\n");
      }
      var dropped = porffor_webview_msg_dropped(wv);
      if (dropped === 0) {
        Porffor.printStatic("NO_DROPS\n");
      } else {
        Porffor.printStatic("DROPS\n");
      }
      got = 1;
      i = 1000;
    }
  }
  if (got === 0) {
    Porffor.printStatic("IPC_TIMEOUT\n");
  }
  porffor_webview_destroy(wv);
}
