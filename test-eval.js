const {
  porffor_webview_create,
  porffor_webview_poll,
  porffor_webview_destroy,
  porffor_webview_set_html,
  porffor_webview_eval
} = Porffor.dlopen("./build/webview.dylib", {
  porffor_webview_create:   { parameters: ["i32"], result: "i32" },
  porffor_webview_poll:     { parameters: ["i32"], result: "i32" },
  porffor_webview_destroy:  { parameters: ["i32"], result: "void" },
  porffor_webview_set_html: { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_eval:     { parameters: ["i32", "buffer"], result: "void" },
});

var wv = porffor_webview_create(1);
porffor_webview_set_html(wv, "<h1>Eval test</h1>");

var i = 0;
while (i < 100) {
  porffor_webview_poll(wv);
  i = i + 1;
}

porffor_webview_eval(wv, "document.body.innerHTML += '<p>EVAL</p>'");

porffor_webview_destroy(wv);
