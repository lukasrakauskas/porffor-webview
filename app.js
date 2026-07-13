const {
  porffor_webview_create,
  porffor_webview_run,
  porffor_webview_destroy,
  porffor_webview_set_html,
  porffor_webview_set_title,
  porffor_webview_set_size
} = Porffor.dlopen("./build/webview.dylib", {
  porffor_webview_create:   { parameters: ["i32"], result: "i32" },
  porffor_webview_run:      { parameters: ["i32"], result: "void" },
  porffor_webview_destroy:  { parameters: ["i32"], result: "void" },
  porffor_webview_set_html: { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_set_title:{ parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_set_size: { parameters: ["i32", "i32", "i32"], result: "void" },
});

var html = "<!DOCTYPE html><html><head><meta charset='utf-8'><style>*{margin:0;padding:0;box-sizing:border-box}body{font-family:-apple-system,system-ui,sans-serif;background:#0f0f23;color:#ccc;display:flex;justify-content:center;align-items:center;min-height:100vh}.card{background:#1a1a3e;border-radius:16px;padding:40px;text-align:center;max-width:500px}h1{color:#e94560;font-size:28px;margin-bottom:12px}p{color:#8899b0}</style></head><body><div class=card><h1>It works!</h1><p>Porffor-compiled native binary with system WebView.</p></div></body></html>";

var wv = porffor_webview_create(0);
porffor_webview_set_title(wv, "Porffor Desktop");
porffor_webview_set_size(wv, 720, 520);
porffor_webview_set_html(wv, html);

porffor_webview_run(wv);

porffor_webview_destroy(wv);
