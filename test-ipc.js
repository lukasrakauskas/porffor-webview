const {
  porffor_webview_create,
  porffor_webview_poll,
  porffor_webview_destroy,
  porffor_webview_set_html,
  porffor_webview_has_msg,
  porffor_webview_msg_code,
  porffor_webview_eval
} = Porffor.dlopen("./build/webview.dylib", {
  porffor_webview_create:   { parameters: ["i32"], result: "i32" },
  porffor_webview_poll:     { parameters: ["i32"], result: "i32" },
  porffor_webview_destroy:  { parameters: ["i32"], result: "void" },
  porffor_webview_set_html: { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_has_msg:  { parameters: ["i32"], result: "i32" },
  porffor_webview_msg_code: { parameters: ["i32"], result: "i32" },
  porffor_webview_eval:     { parameters: ["i32", "buffer"], result: "void" },
});

var wv = porffor_webview_create(1);
porffor_webview_set_html(wv, "<h1>IPC test</h1><script>window.__porffor('test')</script>");

var i = 0;
while (i < 100) {
  porffor_webview_poll(wv);
  if (porffor_webview_has_msg(wv)) {
    var msg = porffor_webview_msg_code(wv);
  }
  i = i + 1;
}

porffor_webview_eval(wv, "document.title = 'done'");
porffor_webview_destroy(wv);
