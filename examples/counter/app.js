const {
  porffor_webview_create,
  porffor_webview_poll,
  porffor_webview_destroy,
  porffor_webview_set_html,
  porffor_webview_set_size,
  porffor_webview_eval,
  porffor_webview_has_msg,
  porffor_webview_read_msg
} = Porffor.dlopen("./build/webview.dylib", {
  porffor_webview_create:   { parameters: ["i32"], result: "i32" },
  porffor_webview_poll:     { parameters: ["i32"], result: "i32" },
  porffor_webview_destroy:  { parameters: ["i32"], result: "void" },
  porffor_webview_set_html: { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_set_size: { parameters: ["i32", "i32", "i32"], result: "void" },
  porffor_webview_eval:     { parameters: ["i32", "buffer"], result: "void" },
  porffor_webview_has_msg:  { parameters: ["i32"], result: "i32" },
  porffor_webview_read_msg: { parameters: ["i32"], result: "i32" },
});

var HTML = "<!DOCTYPE html><html><head><meta charset='utf-8'><style>*{margin:0;padding:0;box-sizing:border-box}body{font-family:-apple-system,system-ui,sans-serif;background:#0f0f23;color:#ccc;display:flex;justify-content:center;align-items:center;min-height:100vh}.card{background:#1a1a3e;border-radius:16px;padding:48px;text-align:center}h1{color:#e94560;font-size:64px;margin-bottom:8px}p{color:#8899b0;margin-bottom:24px}.btn{background:#2a2a5e;color:#fff;border:none;padding:12px 24px;border-radius:8px;font-size:16px;cursor:pointer}.btn:hover{background:#3a3a7e}.primary{background:#e94560}.primary:hover{background:#d63850}</style></head><body><div class=card><h1 id=c>0</h1><p>Counter</p><button class=btn onclick=\"window.__porffor('decrement')\">-</button> <button class='btn primary' onclick=\"window.__porffor('increment')\">+</button></div></body></html>";

var H_INC = 0;
var H_DEC = 0;
{
  var h = 0;
  var s = 'increment';
  for (var i = 0; i < s.length; i++) { var c = s.charCodeAt(i); h = (h * 31 + c) % 1000000007; }
  H_INC = h;
}
{
  var h = 0;
  var s = 'decrement';
  for (var i = 0; i < s.length; i++) { var c = s.charCodeAt(i); h = (h * 31 + c) % 1000000007; }
  H_DEC = h;
}

var wv = porffor_webview_create(1);
porffor_webview_set_size(wv, 400, 400);
porffor_webview_set_html(wv, HTML);

var running = 1;
while (running) {
  running = porffor_webview_poll(wv);
  if (porffor_webview_has_msg(wv)) {
    var msg = porffor_webview_read_msg(wv);
    if (msg === H_INC) {
      porffor_webview_eval(wv, "window._c=(window._c||0)+1;document.getElementById('c').textContent=window._c");
    } else if (msg === H_DEC) {
      porffor_webview_eval(wv, "window._c=(window._c||0)-1;document.getElementById('c').textContent=window._c");
    }
  }
}

porffor_webview_destroy(wv);
