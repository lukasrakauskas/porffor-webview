const {
  porffor_webview_create,
  porffor_webview_poll,
  porffor_webview_destroy,
  porffor_webview_set_html,
  porffor_webview_has_msg,
  porffor_webview_msg_code
} = Porffor.dlopen("./build/webview.dylib", {
  porffor_webview_create:   { parameters: ["i32"], result: "i32" },
  porffor_webview_poll:     { parameters: ["i32"], result: "i32" },
  porffor_webview_destroy:  { parameters: ["i32"], result: "void" },
  porffor_webview_set_html: { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_has_msg:  { parameters: ["i32"], result: "i32" },
  porffor_webview_msg_code: { parameters: ["i32"], result: "i32" },
});

var wv = porffor_webview_create(1);
porffor_webview_set_html(wv, "<h1>Msg test</h1>");

var i = 0;
while (i < 100) {
  porffor_webview_poll(wv);
  if (porffor_webview_has_msg(wv)) {
    var msg = porffor_webview_msg_code(wv);
  }
  i = i + 1;
}

porffor_webview_destroy(wv);
